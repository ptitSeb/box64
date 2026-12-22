// SPDX-License-Identifier: MIT
#ifndef __DYNAREC_RELOC_H__
#define __DYNAREC_RELOC_H__

#ifdef ARM64
#include "dynarec/arm64/dynarec_arm64_consts.h"
#define native_consts_t arm64_consts_t
#elif defined(RV64)
#include "dynarec/rv64/dynarec_rv64_consts.h"
#define native_consts_t rv64_consts_t
#elif defined(LA64)
#include "dynarec/la64/dynarec_la64_consts.h"
#define native_consts_t la64_consts_t
#elif defined(PPC64LE)
#include "dynarec/ppc64le/dynarec_ppc64le_consts.h"
#define native_consts_t ppc64le_consts_t
#else
#error Unsupported architecture
#endif

void AddRelocTable64Const(dynarec_native_t* dyn, int ninst, native_consts_t C, int pass);
void AddRelocTable64Addr(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
void AddRelocTable64RetEndBlock(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
void AddRelocTable64JmpTbl(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
void AddRelocCancelBlock(dynarec_native_t* dyn, int ninst, int pass);

#if defined(ARM64) || defined(RV64) || defined(LA64)
int Table64RelocConst(dynarec_native_t* dyn, native_consts_t symbol, int pass);
int Table64GuestAddress(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
int Table64JumpTarget(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
int Table64ReturnTarget(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass);
#endif

#ifdef BOX64_HAVE_SERVER
int Table64SnapshotLiteral(dynarec_native_t* dyn, uint64_t value, uint32_t kind, int pass);
int DynarecSnapshotRelocsValid(const dynarec_literal_t* relocs, size_t count);
int ResolveDynarecSnapshotRelocs(uint64_t* table, const dynarec_literal_t* relocs, size_t count, uintptr_t base);
#endif

#endif
