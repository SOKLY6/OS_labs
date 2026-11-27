#include "common.h"
#include <cerrno>
#include <charconv>
#include <cstring>
#include <iostream>
namespace lab {
volatile sig_atomic_t stopping = 0;
static void on_signal(int) { stopping = 1; }
void signals() {
    struct sigaction action{};
    action.sa_handler = on_signal;
    if (sigemptyset(&action.sa_mask) == -1 ||
        sigaction(SIGINT, &action, nullptr) == -1 ||
        sigaction(SIGTERM, &action, nullptr) == -1)
        throw std::runtime_error("sigaction failed");
    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, nullptr) == -1)
        throw std::runtime_error("sigaction SIGPIPE failed");
}
void log_error(const char* op) noexcept { std::cerr << op << ": " << strerror(errno) << '\n'; }
static void fail(const char* op) { throw std::runtime_error(std::string(op) + ": " + zmq_strerror(errno)); }
Context::Context() : ptr(zmq_ctx_new()) { if (!ptr) fail("zmq_ctx_new"); }
Context::~Context() {
    while (zmq_ctx_term(ptr) == -1) {
        if (errno != EINTR) { log_error("zmq_ctx_term"); break; }
    }
}
Socket::Socket(Context& ctx, int type) : ptr(zmq_socket(ctx.ptr, type)) {
    if (!ptr) fail("zmq_socket");
    int zero = 0, timeout = 100, hwm = 64;
    if (zmq_setsockopt(ptr, ZMQ_LINGER, &zero, sizeof(zero)) == -1 ||
        zmq_setsockopt(ptr, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1 ||
        zmq_setsockopt(ptr, ZMQ_SNDHWM, &hwm, sizeof(hwm)) == -1 ||
        zmq_setsockopt(ptr, ZMQ_RCVHWM, &hwm, sizeof(hwm)) == -1) {
        int error = errno;
        if (zmq_close(ptr) == -1) log_error("zmq_close");
        errno = error; fail("zmq_setsockopt");
    }
}
Socket::~Socket() { if (zmq_close(ptr) == -1) log_error("zmq_close"); }
void Socket::bind(const std::string& ep) { if (zmq_bind(ptr, ep.c_str()) == -1) fail("zmq_bind"); }
void Socket::connect(const std::string& ep) { if (zmq_connect(ptr, ep.c_str()) == -1) fail("zmq_connect"); }
void Socket::send(const std::string& data, int flags) {
    int n;
    do { n = zmq_send(ptr, data.data(), data.size(), flags); } while (n == -1 && errno == EINTR && !stopping);
    if (n == -1) fail("zmq_send");
    if (static_cast<size_t>(n) != data.size()) throw std::runtime_error("short ZeroMQ message");
}
std::optional<std::string> Socket::receive(int flags) {
    zmq_msg_t message;
    if (zmq_msg_init(&message) == -1) fail("zmq_msg_init");
    int n = zmq_msg_recv(&message, ptr, flags);
    int error = errno;
    if (n == -1) {
        if (zmq_msg_close(&message) == -1) log_error("zmq_msg_close");
        if (error == EAGAIN || error == EINTR) return std::nullopt;
        errno = error; fail("zmq_msg_recv");
    }
    try {
        std::string value(static_cast<char*>(zmq_msg_data(&message)), zmq_msg_size(&message));
        if (zmq_msg_close(&message) == -1) log_error("zmq_msg_close");
        return value;
    } catch (...) {
        if (zmq_msg_close(&message) == -1) log_error("zmq_msg_close");
        throw;
    }
}
void poll_items(std::vector<zmq_pollitem_t>& items, long timeout) {
    if (zmq_poll(items.data(), static_cast<int>(items.size()), timeout) == -1 && errno != EINTR)
        fail("zmq_poll");
}
std::string payload(const std::vector<std::string>& route, const std::string& body) {
    std::string result;
    for (size_t i = 1; i < route.size(); ++i) {
        if (i != 1) result += ' ';
        result += route[i];
    }
    return result + '\n' + body;
}
std::unique_ptr<Socket> request(Context& ctx, const std::vector<std::string>& route,
                                const std::string& body) {
    if (route.empty()) throw std::runtime_error("empty route");
    auto socket = std::make_unique<Socket>(ctx, ZMQ_DEALER);
    socket->connect(route.front());
    socket->send(payload(route, body));
    return socket;
}
bool integer(const std::string& text, int& value) {
    if (text.empty()) return false;
    auto r = std::from_chars(text.data(), text.data() + text.size(), value);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size();
}
}
