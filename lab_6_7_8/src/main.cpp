#include "common.h"
#include <iostream>
#include <unistd.h>
#include <limits.h>
int main(int argc, char** argv) {
    try {
        lab::signals();
        if (argc == 3 && std::string(argv[1]) == "--worker") return lab::worker(argv[2]);
        if (argc != 1) throw std::runtime_error("Usage: controller");
        char executable[PATH_MAX];
        ssize_t n = readlink("/proc/self/exe", executable, sizeof(executable) - 1);
        if (n == -1 || static_cast<size_t>(n) == sizeof(executable) - 1)
            throw std::runtime_error("Cannot resolve /proc/self/exe");
        executable[n] = '\0';
        return lab::controller(executable);
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << '\n'; return 1;
    }
}
