#include "allocator.h"
#include <cstdint>
#include <new>
#include <stdexcept>

namespace course {
namespace {
constexpr std::size_t alignment = alignof(std::max_align_t);
std::size_t roundUp(std::size_t n) { return (n + alignment - 1) / alignment * alignment; }
}
Allocator::Allocator(void* memory, std::size_t bytes, Algorithm algorithm)
    : memory_(static_cast<unsigned char*>(memory)),
      capacity_(bytes / alignment * alignment), algorithm_(algorithm) {
    if (!memory || reinterpret_cast<std::uintptr_t>(memory) % alignment ||
        capacity_ < sizeof(Block) + alignment)
        throw std::invalid_argument("Invalid or too small arena");
    if (algorithm_ == Algorithm::BestFit)
        free_ = new (memory_) Block{capacity_, 0, nullptr};
}
void* Allocator::allocate(std::size_t bytes) {
    if (!bytes || bytes > capacity_ - sizeof(Block)) return nullptr;
    // capacity is aligned, so rounding cannot overflow after this bound check.
    const auto needed = sizeof(Block) + roundUp(bytes);
    Block* block = nullptr;
    if (algorithm_ == Algorithm::BestFit) {
        Block** best = nullptr;
        for (Block** p = &free_; *p; p = &(*p)->next)
            if ((*p)->size >= needed && (!best || (*p)->size < (*best)->size)) best = p;
        if (!best) return nullptr;
        block = *best;
        const auto remaining = block->size - needed;
        if (remaining >= sizeof(Block) + alignment) {
            auto* tail = new (reinterpret_cast<unsigned char*>(block) + needed)
                Block{remaining, 0, block->next};
            *best = tail;
            block->size = needed;
        } else *best = block->next;
    } else {
        std::size_t size = 1, index = 0;
        while (size < needed) {
            if (size > capacity_ / 2) return nullptr;
            size *= 2;
            ++index;
        }
        if (bins_[index]) {
            block = bins_[index];
            bins_[index] = block->next;
        } else {
            if (size > capacity_ - cursor_) return nullptr;
            block = new (memory_ + cursor_) Block{size, 0, nullptr};
            cursor_ += size;
        }
    }
    block->requested = bytes;
    block->next = nullptr;
    requested_ += bytes;
    occupied_ += block->size;
    return reinterpret_cast<unsigned char*>(block) + sizeof(Block);
}
void Allocator::release(void* pointer) {
    if (!pointer) return;
    auto* block = reinterpret_cast<Block*>(static_cast<unsigned char*>(pointer) - sizeof(Block));
    requested_ -= block->requested;
    occupied_ -= block->size;
    block->requested = 0;
    if (algorithm_ == Algorithm::PowerOfTwo) {
        std::size_t index = 0;
        for (auto size = block->size; size > 1; size /= 2) ++index;
        block->next = bins_[index];
        bins_[index] = block;
        return;
    }
    Block* previous = nullptr;
    Block** position = &free_;
    while (*position && reinterpret_cast<unsigned char*>(*position) < reinterpret_cast<unsigned char*>(block)) {
        previous = *position;
        position = &(*position)->next;
    }
    block->next = *position;
    *position = block;
    if (block->next && reinterpret_cast<unsigned char*>(block) + block->size == reinterpret_cast<unsigned char*>(block->next)) {
        block->size += block->next->size;
        block->next = block->next->next;
    }
    if (previous && reinterpret_cast<unsigned char*>(previous) + previous->size == reinterpret_cast<unsigned char*>(block)) {
        previous->size += block->size;
        previous->next = block->next;
    }
}
}
