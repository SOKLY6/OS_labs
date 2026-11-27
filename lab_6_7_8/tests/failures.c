#define _GNU_SOURCE
#include <errno.h>
#include <spawn.h>
#include <stddef.h>
/* Only loaded by the dedicated fault-injection test. */
#ifdef FAIL_SPAWN
int posix_spawn(pid_t *pid, const char *path,
                const posix_spawn_file_actions_t *actions,
                const posix_spawnattr_t *attr, char *const argv[], char *const envp[]) {
    (void)pid; (void)path; (void)actions; (void)attr; (void)argv; (void)envp;
    return EAGAIN;
}
#else
void *zmq_socket(void *ctx, int type) {
    (void)ctx; (void)type;
    errno = ENOMEM;
    return NULL;
}
#endif
