#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE

#include "allocator.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>

#define ARENA_SIZE (1024 * 1024)
#define COUNT 4000
#define ROUNDS 12

typedef struct {
    double alloc_ns, free_ns, utilization, efficiency;
    size_t attempts, successes;
} Result;

static uint32_t next_random(uint32_t *state) {
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state >> 8;
}

static double elapsed(struct timespec start, struct timespec end) {
    return (double)(end.tv_sec - start.tv_sec) * 1e9 + end.tv_nsec - start.tv_nsec;
}

static int read_clock(struct timespec *now) {
    if (clock_gettime(CLOCK_MONOTONIC, now) == 0) return 0;
    perror("clock_gettime");
    return 1;
}

static int measure_rounds(Allocator *allocator, const size_t *sizes,
                          const size_t *order, void **pointers,
                          void **released, Result *result) {
    *result = (Result){0};
    for (int round = 0; round < ROUNDS; ++round) {
        struct timespec start, end;
        if (read_clock(&start)) return 1;
        for (size_t i = 0; i < COUNT; ++i) pointers[i] = alloc(allocator, sizes[i]);
        if (read_clock(&end)) return 1;
        result->alloc_ns += elapsed(start, end);
        result->attempts += COUNT;
        result->utilization += (double)allocator->requested / allocator->capacity;
        if (allocator->occupied)
            result->efficiency += (double)allocator->requested / allocator->occupied;
        size_t count = 0;
        for (size_t i = 0; i < COUNT; ++i)
            if (pointers[order[i]]) released[count++] = pointers[order[i]];
        result->successes += count;
        if (read_clock(&start)) return 1;
        for (size_t i = 0; i < count; ++i) freeBlock(allocator, released[i]);
        if (read_clock(&end)) return 1;
        result->free_ns += elapsed(start, end);
    }
    result->alloc_ns /= result->attempts;
    result->free_ns = result->successes ? result->free_ns / result->successes : 0;
    result->utilization /= ROUNDS;
    result->efficiency /= ROUNDS;
    return 0;
}

static int measure(Algorithm algorithm, const size_t *sizes,
                   const size_t *order, Result *result) {
    int status = 1;
    void *memory = mmap(NULL, ARENA_SIZE, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    memset(memory, 0, ARENA_SIZE);
    Allocator *allocator = createMemoryAllocator(memory, ARENA_SIZE, algorithm);
    void **pointers = malloc(COUNT * sizeof(void *));
    void **released = malloc(COUNT * sizeof(void *));
    if (!allocator || !pointers || !released) {
        fprintf(stderr, "Cannot allocate experiment buffers\n");
    } else {
        status = measure_rounds(allocator, sizes, order, pointers, released, result);
    }
    free(released);
    free(pointers);
    destroyMemoryAllocator(allocator);
    if (munmap(memory, ARENA_SIZE) == -1) {
        perror("munmap");
        status = 1;
    }
    return status;
}

int main(void) {
    const char *names[] = {"fixed64", "mixed", "boundary"};
    static size_t sizes[COUNT], order[COUNT];
    printf("scenario,algorithm,repeat,attempts,successes,alloc_ns_per_attempt,"
           "free_ns_per_success,utilization,block_efficiency\n");
    for (int scenario = 0; scenario < 3; ++scenario) {
        uint32_t state = 19;
        const size_t choices[] = {33, 65, 129, 257, 513, 1025};
        for (size_t i = 0; i < COUNT; ++i) {
            if (scenario == 0) sizes[i] = 64;
            else if (scenario == 1) sizes[i] = 1 + next_random(&state) % 2048;
            else sizes[i] = choices[next_random(&state) % 6];
            order[i] = i;
        }
        for (size_t i = COUNT - 1; i > 0; --i) {
            size_t j = next_random(&state) % (i + 1);
            size_t temporary = order[i];
            order[i] = order[j];
            order[j] = temporary;
        }
        for (int repeat = -1; repeat < 7; ++repeat) {
            for (int k = 0; k < 2; ++k) {
                Algorithm algorithm = (k + repeat + 1) % 2 ? POWER_OF_TWO : BEST_FIT;
                Result result;
                if (measure(algorithm, sizes, order, &result)) return 1;
                if (repeat < 0) continue;
                printf("%s,%s,%d,%zu,%zu,%.6f,%.6f,%.6f,%.6f\n",
                       names[scenario], algorithm == BEST_FIT ? "best_fit" : "power_of_two",
                       repeat, result.attempts, result.successes, result.alloc_ns,
                       result.free_ns, result.utilization, result.efficiency);
            }
        }
    }
    if (fflush(stdout) == EOF || ferror(stdout)) {
        fprintf(stderr, "Cannot write results\n");
        return 1;
    }
    return 0;
}
