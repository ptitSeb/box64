// SPDX-License-Identifier: MIT
#ifndef __DYNAREC_ARM_ARCH_H__
#define __DYNAREC_ARM_ARCH_H__

#include <stddef.h>

#include "x64emu.h"
#include "box64context.h"
#include "box64cpu.h"
#include "dynarec_arm64_private.h"

// Get size of arch-specific info (can be 0)
size_t get_size_arch(dynarec_arm_t* dyn);
//populate the array
void* populate_arch(dynarec_arm_t* dyn, void* p, size_t sz);
#ifdef _WIN32
#include <winnt.h>
//adjust flags and cached SIMD/x87 state after a Windows JIT fault
void adjust_arch(dynablock_t* db, x64emu_t* emu, ARM64_NT_CONTEXT* p, uintptr_t x64pc);
#else
#include <ucontext.h>
//adjust flags and more
void adjust_arch(dynablock_t* db, x64emu_t* emu, ucontext_t* p, uintptr_t x64pc);
#endif
// Check if instruction can be regenerated for unaligned access
int arch_unaligned(dynablock_t* db, uintptr_t x64pc);
// Check if instruction uses LRCPC so it can be regenerated without it
int arch_lrcpc(dynablock_t* db, uintptr_t x64pc);
void add_lrcpc_address(uintptr_t addr);
int is_addr_lrcpc(uintptr_t addr);
int mark_db_lrcpc(dynablock_t* db, uintptr_t x64pc);
#endif // __DYNAREC_ARM_ARCH_H__
