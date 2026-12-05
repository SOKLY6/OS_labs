#include "common.h"
#include <errno.h>
#include <poll.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
typedef struct { int used, id, parent; pid_t pid; char endpoint[128]; } Node;
typedef struct { size_t remaining, count; int missing[MAX_NODES]; } PingGroup;
typedef struct {
    int id, path[MAX_NODES];
    size_t length;
    void *socket;
    long long deadline;
    PingGroup *group;
} Pending;
typedef struct {
    void *context;
    const char *executable;
    Node nodes[MAX_NODES];
    Pending pending[MAX_NODES];
    size_t count;
    unsigned long generation;
    char directory[64];
    int eof, stage, exec_id, dropping, bad_text;
    char *input, *text;
    size_t used, capacity;
} Controller;
static Node *find_node(Controller *c, int id) {
    for (size_t i=0; i<MAX_NODES; ++i) if (c->nodes[i].used && c->nodes[i].id == id) return &c->nodes[i];
    return NULL;
}
static void exec_error(int id, const char *error) { printf("Error:%d: %s\n", id, error); fflush(stdout); }
static void reap(Controller *c) {
    for (size_t i=0; i<MAX_NODES; ++i) {
        Node *n = &c->nodes[i];
        if (!n->used || n->pid <= 0) continue;
        pid_t r = waitpid(n->pid, NULL, WNOHANG);
        if (r == n->pid || (r == -1 && errno == ECHILD)) n->pid = -1;
        else if (r == -1 && errno != EINTR) perror("waitpid");
    }
}
static void terminate_node(Node *n) {
    if (n->pid > 0) {
        if (kill(n->pid, SIGTERM) == -1 && errno != ESRCH) perror("kill SIGTERM");
        int waited = 0;
        for (int i=0; i<25; ++i) {
            pid_t r = waitpid(n->pid, NULL, WNOHANG);
            if (r == n->pid || (r == -1 && errno == ECHILD)) { waited = 1; break; }
            if (r == -1 && errno != EINTR) { perror("waitpid"); break; }
            struct timespec delay = {0, 10000000};
            if (nanosleep(&delay, NULL) == -1 && errno != EINTR) perror("nanosleep");
        }
        if (!waited) {
            if (kill(n->pid, SIGKILL) == -1 && errno != ESRCH) perror("kill SIGKILL");
            pid_t r;
            do { r = waitpid(n->pid, NULL, 0); } while (r == -1 && errno == EINTR);
            if (r == -1 && errno != ECHILD) perror("waitpid cleanup");
        }
        n->pid = -1;
    }
    if (*n->endpoint && unlink(n->endpoint+6) == -1 && errno != ENOENT) perror("unlink IPC");
}
static int make_path(Controller *c, int id, Pending *p) {
    p->length = 0;
    while (id != -1) {
        Node *n = find_node(c, id);
        if (!n || p->length == MAX_NODES) return -1;
        p->path[p->length++] = id; id = n->parent;
    }
    for (size_t i=0; i<p->length/2; ++i) {
        int tmp = p->path[i]; p->path[i] = p->path[p->length-1-i]; p->path[p->length-1-i] = tmp;
    }
    return 0;
}
static int alive(Controller *c, const Pending *p) {
    for (size_t i=0; i<p->length; ++i) {
        Node *n = find_node(c, p->path[i]);
        if (!n || n->pid <= 0) return 0;
    }
    return 1;
}
static void *send_path(Controller *c, const Pending *p, const char *body) {
    char route[MAX_NODES*129] = "";
    for (size_t i=0; i<p->length; ++i) {
        Node *n = find_node(c, p->path[i]);
        if (!n) return NULL;
        if (i) strcat(route, " ");
        strcat(route, n->endpoint);
    }
    return request(c->context, route, body);
}
static int compare_ids(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}
static void finish(Pending *p, const char *answer) {
    if (p->group) {
        PingGroup *g = p->group;
        if (!answer || strcmp(answer, "P")) g->missing[g->count++] = p->id;
        if (--g->remaining == 0) {
            qsort(g->missing, g->count, sizeof(int), compare_ids);
            printf("Ok: ");
            if (!g->count) printf("-1");
            for (size_t i=0; i<g->count; ++i) printf("%s%d", i ? ";" : "", g->missing[i]);
            putchar('\n'); free(g);
        }
    } else if (!answer) exec_error(p->id, "Node is unavailable");
    else if (*answer == '=') printf("Ok:%d: %s\n", p->id, answer+1);
    else exec_error(p->id, *answer == '!' ? answer+1 : "Invalid response");
    fflush(stdout);
}
static void erase_pending(Controller *c, size_t i) {
    close_socket(c->pending[i].socket); c->pending[i] = c->pending[--c->count];
}
static void pump(Controller *c) {
    reap(c);
    for (size_t i=c->count; i-- > 0;) {
        Pending *p = &c->pending[i];
        char *answer = NULL;
        int received = receive_message(p->socket, &answer, ZMQ_DONTWAIT);
        if (received != 0 || !alive(c,p) || now_ms() >= p->deadline) {
            finish(p, received == -1 ? "!Transport error" : answer);
            erase_pending(c,i);
        }
        free(answer);
    }
}
static int ping(Controller *c, int id) {
    Pending p = {0};
    if (make_path(c,id,&p) == -1 || !alive(c,&p)) return 0;
    void *socket = send_path(c,&p,"P");
    if (!socket) return 0;
    long long deadline = now_ms()+PING_MS;
    int ok = 0;
    while (!stopping && now_ms() < deadline) {
        pump(c);
        if (!alive(c,&p)) break;
        char *answer = NULL;
        int r = receive_message(socket,&answer,ZMQ_DONTWAIT);
        if (r != 0) { ok = answer && !strcmp(answer,"P"); free(answer); break; }
        zmq_pollitem_t item = {socket,0,ZMQ_POLLIN,0};
        if (zmq_poll(&item,1,10) == -1 && errno != EINTR) { perror("zmq_poll"); break; }
    }
    close_socket(socket); return ok;
}
static const char *create_node(Controller *c, int id, int parent) {
    if (find_node(c,id)) return "Already exists";
    if (parent != -1 && !find_node(c,parent)) return "Parent not found";
    if (parent != -1 && !ping(c,parent)) return "Parent is unavailable";
    Node *n = NULL;
    for (size_t i=0; i<MAX_NODES; ++i) if (!c->nodes[i].used) { n = &c->nodes[i]; break; }
    if (!n) return "Node limit (64) reached";
    *n = (Node){.used=1, .id=id, .parent=parent, .pid=-1};
    snprintf(n->endpoint,sizeof(n->endpoint),"ipc://%s/n%lu",c->directory,++c->generation);
    char *args[] = {(char *)c->executable,"--worker",n->endpoint,NULL};
    int error = posix_spawn(&n->pid,c->executable,NULL,NULL,args,environ);
    if (error) { n->pid = -1; n->used = 0; return strerror(error); }
    if (!ping(c,id)) { terminate_node(n); n->used = 0; return "Worker startup failed"; }
    if (parent != -1) for (size_t i=0; i<MAX_NODES; ++i) {
        Node *other = &c->nodes[i];
        if (other->used && other != n && other->parent == parent) other->parent = id;
    }
    printf("Ok: %ld\n",(long)n->pid); fflush(stdout); return NULL;
}
static const char *remove_node(Controller *c, int id) {
    Node *n = find_node(c,id);
    if (!n) return "Not found";
    if (!ping(c,id)) return "Node is unavailable";
    for (size_t i=c->count; i-- > 0;) {
        for (size_t j=0; j<c->pending[i].length; ++j) if (c->pending[i].path[j] == id) {
            finish(&c->pending[i],NULL); erase_pending(c,i); break;
        }
    }
    int parent = n->parent;
    terminate_node(n); n->used = 0;
    for (size_t i=0; i<MAX_NODES; ++i) if (c->nodes[i].used && c->nodes[i].parent == id) c->nodes[i].parent = parent;
    puts("Ok"); fflush(stdout); return NULL;
}
static void execute(Controller *c, int id, const char *text, const char *pattern) {
    if (!find_node(c,id)) { exec_error(id,"Not found"); return; }
    Pending p = {.id=id, .deadline=now_ms()+EXEC_MS};
    if (make_path(c,id,&p) == -1 || !alive(c,&p)) { exec_error(id,"Node is unavailable"); return; }
    if (c->count == MAX_NODES) { exec_error(id,"Queue is full"); return; }
    char *content = join(text,"\n",pattern);
    char *body = content ? join("E\n",content,"") : NULL;
    free(content);
    if (!body) { exec_error(id,"Out of memory"); return; }
    p.socket = send_path(c,&p,body); free(body);
    if (!p.socket) { exec_error(id,"Transport error"); return; }
    c->pending[c->count++] = p;
}
static const char *pingall(Controller *c) {
    size_t count = 0;
    for (size_t i=0; i<MAX_NODES; ++i) count += c->nodes[i].used != 0;
    if (!count) { puts("Ok: -1"); fflush(stdout); return NULL; }
    if (c->count+count > MAX_NODES) return "Queue is full";
    PingGroup *group = calloc(1,sizeof(*group));
    if (!group) return "Out of memory";
    group->remaining = count;
    for (size_t i=0; i<MAX_NODES; ++i) if (c->nodes[i].used) {
        Pending p = {.id=c->nodes[i].id,.group=group,.deadline=now_ms()+PING_MS};
        if (make_path(c,p.id,&p) == 0 && alive(c,&p)) p.socket = send_path(c,&p,"P");
        if (p.socket) c->pending[c->count++] = p;
        else finish(&p,NULL);
    }
    return NULL;
}
static void line(Controller *c, char *value) {
    size_t length = strlen(value);
    if (length && value[length-1] == '\r') value[length-1] = '\0';
    if (c->stage == 1) {
        free(c->text); c->text = strdup(value); c->bad_text = !c->text;
        c->stage = 2; return;
    }
    if (c->stage == 2) {
        if (c->bad_text) exec_error(c->exec_id,"Invalid text or out of memory");
        else execute(c,c->exec_id,c->text,value);
        free(c->text); c->text = NULL; c->stage = 0; c->bad_text = 0; return;
    }
    char *words[4], *state = NULL;
    size_t count = 0;
    for (char *w = strtok_r(value," \t\r",&state); w && count<4; w = strtok_r(NULL," \t\r",&state)) words[count++] = w;
    if (!count) return;
    int id, parent;
    const char *error = NULL;
    if (!strcmp(words[0],"exec") && count == 2 && parse_int(words[1],&id) && id >= 0) {
        c->exec_id = id; c->stage = 1; return;
    }
    if (!strcmp(words[0],"create") && count == 3 && parse_int(words[1],&id) && id >= 0 && parse_int(words[2],&parent) && parent >= -1)
        error = create_node(c,id,parent);
    else if (!strcmp(words[0],"remove") && count == 2 && parse_int(words[1],&id) && id >= 0) error = remove_node(c,id);
    else if (!strcmp(words[0],"pingall") && count == 1) error = pingall(c);
    else if (!strcmp(words[0],"exit") && count == 1) c->eof = 1;
    else error = "Invalid command";
    if (error) { printf("Error: %s\n",error); fflush(stdout); }
}
static void end_line(Controller *c) {
    if (c->dropping) {
        if (c->stage == 1) { free(c->text); c->text = NULL; c->bad_text = 1; c->stage = 2; }
        else if (c->stage == 2) {
            exec_error(c->exec_id,"String too long"); free(c->text); c->text = NULL; c->stage = 0; c->bad_text = 0;
        } else { puts("Error: Command too long"); fflush(stdout); }
    } else {
        char empty[] = "";
        if (c->input) c->input[c->used] = '\0';
        line(c,c->input ? c->input : empty);
    }
    c->used = 0; c->dropping = 0;
}
static int read_input(Controller *c) {
    char buffer[65536];
    ssize_t count = read(STDIN_FILENO,buffer,sizeof(buffer));
    if (count == -1) { if (errno == EINTR || errno == EAGAIN) return 0; perror("read"); return -1; }
    if (!count) {
        if (c->used || c->dropping) end_line(c);
        if (c->stage) { exec_error(c->exec_id,"Incomplete request at EOF"); c->stage = 0; }
        c->eof = 1; return 0;
    }
    for (ssize_t i=0; i<count && !c->eof; ++i) {
        unsigned char ch = (unsigned char)buffer[i];
        if (ch == '\n') end_line(c);
        else if (!c->dropping) {
            size_t limit = c->stage ? MAX_TEXT : 4096;
            if (!ch || c->used >= limit) { c->dropping = 1; c->used = 0; continue; }
            if (c->used+1 >= c->capacity) {
                size_t capacity = c->capacity ? c->capacity*2 : 4096;
                if (capacity > limit+1) capacity = limit+1;
                char *p = realloc(c->input,capacity);
                if (!p) { fprintf(stderr,"Out of memory\n"); return -1; }
                c->input = p; c->capacity = capacity;
            }
            c->input[c->used++] = (char)ch;
        }
    }
    return 0;
}
int controller(const char *executable) {
    Controller c = {.executable=executable};
    int status = 1;
    c.context = zmq_ctx_new();
    if (!c.context) { perror("zmq_ctx_new"); return 1; }
    strcpy(c.directory,"/tmp/oslab-XXXXXX");
    do {
        if (!mkdtemp(c.directory)) { perror("mkdtemp"); *c.directory = '\0'; break; }
        fprintf(stderr,"controller pid=%ld variant=10\n",(long)getpid());
        status = 0;
        while (!stopping && (!c.eof || c.count)) {
            pump(&c);
            zmq_pollitem_t items[MAX_NODES+1];
            int count = 0;
            for (size_t i=0; i<c.count; ++i) items[count++] = (zmq_pollitem_t){c.pending[i].socket,0,ZMQ_POLLIN,0};
            if (!c.eof) items[count++] = (zmq_pollitem_t){NULL,STDIN_FILENO,ZMQ_POLLIN,0};
            if (zmq_poll(items,count,20) == -1 && errno != EINTR) { perror("zmq_poll"); status = 1; break; }
            if (!c.eof) {
                /* poll also detects EOF/HUP on a pipe. */
                struct pollfd input = {STDIN_FILENO,POLLIN,0};
                int ready = poll(&input,1,0);
                if (ready == -1 && errno != EINTR) { perror("poll"); status = 1; break; }
                if (ready > 0 && (input.revents & (POLLERR|POLLNVAL))) { fprintf(stderr,"Invalid stdin\n"); status = 1; break; }
                if (ready > 0 && (input.revents & (POLLIN|POLLHUP)) && read_input(&c) == -1) { status = 1; break; }
            }
        }
    } while (0);
    while (c.count) {
        Pending *p = &c.pending[c.count-1];
        if (p->group && --p->group->remaining == 0) free(p->group);
        erase_pending(&c,c.count-1);
    }
    for (size_t i=0; i<MAX_NODES; ++i) if (c.nodes[i].used) terminate_node(&c.nodes[i]);
    if (*c.directory && rmdir(c.directory) == -1) perror("rmdir");
    free(c.input); free(c.text);
    while (zmq_ctx_term(c.context) == -1) if (errno != EINTR) { perror("zmq_ctx_term"); break; }
    return status;
}
