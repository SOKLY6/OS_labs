#include "common.h"
#include "search.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void search_destroy(Search *s) {
    if (s) { free(s->text); free(s->pattern); free(s->prefix); free(s->result); free(s); }
}
Search *search_create(const char *body, const char **error) {
    const char *split = strchr(body, '\n');
    if (!split) { *error = "Expected text and pattern"; return NULL; }
    size_t n = (size_t)(split-body), m = strlen(split+1);
    if (!n || !m) { *error = "Empty text or pattern"; return NULL; }
    if (n > MAX_TEXT || m > MAX_TEXT) { *error = "String too long"; return NULL; }
    Search *s = calloc(1, sizeof(*s));
    if (s) {
        s->text = strndup(body, n); s->pattern = strdup(split+1);
        s->length = n; s->pattern_length = m; s->build = 1;
        if (s->text && s->pattern) return s;
    }
    search_destroy(s); *error = "Out of memory"; return NULL;
}
static int append_position(Search *s, size_t position) {
    char value[32];
    int length = snprintf(value, sizeof(value), "%s%zu", s->used ? ";" : "", position);
    size_t needed = s->used + (size_t)length + 1;
    if (needed > s->capacity) {
        size_t capacity = s->capacity ? s->capacity * 2 : 64;
        if (capacity < needed) capacity = needed;
        char *p = realloc(s->result, capacity);
        if (!p) return -1;
        s->result = p; s->capacity = capacity;
    }
    memcpy(s->result+s->used, value, (size_t)length+1); s->used += (size_t)length;
    return 0;
}
const char *search_step(Search *s) {
    size_t budget = 65536;
    while (!s->validated && budget--) {
        if (s->check < s->length+s->pattern_length) {
            unsigned char c = s->check < s->length ? s->text[s->check] : s->pattern[s->check-s->length];
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')))
                return "Alphabet must be A-Za-z0-9";
            ++s->check;
        } else {
            s->validated = 1;
            if (s->pattern_length > s->length) { s->done = 1; return NULL; }
            s->prefix = calloc(s->pattern_length, sizeof(*s->prefix));
            if (!s->prefix) return "Out of memory";
        }
    }
    if (!s->validated) return NULL;
    budget = 65536;
    while (!s->built && budget--) {
        if (s->build == s->pattern_length) { s->built = 1; s->matched = 0; break; }
        if (s->pattern[s->build] == s->pattern[s->matched]) s->prefix[s->build++] = (uint32_t)++s->matched;
        else if (s->matched) s->matched = s->prefix[s->matched-1];
        else s->prefix[s->build++] = 0;
    }
    budget = 65536;
    while (s->built && !s->done && budget--) {
        if (s->pos == s->length) { s->done = 1; break; }
        if (s->text[s->pos] == s->pattern[s->matched]) {
            ++s->pos; ++s->matched;
            if (s->matched == s->pattern_length) {
                if (append_position(s, s->pos-s->matched) == -1) return "Out of memory";
                s->matched = s->prefix[s->matched-1];
            }
        } else if (s->matched) s->matched = s->prefix[s->matched-1];
        else ++s->pos;
    }
    return NULL;
}
