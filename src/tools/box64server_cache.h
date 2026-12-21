// SPDX-License-Identifier: MIT
#ifndef __BOX64SERVER_CACHE_H__
#define __BOX64SERVER_CACHE_H__

#include "box64server_protocol.h"

typedef struct {
    box64server_abi_t abi;
    dynarec_snapshot_t request;
} cache_key_t;

typedef struct {
    int directory;
    int usage;
} box64server_cache_t;

int OpenBox64ServerCacheUsage(int directory);
void PruneBox64ServerCache(const box64server_cache_t* cache, const box64server_abi_t* abi);
int ReadBox64ServerCache(int directory, int writable, uint64_t hash, const cache_key_t* key, uintptr_t guest_rip, const dynarec_lock_snapshot_t* locks, dynarec_artifact_t* artifact);
void WriteBox64ServerCache(const box64server_cache_t* cache, uint64_t hash, const cache_key_t* key, const dynarec_artifact_t* artifact);

#endif
