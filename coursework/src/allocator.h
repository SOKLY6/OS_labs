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

Allocator *createMemoryAllocator(void *memory, size_t size, Algorithm algorithm);
void destroyMemoryAllocator(Allocator *allocator);
void *alloc(Allocator *allocator, size_t size);
void freeBlock(Allocator *allocator, void *pointer);

#endif
