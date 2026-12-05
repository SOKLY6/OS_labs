#include "common.h"
#include "search.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef struct { void *socket; char *identity; long long deadline; } Forward;
static int answer(void *socket, const char *identity, const char *prefix, const char *value) {
    char *message = join(prefix, value, "");
    if (!message) return reply(socket, identity, "!Out of memory");
    int status = reply(socket, identity, message); free(message); return status;
}
int worker(const char *endpoint) {
    int status = 1;
    void *context = zmq_ctx_new();
    if (!context) { perror("zmq_ctx_new"); return 1; }
    void *incoming = new_socket(context, ZMQ_ROUTER);
    Forward pending[MAX_NODES] = {0};
    size_t count = 0;
    Search *search = NULL;
    char *search_identity = NULL;
    do {
        if (!incoming || zmq_bind(incoming, endpoint) == -1) { perror("worker bind"); break; }
        pid_t owner = getppid();
        fprintf(stderr, "worker pid=%ld endpoint=%s\n", (long)getpid(), endpoint);
        status = 0;
        while (!stopping && owner != 1 && getppid() == owner) {
            zmq_pollitem_t items[MAX_NODES+1] = {{incoming, 0, ZMQ_POLLIN, 0}};
            for (size_t i=0; i<count; ++i) items[i+1] = (zmq_pollitem_t){pending[i].socket, 0, ZMQ_POLLIN, 0};
            if (zmq_poll(items, (int)count+1, search ? 0 : 20) == -1 && errno != EINTR) { perror("zmq_poll"); status = 1; break; }
            for (size_t i=count; i-- > 0;) {
                char *value = NULL;
                int received = receive_message(pending[i].socket, &value, ZMQ_DONTWAIT);
                if (received != 0 || now_ms() >= pending[i].deadline) {
                    int sent = reply(incoming, pending[i].identity, value ? value : "!Node is unavailable");
                    free(value); free(pending[i].identity); close_socket(pending[i].socket);
                    pending[i] = pending[--count];
                    if (sent == -1) { perror("reply"); status = 1; break; }
                }
            }
            if (status) break;
            if (items[0].revents & ZMQ_POLLIN) {
                char *identity = NULL, *message = NULL;
                int received = receive_message(incoming, &identity, ZMQ_DONTWAIT);
                if (received == -1) { perror("receive identity"); status = 1; break; }
                if (!received) continue;
                if (receive_message(incoming, &message, ZMQ_DONTWAIT) != 1) {
                    free(identity); free(message); fprintf(stderr, "Incomplete envelope\n"); status = 1; break;
                }
                const char *error = NULL;
                int sent = 0;
                char *split = strchr(message, '\n');
                if (!split) error = "Invalid message";
                else {
                    *split = '\0'; char *body = split+1;
                    if (*message) {
                        if (count == MAX_NODES) error = "Queue is full";
                        else {
                            void *socket = request(context, message, body);
                            if (!socket) error = "Transport error";
                            else {
                                pending[count++] = (Forward){socket, identity, now_ms()+(!strcmp(body,"P") ? PING_MS : EXEC_MS)};
                                identity = NULL;
                            }
                        }
                    } else if (!strcmp(body, "P")) sent = reply(incoming, identity, "P");
                    else if (!strncmp(body, "E\n", 2)) {
                        if (search) error = "Node is busy";
                        else {
                            search = search_create(body+2, &error);
                            if (search) { search_identity = identity; identity = NULL; }
                        }
                    } else error = "Unknown operation";
                }
                if (error) sent = answer(incoming, identity, "!", error);
                free(identity); free(message);
                if (sent == -1) { perror("reply"); status = 1; break; }
            }
            if (search) {
                const char *error = search_step(search);
                if (error || search->done) {
                    int sent = answer(incoming, search_identity, error ? "!" : "=", error ? error : (search->result ? search->result : "-1"));
                    search_destroy(search); search = NULL; free(search_identity); search_identity = NULL;
                    if (sent == -1) { perror("reply"); status = 1; break; }
                }
            }
        }
    } while (0);
    search_destroy(search); free(search_identity);
    for (size_t i=0; i<count; ++i) { close_socket(pending[i].socket); free(pending[i].identity); }
    close_socket(incoming);
    while (zmq_ctx_term(context) == -1) if (errno != EINTR) { perror("zmq_ctx_term"); break; }
    return status;
}
