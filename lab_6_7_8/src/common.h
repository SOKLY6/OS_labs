#pragma once
#include <zmq.h>
#include <chrono>
#include <csignal>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace lab {
using Clock = std::chrono::steady_clock;
extern volatile sig_atomic_t stopping;
void signals();
void log_error(const char* operation) noexcept;
struct Context {
    void* ptr;
    Context();
    ~Context();
    Context(const Context&) = delete;
};
struct Socket {
    void* ptr;
    Socket(Context& ctx, int type);
    ~Socket();
    Socket(const Socket&) = delete;
    void bind(const std::string& endpoint);
    void connect(const std::string& endpoint);
    void send(const std::string& data, int flags = 0);
    std::optional<std::string> receive(int flags = ZMQ_DONTWAIT);
};
void poll_items(std::vector<zmq_pollitem_t>& items, long timeout);
std::unique_ptr<Socket> request(Context& ctx, const std::vector<std::string>& route,
                                const std::string& body);
std::string payload(const std::vector<std::string>& route, const std::string& body);
bool integer(const std::string& text, int& value);
int worker(const std::string& endpoint);
int controller(const std::string& executable);
constexpr size_t max_text = 100000000;
constexpr size_t max_pending = 64;
constexpr int ping_ms = 1000;
constexpr int exec_ms = 30000;
}
