#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>
#include <limits.h>

typedef enum { BEST_FIT, POWER_OF_TWO } Algorithm;
typedef struct Block Block;

typedef struct {
    unsigned char *memory;
    size_t capacity, requested, occupied, cursor;
    Algorithm algorithm;
    Block *free_list;
    Block *bins[sizeof(size_t) * CHAR_BIT];
} Allocator;

/* The caller owns the arena; its address must be aligned to max_align_t. */
Allocator *createMemoryAllocator(void *memory, size_t size, Algorithm algorithm);
void destroyMemoryAllocator(Allocator *allocator);
void *alloc(Allocator *allocator, size_t size);
/* Accepts NULL or a live pointer returned by this allocator. Not thread-safe. */
void freeBlock(Allocator *allocator, void *pointer);

#endif
