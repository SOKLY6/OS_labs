#ifndef SEARCH_H
#define SEARCH_H
#include <stddef.h>
#include <stdint.h>
typedef struct {
    char *text, *pattern, *result;
    uint32_t *prefix;
    size_t length, pattern_length, build, pos, matched, check, used, capacity;
    int validated, built, done;
} Search;
Search *search_create(const char *body, const char **error);
const char *search_step(Search *search);
void search_destroy(Search *search);
#endif
