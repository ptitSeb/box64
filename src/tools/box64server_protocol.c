// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "custommem.h"
#include "debug.h"
#include "dynacache_hashes.h"
#include "emu/x64emu_private.h"
#include "emu/x64run_private.h"
#include "dynarec/dynablock_private.h"
#include "dynarec/dynarec_private.h"
#include "dynarec/dynarec_arch.h"
#include "box64server_protocol.h"

uint64_t Box64ServerChecksum(const void* data, size_t size)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    const uint8_t* bytes = data;
    for (size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * UINT64_C(1099511628211);
    return hash;
}

socklen_t Box64ServerAddress(struct sockaddr_un* addr)
{
    *addr = (struct sockaddr_un) { .sun_family = AF_UNIX };
    int length = snprintf(addr->sun_path + 1, sizeof(addr->sun_path) - 1, "box64server.%lu", (unsigned long)geteuid());
    return offsetof(struct sockaddr_un, sun_path) + 1 + length;
}

int Box64ServerIsPeer(int fd)
{
    struct ucred peer;
    socklen_t length = sizeof(peer);
    return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &length) && length == sizeof(peer) && peer.uid == geteuid();
}

box64server_abi_t Box64ServerABI(void)
{
    const uint32_t state_layout[] = {
        sizeof(x64emu_t),
        offsetof(x64emu_t, df),
        offsetof(x64emu_t, eflags),
        sizeof(dynablock_t),
        offsetof(dynablock_t, jmpnext),
        JMPNEXT_SIZE,
        JMPTABL_SHIFT0,
        JMPTABL_SHIFT1,
        JMPTABL_SHIFT2,
        JMPTABL_SHIFT3,
#ifdef JMPTABL_SHIFT4
        JMPTABL_SHIFT4,
#endif
    };
    return (box64server_abi_t) {
        .abi_version = BOX64SERVER_ABI_VERSION,
        .cache_format = BOX64SERVER_CACHE_FORMAT,
        .compiler = DYNAREC_VERSION,
        .backend = ARCH_VERSION,
        .page_size = box64_pagesize,
        .build_flags = 0
#ifdef BOX32
            | 1
#endif
#ifdef HAVE_TRACE
            | 2
#endif
#ifdef GDBJIT
            | 4
#endif
#ifdef RV64
            | 8
#elif defined(LA64)
            | 16
#endif
        ,
        .cpu_features = cpuext.x,
        .state_layout = Box64ServerChecksum(state_layout, sizeof(state_layout)),
    };
}

int Box64ServerArtifactValid(const dynarec_snapshot_t* request, const dynarec_artifact_t* artifact)
{
    size_t native = artifact->native_size;
    size_t instsize = artifact->instsize_size;
    size_t arch = artifact->arch_size;
    if(artifact->lock_count > DYNAREC_SNAPSHOT_MAX_LOCKS || !artifact->guest_size || artifact->guest_size > request->size ||
       artifact->data_size > sizeof(artifact->data) || artifact->callret_count > artifact->instruction_count ||
       artifact->literal_count > DYNAREC_SNAPSHOT_MAX_LITERALS || !native || native % 8 || native > sizeof(artifact->data) ||
       !instsize || instsize % 8 || instsize > sizeof(artifact->data) - native ||
       arch > sizeof(artifact->data) - native - instsize ||
       artifact->prefix_size >= native || artifact->prefix_size % 4 ||
       !artifact->instruction_count || artifact->instruction_count > artifact->guest_size)
        return 0;

    size_t callret_offset = native + instsize + arch;
    size_t literal_offset = (callret_offset + artifact->callret_count * sizeof(callret_t) + 7) & ~(size_t)7;
    size_t lock_offset = literal_offset + artifact->literal_count * sizeof(dynarec_literal_t);
    if(lock_offset + artifact->lock_count * sizeof(dynarec_lock_dependency_t) != artifact->data_size ||
       !DynarecSnapshotRelocsValid((const dynarec_literal_t*)(artifact->data + literal_offset), artifact->literal_count) ||
       !ValidateSnapshotArch(artifact->data + native + instsize, arch, artifact->instruction_count))
        return 0;
    const dynarec_lock_dependency_t* dependencies = DynarecArtifactLockDependencies(artifact);
    for (size_t i = 0; i < artifact->lock_count; ++i)
        if (dependencies[i].rip_relative > 1 || dependencies[i].locked > 1)
            return 0;
    for (size_t i = 0; i < artifact->callret_count; ++i) {
        callret_t site;
        memcpy(&site, artifact->data + callret_offset + i * sizeof(site), sizeof(site));
        if (site.offs % 4 || site.offs + 4 > native)
            return 0;
        uint32_t insn;
        memcpy(&insn, artifact->data + site.offs, sizeof(insn));
        if (insn != ARCH_NOP)
            return 0;
    }

    const instsize_t* insts = (const instsize_t*)(artifact->data + native);
    unsigned guest_size = 0;
    size_t native_size = artifact->prefix_size;
    size_t slot = 0;
    for (unsigned i = 0; i < artifact->instruction_count; ++i) {
        if (slot == instsize || !insts[slot].x64)
            return 0;
        int more;
        do {
            if (slot == instsize)
                return 0;
            guest_size += insts[slot].x64;
            native_size += 4 * insts[slot].nat;
            more = insts[slot].x64 == 15 || insts[slot].nat == 15;
            ++slot;
        } while (more);
    }
    return guest_size == artifact->guest_size && native_size <= native && slot < instsize && !insts[slot].x64 && !insts[slot].nat;
}
