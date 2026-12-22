// SPDX-License-Identifier: MIT
#ifndef __VOLATILE_FENCES_H__
#define __VOLATILE_FENCES_H__

#include <stddef.h>
#include <stdint.h>

// Central registry for volatile memory-model annotations that make the x86 memory model work on weakly-ordered hosts.
//
// Two primitives are managed here:
//   - ranges: a guest address range with a strongmem level override
//   - points: a guest instruction address that needs an explicit fence
//
// Detectors and parsers register ranges and points, DynaRec queries this module and emits fences where it is told to.

typedef enum volatile_range_e {
    VOLATILE_RANGE_METADATA = 0, // Windows PE volatile metadata: no generic strongmem
    VOLATILE_RANGE_TSO,          // ranges that need full x86 TSO emulation
} volatile_range_t;

// Register a range.
int VolatileFenceAddRange(volatile_range_t kind, uintptr_t start, uintptr_t end);

// Forget the metadata ranges of an unmapped image. Its fence points stay, they only count inside a range.
void VolatileFenceRemoveMetadataRange(uintptr_t start, uintptr_t end);

// Register a metadata fence point.
void VolatileFenceAddMetadataPoint(uintptr_t ip);

// Strongmem level for ip.
int VolatileFenceGetLevel(uintptr_t ip, int default_level, int* needs_fence);

// Pack two addresses per byte. Each nibble holds the level and an explicit fence bit.
#define VOLATILE_FENCE_BIT 8
void VolatileFenceCopy(uintptr_t ip, size_t size, int default_level, uint8_t* out);

// Whether the Unity workaround needs a fence for this memory access.
int VolatileFenceNeedsUnityFence(uintptr_t ip, int64_t disp);

#endif // __VOLATILE_FENCES_H__
