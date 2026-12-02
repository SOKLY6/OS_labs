#include "common.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (setup_signals() == -1) { perror("sigaction"); return 1; }
    if (argc == 3 && !strcmp(argv[1], "--worker")) return worker(argv[2]);
    if (argc != 1) { fprintf(stderr, "Usage: controller\n"); return 1; }
    char executable[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", executable, sizeof(executable)-1);
    if (n == -1 || (size_t)n == sizeof(executable)-1) { fprintf(stderr, "Cannot resolve executable\n"); return 1; }
    executable[n] = '\0';
    return controller(executable);
}
