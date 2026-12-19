// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "debug.h"
#include "ranges.h"

int ranges_parse_one(const char* tok, uintptr_t* start, uintptr_t* end) {
    if (!tok)
        return 0;
    char* endptr;
    if (strchr(tok, '-')) {
        // a range: both sides are parsed independently, a 0x prefix meaning hexadecimal
        unsigned long long s = strtoull(tok, &endptr, 0);
        if (endptr == tok || *endptr != '-')
            return 0;
        char* p = endptr + 1;
        unsigned long long e = strtoull(p, &endptr, 0);
        if (endptr == p)
            return 0;
        *start = (uintptr_t)s;
        *end = (uintptr_t)e;
        return 1;
    }
    unsigned long long addr = strtoull(tok, &endptr, 0);
    if (endptr == tok)
        return 0;
    *start = (uintptr_t)addr;
    *end = (uintptr_t)addr + 1;
    return 1;
}

int ranges_parse(rbtree_t* tree, const char* str, char sep) {
    if (!tree || !str || !*str)
        return 0;
    char* tmp = box_strdup(str);
    char* p = tmp;
    int count = 0;
    while (*p) {
        while (*p == sep)
            ++p;
        if (!*p)
            break;
        char* tok = p;
        while (*p && *p != sep)
            ++p;
        char c = *p;
        *p = '\0';
        uintptr_t start, end;
        if (ranges_parse_one(tok, &start, &end) && end > start) {
            rb_set(tree, start, end, 1);
            count++;
        }
        if (!c)
            break;
        ++p;
    }
    box_free(tmp);
    return count;
}

void ranges_reset(rbtree_t** tree) {
    if (*tree) {
        rbtree_delete(*tree);
        *tree = NULL;
    }
}