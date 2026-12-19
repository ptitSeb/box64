// SPDX-License-Identifier: MIT
#ifndef __RANGES_H_
#define __RANGES_H_

#include <stdint.h>

#include "rbtree.h"

// Parse one token, either "start-end" (a range) or a single address (kept as
// the [addr, addr+1) range. Each side is parsed independently, a 0x prefix
// meaning hexadecimal. Returns 1 on success, 0 if the token is invalid.
int ranges_parse_one(const char* tok, uintptr_t* start, uintptr_t* end);

// Parse a string of ranges separated by the character sep, and add each valid
// token to the tree as a range [start, end) with data=1. The tree must not be
// NULL. Returns the number of ranges added.
int ranges_parse(rbtree_t* tree, const char* str, char sep);

// Free the tree and set *tree to NULL.
void ranges_reset(rbtree_t** tree);

#endif //__RANGES_H_