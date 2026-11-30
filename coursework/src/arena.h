#pragma once
#include <sys/mman.h>
#include <cstddef>
#include <stdexcept>
namespace course {
class Arena {
public:
    explicit Arena(std::size_t bytes) : size(bytes) {
        data = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (data == MAP_FAILED) throw std::runtime_error("mmap failed");
    }
    ~Arena() { munmap(data, size); }
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    void* data;
    std::size_t size;
};
}
