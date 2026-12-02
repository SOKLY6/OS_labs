#include "common.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
volatile sig_atomic_t stopping;
static void on_signal(int signal) { (void)signal; stopping = 1; }
int setup_signals(void) {
    struct sigaction action = {0};
    action.sa_handler = on_signal;
    if (sigemptyset(&action.sa_mask) == -1 || sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) return -1;
    action.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &action, NULL);
}
long long now_ms(void) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time) == -1) { perror("clock_gettime"); stopping = 1; return 0; }
    return (long long)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}
void close_socket(void *socket) { if (socket && zmq_close(socket) == -1) perror("zmq_close"); }
void *new_socket(void *context, int type) {
    void *socket = zmq_socket(context, type);
    if (!socket) return NULL;
    int zero = 0, timeout = 100, hwm = 64;
    if (zmq_setsockopt(socket, ZMQ_LINGER, &zero, sizeof(zero)) == -1 ||
        zmq_setsockopt(socket, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1 ||
        zmq_setsockopt(socket, ZMQ_SNDHWM, &hwm, sizeof(hwm)) == -1 ||
        zmq_setsockopt(socket, ZMQ_RCVHWM, &hwm, sizeof(hwm)) == -1) {
        int error = errno; close_socket(socket); errno = error; return NULL;
    }
    /* Text identity keeps the multipart envelope safe for C strings. */
    static unsigned long serial;
    if (type == ZMQ_DEALER) {
        char identity[64];
        snprintf(identity, sizeof(identity), "%ld-%lu", (long)getpid(), ++serial);
        if (zmq_setsockopt(socket, ZMQ_ROUTING_ID, identity, strlen(identity)) == -1) {
            int error = errno; close_socket(socket); errno = error; return NULL;
        }
    }
    return socket;
}
int send_message(void *socket, const char *data, int flags) {
    int n;
    do { n = zmq_send(socket, data, strlen(data), flags); } while (n == -1 && errno == EINTR && !stopping);
    return n == -1 ? -1 : 0;
}
int receive_message(void *socket, char **data, int flags) {
    *data = NULL;
    zmq_msg_t message;
    if (zmq_msg_init(&message) == -1) return -1;
    int n = zmq_msg_recv(&message, socket, flags), error = errno;
    if (n == -1) {
        if (zmq_msg_close(&message) == -1) perror("zmq_msg_close");
        errno = error;
        return error == EAGAIN || error == EINTR ? 0 : -1;
    }
    size_t size = zmq_msg_size(&message);
    char *copy = malloc(size + 1);
    if (copy) { memcpy(copy, zmq_msg_data(&message), size); copy[size] = '\0'; }
    if (zmq_msg_close(&message) == -1) perror("zmq_msg_close");
    if (!copy) return -1;
    *data = copy;
    return 1;
}
int reply(void *socket, const char *identity, const char *data) {
    if (send_message(socket, identity, ZMQ_SNDMORE) == -1) return -1;
    return send_message(socket, data, 0);
}
char *join(const char *a, const char *b, const char *c) {
    size_t x = strlen(a), y = strlen(b), z = strlen(c);
    char *result = malloc(x + y + z + 1);
    if (result) { memcpy(result, a, x); memcpy(result+x, b, y); memcpy(result+x+y, c, z+1); }
    return result;
}
void *request(void *context, const char *route, const char *body) {
    const char *space = strchr(route, ' ');
    size_t length = space ? (size_t)(space-route) : strlen(route);
    if (!length) { errno = EINVAL; return NULL; }
    char *endpoint = strndup(route, length);
    char *payload = join(space ? space+1 : "", "\n", body);
    void *socket = new_socket(context, ZMQ_DEALER);
    if (!endpoint || !payload || !socket || zmq_connect(socket, endpoint) == -1 || send_message(socket, payload, 0) == -1) {
        int error = errno; close_socket(socket); socket = NULL; errno = error;
    }
    free(endpoint); free(payload);
    return socket;
}
int parse_int(const char *text, int *value) {
    if (!*text) return 0;
    char *end;
    errno = 0;
    long n = strtol(text, &end, 10);
    if (errno || *end || n < INT_MIN || n > INT_MAX) return 0;
    *value = (int)n; return 1;
}
