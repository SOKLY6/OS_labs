#ifndef COMMON_H
#define COMMON_H
#define _POSIX_C_SOURCE 200809L
#include <zmq.h>
#include <stddef.h>
#include <signal.h>
#define MAX_NODES 64
#define MAX_TEXT 100000000
#define PING_MS 1000
#define EXEC_MS 30000
extern volatile sig_atomic_t stopping;
int setup_signals(void);
long long now_ms(void);
void *new_socket(void *context, int type);
void close_socket(void *socket);
int send_message(void *socket, const char *data, int flags);
/* 1: received, 0: would block/interrupted, -1: error. Caller frees *data. */
int receive_message(void *socket, char **data, int flags);
int reply(void *socket, const char *identity, const char *data);
void *request(void *context, const char *route, const char *body);
char *join(const char *a, const char *b, const char *c);
int parse_int(const char *text, int *value);
int controller(const char *executable);
int worker(const char *endpoint);
#endif
