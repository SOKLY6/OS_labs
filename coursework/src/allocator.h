#pragma once
#include <cstddef>
#include <array>
#include <limits>

namespace course {
enum class Algorithm { BestFit, PowerOfTwo };
// Arena belongs to the caller; it must remain alive and max_align_t-aligned.
// Like malloc/free: release accepts nullptr or an outstanding pointer from this arena.
// Not thread-safe. No heap allocation inside allocate/release.
class Allocator {
public:
    Allocator(void* memory, std::size_t bytes, Algorithm algorithm);
    Allocator(const Allocator&) = delete;
    Allocator& operator=(const Allocator&) = delete;
    void* allocate(std::size_t bytes);
    void release(void* pointer);
    std::size_t capacity() const { return capacity_; }
    std::size_t requested() const { return requested_; }
    std::size_t occupied() const { return occupied_; }
private:
    struct alignas(std::max_align_t) Block {
        std::size_t size, requested;
        Block* next;
    };
    static constexpr std::size_t classes = std::numeric_limits<std::size_t>::digits;
    unsigned char* memory_;
    std::size_t capacity_, requested_ = 0, occupied_ = 0, cursor_ = 0;
    Algorithm algorithm_;
    Block* free_ = nullptr;
    std::array<Block*, classes> bins_{};
};
}
