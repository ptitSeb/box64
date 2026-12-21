// SPDX-License-Identifier: MIT
#ifndef __DYNAREC_SNAPSHOT_H__
#define __DYNAREC_SNAPSHOT_H__

#include <stddef.h>
#include <stdint.h>

#if defined(DYNAREC) && (defined(ARM64) || defined(RV64) || defined(LA64)) && defined(__linux__) && !defined(WOW64) && !defined(BOX64EC) && !defined(TERMUX) && !defined(ANDROID) && !defined(__ANDROID__)
#define BOX64_HAVE_SERVER

#define DYNAREC_SNAPSHOT_MAX_BYTES    4096
#define DYNAREC_SNAPSHOT_MAX_OUTPUT   65536
#define DYNAREC_SNAPSHOT_MAX_LITERALS 1024
#define DYNAREC_SNAPSHOT_MAX_LOCKS    256
#define DYNAREC_SNAPSHOT_LOOKAHEAD    16

#define DYNAREC_SNAPSHOT_FILE_SETTINGS(X) \
    X(dynarec_bigblock)                   \
    X(dynarec_callret)                    \
    X(dynarec_safeflags)                  \
    X(dynarec_strongmem)

#define DYNAREC_SNAPSHOT_GLOBAL_SETTINGS(X) \
    X(cputype)                              \
    X(dynarec_aligned_atomics)              \
    X(dynarec_df)                           \
    X(dynarec_div0)                         \
    X(dynarec_fastnan)                      \
    X(dynarec_fastround)                    \
    X(dynarec_forward)                      \
    X(dynarec_nativeflags)                  \
    X(dynarec_noarch)                       \
    X(dynarec_pause)                        \
    X(dynarec_x87double)                    \
    X(ignoreint3)                           \
    X(sse_flushto0)                         \
    X(x87fip)                               \
    X(x87_no80bits)

#define DYNAREC_SNAPSHOT_SETTINGS(X)  \
    DYNAREC_SNAPSHOT_FILE_SETTINGS(X) \
    DYNAREC_SNAPSHOT_GLOBAL_SETTINGS(X)

typedef struct dynarec_snapshot_s {
    uint64_t guest_rip;
    uint64_t file_id;
    uint64_t file_offset;
    uint32_t size;
    uint8_t is32bits;
    uint8_t file_mapped;
    uint8_t relocate;
    uint8_t wine;
    uint8_t elf_mapped;
    uint8_t reserved[3];
#define X(name) int32_t name;
    DYNAREC_SNAPSHOT_SETTINGS(X)
#undef X
    uint8_t bytes[DYNAREC_SNAPSHOT_MAX_BYTES];
    // Two memory-ordering annotations per byte, indexed by guest RIP offset.
    uint8_t memory_order[DYNAREC_SNAPSHOT_MAX_BYTES / 2];
} dynarec_snapshot_t;

typedef struct dynarec_lock_snapshot_s {
    uint64_t count;
    uintptr_t addresses[DYNAREC_SNAPSHOT_MAX_LOCKS];
} dynarec_lock_snapshot_t;

typedef struct dynarec_lock_dependency_s {
    uint64_t address;
    uint32_t rip_relative;
    uint32_t locked;
} dynarec_lock_dependency_t;

static inline unsigned DynarecSnapshotMemoryOrder(const dynarec_snapshot_t* snapshot, size_t offset)
{
    return (snapshot->memory_order[offset / 2] >> (4 * (offset % 2))) & 15;
}

// A count greater than capacity means the snapshot is incomplete.
static inline int DynarecSnapshotIsLockAddress(const dynarec_lock_snapshot_t* locks, uintptr_t address)
{
    if (locks->count > DYNAREC_SNAPSHOT_MAX_LOCKS)
        return 1;
    for (size_t i = 0; i < locks->count; ++i)
        if (locks->addresses[i] == address)
            return 1;
    return 0;
}

enum dynarec_literal_kind {
    DYNAREC_LITERAL_BITS,
    DYNAREC_LITERAL_SYMBOL,
    DYNAREC_LITERAL_GUEST_ADDRESS,
    DYNAREC_LITERAL_JUMP_TABLE,
};

typedef struct dynarec_literal_s {
    uint64_t value;
    uint32_t kind;
    uint32_t reserved;
} dynarec_literal_t;

typedef struct dynarec_artifact_s {
    uint32_t native_size;
    uint32_t instsize_size;
    uint32_t arch_size;
    uint32_t prefix_size;
    uint32_t instruction_count;
    uint32_t literal_count;
    uint32_t callret_count;
    uint32_t guest_size;
    uint32_t data_size;
    uint32_t lock_count;
    // Native code, instruction sizes, recovery data, CALLRET sites, literals, and lock dependencies.
    _Alignas(uint64_t) uint8_t data[DYNAREC_SNAPSHOT_MAX_OUTPUT];
} dynarec_artifact_t;

static inline const dynarec_lock_dependency_t* DynarecArtifactLockDependencies(const dynarec_artifact_t* artifact)
{
    return (const dynarec_lock_dependency_t*)(artifact->data + artifact->data_size - artifact->lock_count * sizeof(dynarec_lock_dependency_t));
}

int CompileDynarecSnapshot(const dynarec_snapshot_t* snapshot, uintptr_t guest_rip,
    const dynarec_lock_snapshot_t* locks, dynarec_artifact_t* artifact);
#endif

#endif
