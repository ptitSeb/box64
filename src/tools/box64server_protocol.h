// SPDX-License-Identifier: MIT
#ifndef __BOX64SERVER_PROTOCOL_H__
#define __BOX64SERVER_PROTOCOL_H__

#include <sys/socket.h>
#include <sys/un.h>

#include "box64server.h"

#define BOX64SERVER_PROTOCOL     7
#define BOX64SERVER_ABI_VERSION  4
#define BOX64SERVER_CACHE_FORMAT 5

typedef struct box64server_abi_s {
    uint32_t abi_version;
    uint32_t cache_format;
    uint32_t compiler;
    uint32_t backend;
    uint32_t page_size;
    uint32_t build_flags;
    uint64_t cpu_features;
    uint64_t state_layout;
} box64server_abi_t;

typedef struct {
    box64server_abi_t abi;
    uint32_t protocol;
    uint32_t mode;
} box64server_hello_t;

enum box64server_result {
    BOX64SERVER_MISS,
    BOX64SERVER_CACHED,
};

typedef struct box64server_request_s {
    dynarec_snapshot_t snapshot;
    dynarec_lock_snapshot_t locks;
} box64server_request_t;

typedef struct box64server_reply_s {
    uint32_t status;
    uint32_t reserved;
    dynarec_artifact_t artifact;
} box64server_reply_t;

typedef struct {
    box64server_request_t request;
    box64server_reply_t reply;
} box64server_block_t;

box64server_block_t* Box64ServerFetch(uintptr_t addr, int is32bits);
box64server_abi_t Box64ServerABI(void);
socklen_t Box64ServerAddress(struct sockaddr_un* addr);
int Box64ServerIsPeer(int fd);
uint64_t Box64ServerChecksum(const void* data, size_t size);
int Box64ServerArtifactValid(const dynarec_snapshot_t* request, const dynarec_artifact_t* artifact);

#endif
