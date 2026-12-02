#include "allocator.h"
#include <stdint.h>
#include <stdlib.h>

struct Block {
    _Alignas(max_align_t) size_t size;
    size_t requested;
    Block *next;
};

Allocator *createMemoryAllocator(void *memory, size_t size, Algorithm algorithm) {
    const size_t alignment = _Alignof(max_align_t);
    size_t capacity = size / alignment * alignment;
    if (!memory || (uintptr_t)memory % alignment ||
        capacity < sizeof(Block) + alignment ||
        (algorithm != BEST_FIT && algorithm != POWER_OF_TWO))
        return NULL;

    Allocator *allocator = calloc(1, sizeof(Allocator));
    if (!allocator) return NULL;
    allocator->memory = memory;
    allocator->capacity = capacity;
    allocator->algorithm = algorithm;
    if (algorithm == BEST_FIT) {
        allocator->free_list = memory;
        *allocator->free_list = (Block){capacity, 0, NULL};
    }
    return allocator;
}

void destroyMemoryAllocator(Allocator *allocator) {
    free(allocator);
}

void *alloc(Allocator *allocator, size_t size) {
    if (!size || size > allocator->capacity - sizeof(Block)) return NULL;
    const size_t alignment = _Alignof(max_align_t);
    /* The capacity check prevents overflow during rounding. */
    size_t needed = sizeof(Block) + (size + alignment - 1) / alignment * alignment;
    Block *block;

    if (allocator->algorithm == BEST_FIT) {
        Block **best = NULL;
        for (Block **p = &allocator->free_list; *p; p = &(*p)->next)
            if ((*p)->size >= needed && (!best || (*p)->size < (*best)->size))
                best = p;
        if (!best) return NULL;
        block = *best;
        size_t remaining = block->size - needed;
        if (remaining >= sizeof(Block) + alignment) {
            Block *tail = (Block *)((unsigned char *)block + needed);
            *tail = (Block){remaining, 0, block->next};
            *best = tail;
            block->size = needed;
        } else {
            *best = block->next;
        }
    } else {
        size_t block_size = 1, index = 0;
        while (block_size < needed) {
            if (block_size > allocator->capacity / 2) return NULL;
            block_size *= 2;
            ++index;
        }
        if (allocator->bins[index]) {
            block = allocator->bins[index];
            allocator->bins[index] = block->next;
        } else {
            if (block_size > allocator->capacity - allocator->cursor) return NULL;
            block = (Block *)(allocator->memory + allocator->cursor);
            *block = (Block){block_size, 0, NULL};
            allocator->cursor += block_size;
        }
    }
    block->requested = size;
    block->next = NULL;
    allocator->requested += size;
    allocator->occupied += block->size;
    return (unsigned char *)block + sizeof(Block);
}

void freeBlock(Allocator *allocator, void *pointer) {
    if (!pointer) return;
    Block *block = (Block *)((unsigned char *)pointer - sizeof(Block));
    allocator->requested -= block->requested;
    allocator->occupied -= block->size;
    block->requested = 0;

    if (allocator->algorithm == POWER_OF_TWO) {
        size_t index = 0;
        for (size_t size = block->size; size > 1; size /= 2) ++index;
        block->next = allocator->bins[index];
        allocator->bins[index] = block;
        return;
    }
    Block *previous = NULL;
    Block **position = &allocator->free_list;
    while (*position && (unsigned char *)*position < (unsigned char *)block) {
        previous = *position;
        position = &(*position)->next;
    }
    block->next = *position;
    *position = block;
    if (block->next && (unsigned char *)block + block->size == (unsigned char *)block->next) {
        block->size += block->next->size;
        block->next = block->next->next;
    }
    if (previous && (unsigned char *)previous + previous->size == (unsigned char *)block) {
        previous->size += block->size;
        previous->next = block->next;
    }
}
