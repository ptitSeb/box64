// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <errno.h>
#include <string.h>

#include "os.h"
#include "debug.h"
#include "box64context.h"
#include "box64cpu.h"
#include "emu/x64emu_private.h"
#include "emu/x64run_private.h"
#include "x64emu.h"
#include "box64stack.h"
#include "x64trace.h"
#include "dynablock.h"
#include "dynarec_native.h"
#include "dynablock_private.h"
#include "custommem.h"
#include "x64test.h"
#include "volatile_fences.h"

#include "dynarec_arch.h"
#include "dynarec_helper.h"

#define READ_VOLATILE_FENCE()                                                                                     \
    do {                                                                                                          \
        int needs_fence;                                                                                          \
        dyn->insts[ninst].x64.strongmem = VolatileFenceGetLevel(ip, BOX64DRENV(dynarec_strongmem), &needs_fence); \
        dyn->insts[ninst].x64.volatile_fence = needs_fence;                                                       \
    } while (0)
#ifdef BOX64EC
#include "box64ec.h"
#endif

#ifndef STEP
#error No STEP defined
#endif

#if STEP == 0
#ifndef PROT_READ
#define PROT_READ 0x1
#endif
#if !defined(_WIN32) && !defined(__MINGW32__) && !defined(BOX64EC)
#include "elfloader.h"

static uintptr_t skip_x86_nops_for_boundary(uintptr_t addr)
{
    uintptr_t limit = addr + 64;
    uintptr_t page_end = (addr & ~(uintptr_t)0xFFF) + 0x1000;
    if (limit > page_end) limit = page_end;
    if (!(getProtection(addr) & PROT_READ)) return addr;

    while (addr < limit) {
        const uint8_t* p = (const uint8_t*)addr;
        uint8_t b = p[0];
        if (b == 0x90 || b == 0xCC) {
            addr += 1;
            continue;
        }
        // Skip optional 0x66 / 0x2E prefixes before 0x90 or 0x0F 0x1F multi-byte NOP
        uintptr_t q = addr;
        while (q < limit && (*(const uint8_t*)q == 0x66 || *(const uint8_t*)q == 0x2E))
            ++q;
        if (q < limit && *(const uint8_t*)q == 0x90) {
            addr = q + 1;
            continue;
        }
        if (q + 2 < limit && *(const uint8_t*)q == 0x0F && *(const uint8_t*)(q + 1) == 0x1F) {
            uint8_t modrm = *(const uint8_t*)(q + 2);
            uint8_t mod = modrm >> 6;
            uint8_t rm = modrm & 7;
            uintptr_t next = q + 3;
            if (mod != 3 && rm == 4) {
                if (next >= limit) break;
                uint8_t sib = *(const uint8_t*)next++;
                if (mod == 0 && (sib & 7) == 5) next += 4;
            } else if (mod == 0 && rm == 5) {
                next += 4;
            }
            if (mod == 1)
                next += 1;
            else if (mod == 2)
                next += 4;
            if (next <= limit) {
                addr = next;
                continue;
            }
        }
        break;
    }
    return addr;
}
#endif

// Fail-close guard for page-boundary decode hazards:
// if we cannot read a full x86 max instruction window, stop block build early.
static int dynarec_can_read_window(uintptr_t addr, uintptr_t size)
{
    if(!size)
        return 1;
    uintptr_t end = addr + size - 1;
    if(end < addr)
        return 0;

    uintptr_t cur = addr;
    while(1) {
        if(!(getProtection(cur) & PROT_READ))
            return 0;
        uintptr_t page_end = (cur & ~(box64_pagesize - 1)) + box64_pagesize - 1;
        if(end <= page_end)
            return 1;
        cur = page_end + 1;
    }
}
#endif

#define X64_PREFIX_LOCK     1
#define X64_PREFIX_REP_F2   2
#define X64_PREFIX_REP_F3   3
#define X64_PREFIX_SEG0     4
#define X64_PREFIX_FS       5
#define X64_PREFIX_GS       6
#define X64_PREFIX_66       7
#define X64_PREFIX_67       8
#define X64_PREFIX_REX      9

static const uint8_t x64_prefix_kind[256] = {
    [0x26] = X64_PREFIX_SEG0,
    [0x2e] = X64_PREFIX_SEG0,
    [0x36] = X64_PREFIX_SEG0,
    [0x3e] = X64_PREFIX_SEG0,
    [0x40] = X64_PREFIX_REX,
    [0x41] = X64_PREFIX_REX,
    [0x42] = X64_PREFIX_REX,
    [0x43] = X64_PREFIX_REX,
    [0x44] = X64_PREFIX_REX,
    [0x45] = X64_PREFIX_REX,
    [0x46] = X64_PREFIX_REX,
    [0x47] = X64_PREFIX_REX,
    [0x48] = X64_PREFIX_REX,
    [0x49] = X64_PREFIX_REX,
    [0x4a] = X64_PREFIX_REX,
    [0x4b] = X64_PREFIX_REX,
    [0x4c] = X64_PREFIX_REX,
    [0x4d] = X64_PREFIX_REX,
    [0x4e] = X64_PREFIX_REX,
    [0x4f] = X64_PREFIX_REX,
    [0x64] = X64_PREFIX_FS,
    [0x65] = X64_PREFIX_GS,
    [0x66] = X64_PREFIX_66,
    [0x67] = X64_PREFIX_67,
    [0xf0] = X64_PREFIX_LOCK,
    [0xf2] = X64_PREFIX_REP_F2,
    [0xf3] = X64_PREFIX_REP_F3,
};

uintptr_t native_pass(dynarec_native_t* dyn, uintptr_t addr, int alternate, int is32bits, int inst_max)
{
    int ok = 1;
    int ninst = 0;
    int j64;
    uintptr_t ip = addr;
    uintptr_t init_addr = addr;
    rex_t rex;
    int rep = 0;    // 0 none, 1=F2 prefix, 2=F3 prefix
    int need_epilog = 1;
    // Clean up (because there are multiple passes)
    dyn->f = status_unk;
    dyn->forward = 0;
    dyn->forward_to = 0;
    dyn->forward_size = 0;
    dyn->forward_ninst = 0;
    #if !defined(RV64)
    dyn->ymm_zero = 0;
    #endif
    dyn->is_file_mapped = IsAddrElfOrFileMapped(addr);
    #if STEP == 0
    memset(&dyn->insts[ninst], 0, sizeof(instruction_native_t));
    #endif
    fpu_reset(dyn);
    ARCH_INIT();
    int reset_n = -1; // -1 no reset; -2 reset to 0; else reset to the state of reset_n
    dyn->last_ip = (alternate || (dyn->insts && dyn->insts[0].pred_sz)) ? 0 : ip; // RIP is always set at start of block unless there is a predecessor!
    int stopblock = 2 + !dyn->is_file_mapped;                          // if block is in elf memory or file mapped memory, it can be extended with BOX64DRENV(dynarec_bigblock)==2, else it needs 3
    // ok, go now
    INIT;
    #if STEP == 0
    uintptr_t cur_page = ALIGN_DOWN(addr);
    #endif
    while(ok) {
        #if STEP == 0
        int stop_for_guard = 0;
        if(cur_page != (ALIGN_DOWN(addr))) {
            cur_page = ALIGN_DOWN(addr);
            uint32_t prot = getProtection(addr);
            if(!(prot&PROT_READ) || !(prot&PROT_EXEC) || checkInHotPage(addr) || (addr>dyn->end)) {
                stop_for_guard = 1;
            }
            if(prot&PROT_NEVERCLEAN)
                dyn->always_test = 1;
        }
        if(stop_for_guard) {
            dynarec_log(LOG_INFO, "Stopping dynablock because of protection/hotpage/mmap/decode-window at %p -> %p inst=%d\n", (void*)dyn->start, (void*)addr, ninst);
            if(ninst && interblock_flags_needed(dyn, addr, rex.is32bits))
                dyn->insts[ninst - 1].x64.need_after |= X_PEND;
            need_epilog = 1;
            break;
        }
        // This test is here to prevent things like TABLE64 to be out of range
        // native_size is not exact at this point, but it should be larger, not smaller, and not by a huge margin anyway
        // so it's good enough to avoid overflow in relative to PC data fectching
        if(ninst >= inst_max) {
            if(ninst && interblock_flags_needed(dyn, addr, rex.is32bits))
                dyn->insts[ninst - 1].x64.need_after |= X_PEND;
            need_epilog = 1;
            break;
        }
        #endif
        if(!ninst && dyn->need_x87check) {
            NATIVE_RESTORE_X87PC();
        }
        ip = addr;
        #if defined(ARM64) || defined(LA64) || defined(RV64)
        if(!ninst) {
            if (BOX64DRENV(dynarec_callret) >= 3)
                doEnterBlock(dyn, 0, x1, x2, x3);
            if(dyn->always_test)
                checkCRC(dyn, 0);
            #if defined(RV64)
            #if STEP > 0
            if (dyn->simd_used) simd_prepare_entry(dyn, 0, 1);
            #endif
            #else
            if(dyn->insts[0].preload_xmmymm) {
                doPreload(dyn, 0);
            }
            #endif
            ENDPREFIX;
        }
        #endif
        fpu_propagate_stack(dyn, ninst);
        if (reset_n!=-1) {
            dyn->last_ip = 0;
            if(reset_n==-2) {
                MESSAGE(LOG_DEBUG, "Reset Caches to zero\n");
                dyn->f = status_unk;
                fpu_reset(dyn);
                ARCH_RESET();
            } else {
                fpu_reset_cache(dyn, ninst, reset_n);
                dyn->f = dyn->insts[reset_n].f_exit;
                if(dyn->insts[ninst].x64.barrier&BARRIER_FLOAT) {
                    MESSAGE(LOG_DEBUG, "Apply Barrier Float\n");
                    fpu_reset(dyn);
                }
                if(dyn->insts[ninst].x64.barrier&BARRIER_FLAGS) {
                    MESSAGE(LOG_DEBUG, "Apply Barrier Flags\n");
                    dyn->f = status_unk;
                }
            }
            reset_n = -1;
        }
        #if STEP > 0
        else if(ninst && (dyn->insts[ninst].pred_sz>1 || (dyn->insts[ninst].pred_sz==1 && dyn->insts[ninst].pred[0]!=ninst-1)))
            dyn->last_ip = 0;   // reset IP if some jump are coming here
        #endif
        MESSAGE(LOG_DUMP, "New Instruction %s:%p, native:%p\n", is32bits?"x86":"x64",(void*)addr, (void*)dyn->block);
        #if defined(RV64) && STEP > 0
        if (dyn->simd_used) simd_prepare_entry(dyn, ninst, 0);
        #endif
        NEW_INST;
        #if defined(BOX64EC) && STEP > 1
        // linked blocks and backward jumps can loop without leaving the JIT: check the suspend doorbell at
        // block entry and before backward jumps (not inside a SEVL/WFE pair), x1 is free between opcodes
        if (!dyn->insts[ninst].wfe && (!ninst || (dyn->insts[ninst].x64.jmp && dyn->insts[ninst].x64.jmp <= ip))) {
            LDRw_U12(x1, xEmu, offsetof(x64emu_t, suspend_doorbell));
            CBZw(x1, 8);
            UDF(BOX64EC_JIT_SUSPEND_OPCODE);
        }
        #endif
        #ifdef ARCH_NOP
        if(dyn->insts[ninst].x64.alive && dyn->insts[ninst].x64.self_loop)
            CALLRET_LOOP();
        #endif
        if(!ninst) {
            GOTEST(x1, x2);
        }
        if(dyn->insts[ninst].pred_sz>1) {SMEND();}
        #if STEP > 1
        if (dyn->insts[ninst].lock) {
            WILLWRITELOCK(dyn->insts[ninst].lock);
        } else if (dyn->insts[ninst].will_write) {
            WILLWRITE();
        }
        #endif
        #if STEP > 1 || (STEP == 1 && defined(ARM64))
        int is_opcode_volatile = dyn->insts[ninst].x64.volatile_fence;
        #endif
        #if defined(ARM64) && STEP == 1
        if(is_opcode_volatile && cpuext.lrcpc && cpuext.lrcpc2 && cpuext.uscat) dyn->insts[ninst].use_lrcpc = 1;
        #endif
        #if STEP > 1
        #ifdef ARM64
        if (is_opcode_volatile && dyn->insts[ninst].use_lrcpc && dyn->insts[ninst].lock)
            NOLRCPC();
        #endif
        if (is_opcode_volatile && !dyn->insts[ninst].lock) {
            #ifdef ARM64
            if(!dyn->insts[ninst].use_lrcpc) {
            #endif
            if(dyn->insts[ninst].will_write)
                DMB_ISHST();
            #ifdef ARM64
            } else {
                SMEND();
            }
            #endif
        }

        #endif
        if (BOX64DRENV(dynarec_dump) && (!BOX64ENV(dynarec_dump_range_end) || (ip >= BOX64ENV(dynarec_dump_range_start) && ip < BOX64ENV(dynarec_dump_range_end)))) {
            dyn->need_dump = BOX64DRENV(dynarec_dump) == 3 && STEP != 3 ? 0 : BOX64DRENV(dynarec_dump);
        }
        if(BOX64ENV(dynarec_test) && (!BOX64ENV(dynarec_test_end) || (ip>=BOX64ENV(dynarec_test_start) && ip<BOX64ENV(dynarec_test_end)))) {
            int need_dump = dyn->need_dump;
            if (BOX64ENV(dynarec_test_nodump)) dyn->need_dump = 0;
            MESSAGE(LOG_DUMP, "TEST STEP ----\n");
            extcache_native_t save;
            fpu_save_and_unwind(dyn, ninst, &save);
            #if defined(LA64) || defined(RV64)
            UP32_READALL();
            #endif
            fpu_reflectcache(dyn, ninst, x1, x2, x3);
            GO_TRACE(x64test_step, 1, x5);
            fpu_unreflectcache(dyn, ninst, x1, x2, x3);
            fpu_unwind_restore(dyn, ninst, &save);
            MESSAGE(LOG_DUMP, "----------\n");
            dyn->need_dump = need_dump;
        }
        #ifdef HAVE_TRACE
        else if(my_context->dec && BOX64ENV(dynarec_trace)) {
            if(IsTraceAddr(ip))  {
                MESSAGE(LOG_DUMP, "TRACE ----\n");
                #if defined (SPILL_NF_REGISTERS)
                if (BOX64ENV(dynarec_nativeflags)) SPILL_NF_REGISTERS;
                #endif
                #if defined(LA64) || defined(RV64)
                UP32_READALL();
                #endif
                fpu_reflectcache(dyn, ninst, x1, x2, x3);
                GO_TRACE(PrintTrace, 1, x5);
                fpu_unreflectcache(dyn, ninst, x1, x2, x3);
                #if defined (RESTORE_NF_REGISTERS)
                if (BOX64ENV(dynarec_nativeflags)) RESTORE_NF_REGISTERS;
                #endif
                MESSAGE(LOG_DUMP, "----------\n");
            }
        }
        #endif

        uint8_t pk = PK(0);
        
        rex.rex = 0;
        rex.seg = 0;
        rex.offset = 0;
        rex.is32bits = is32bits;
        rex.is66 = 0;
        rex.is67 = 0;
        rex.isf0 = 0;
        rex.rep = 0;
        uint8_t prefix = x64_prefix_kind[pk];
        while(prefix && (prefix!=X64_PREFIX_REX || !is32bits)) {
            switch (prefix) {
                case X64_PREFIX_LOCK: rex.isf0 = 1; rex.rex = 0; break;
                case X64_PREFIX_REP_F2: rex.rep = 1; rex.rex = 0; break;
                case X64_PREFIX_REP_F3: rex.rep = 2; rex.rex = 0; break;
                case X64_PREFIX_SEG0: rex.seg = 0; rex.rex = 0; break;
                case X64_PREFIX_FS: rex.seg = _FS; rex.rex = 0; break;
                case X64_PREFIX_GS: rex.seg = _GS; rex.rex = 0; break;
                case X64_PREFIX_66: rex.is66 = 1; rex.rex = 0; break;
                case X64_PREFIX_67: rex.is67 = 1; rex.rex = 0; break;
                case X64_PREFIX_REX: rex.rex = pk; break;
            }
            ++addr;
            pk = PK(0);
            prefix = x64_prefix_kind[pk];
        }
        if(rex.isf0) {
            if(rex.is66 && !rex.w)
                addr = dynarec64_66F0(dyn, addr, ip, ninst, rex, &ok, &need_epilog);
            else
                addr = dynarec64_F0(dyn, addr, ip, ninst, rex, &ok, &need_epilog);
        } else if(rex.is66)
            addr = dynarec64_66(dyn, addr, ip, ninst, rex, &ok, &need_epilog);
        else
            addr = dynarec64_00(dyn, addr, ip, ninst, rex, &ok, &need_epilog);
        if(dyn->abort)
            return ip;
        #if defined(RV64) && STEP == 2
        dyn->insts[ninst].epilog = dyn->native_size;
        #endif
        #if defined(RV64) && STEP > 0
        if (ok > 0 && dyn->simd_used) simd_prepare_entry(dyn, ninst + 1, 1);
        #endif
        INST_EPILOG;

        #if STEP > 1
        if (dyn->insts[ninst].lock)
            DMB_ISH();
        else if (is_opcode_volatile) {
            #ifdef ARM64
            if(!dyn->insts[ninst].use_lrcpc) {
            #endif
            if(dyn->insts[ninst].will_read)
                DMB_ISHLD();
            #ifdef ARM64
            }
            #endif
        } 
        #endif
        fpu_reset_scratch(dyn);
        int next = ninst+1;
        #if STEP > 0
        if(dyn->insts[ninst].x64.has_next && dyn->insts[next].x64.barrier) {
            if(dyn->insts[next].x64.barrier&BARRIER_FLOAT) {
                #if defined (RV64) || defined(LA64) || defined(PPC64LE)
                uint8_t tmp1, tmp2, tmp3;
                if(dyn->insts[next].nat_flags_fusion) get_free_scratch(dyn, next, &tmp1, &tmp2, &tmp3, x1, x2, x3, x4, x5);
                else { tmp1=x1; tmp2=x2; tmp3=x3; }
                fpu_purgecache(dyn, ninst, 0, tmp1, tmp2, tmp3);
                #else
                fpu_purgecache(dyn, ninst, 0, x1, x2, x3, 0);
                #endif
            }
            if (dyn->insts[next].x64.barrier & BARRIER_FLAGS) {
                dyn->f = status_unk;
                dyn->last_ip = 0;
            }
        }
        #if defined(ARM64) || defined(LA64)
        if(dyn->insts[ninst].x64.has_next && dyn->insts[ninst+1].preload_xmmymm) {
            doPreload(dyn, ninst+1);
        }
        #endif
        #endif
        #ifndef PROT_READ
        #define PROT_READ 1
        #endif
        #if STEP == 0
        if(ok && is_addr_autosmc(ip)) {
            // this is the last opcode, because it will write in current block if not stopped
            ok = 0;
            need_epilog = 1;
            // as at the other block ends, the next block may read the flags this opcode set
            if(interblock_flags_needed(dyn, addr, rex.is32bits))
                dyn->insts[ninst].x64.need_after |= X_PEND;
        }
        #endif
        #if STEP != 0
        if(!ok && !need_epilog && (addr < (dyn->start+dyn->isize))) {
            ok = 1;
            // we use the 1st predecessor here
            if((ninst+1)<dyn->size && !dyn->insts[ninst+1].x64.alive) {
                // reset fpu value...
                dyn->f = status_unk;
                fpu_reset(dyn);
                while((ninst+1)<dyn->size && !dyn->insts[ninst+1].x64.alive) {
                    // may need to skip opcodes to advance
                    ++ninst;
                    NEW_INST;
                    MESSAGE(LOG_DEBUG, "Skipping unused opcode\n");
                    INST_NAME("Skipped opcode");
                    addr += dyn->insts[ninst].x64.size;
                    INST_EPILOG;
                }
                if ((ninst + 1) < dyn->size) dyn->insts[ninst + 1].x64.barrier |= BARRIER_FLOAT;
            }
            if((dyn->insts[ninst+1].x64.barrier&BARRIER_FULL)==BARRIER_FULL)
                reset_n = -2;    // hack to say Barrier!
            else {
                reset_n = getNominalPred(dyn, ninst+1);  // may get -1 if no predecessor are available
                if(reset_n==-1) {
                    reset_n = -2;
                    if(!dyn->insts[ninst].x64.has_callret) {
                        MESSAGE(LOG_DEBUG, "Warning, Reset Caches mark not found\n");
                    }
                }
            }
        }
        #else
        // check if block need to be stopped, because it's a 00 00 opcode (unreadeable is already checked earlier)
        if((ok>0) && !dyn->forward && (!(getProtection(addr+3)&PROT_READ) || !(*(uint32_t*)addr))) {
            if (dyn->need_dump) dynarec_log(LOG_NONE, "Stopping block at %p reason: %s\n", (void*)addr, "Next opcode is 00 00 00 00");
            ok = 0;
            need_epilog = 1;
            dyn->insts[ninst].x64.need_after |= X_PEND;
        }
        if(dyn->forward) {
            if(dyn->forward_to == addr && !need_epilog && ok>=0) {
                // we made it!
                reset_n = get_first_jump_addr(dyn, addr);
                if (dyn->need_dump) dynarec_log(LOG_NONE, "Forward extend block for %d bytes %s%p -> %p (ninst %d - %d)\n", dyn->forward_to - dyn->forward, dyn->insts[dyn->forward_ninst].x64.has_callret ? "(opt. call) " : "", (void*)dyn->forward, (void*)dyn->forward_to, reset_n, ninst);
                if(dyn->insts[dyn->forward_ninst].x64.has_callret && !dyn->insts[dyn->forward_ninst].x64.has_next)
                    dyn->insts[dyn->forward_ninst].x64.has_next = 1;  // this block actually continue
                dyn->forward = 0;
                dyn->forward_to = 0;
                dyn->forward_size = 0;
                dyn->forward_ninst = 0;
                ok = 1; // in case it was 0
            } else if ((dyn->forward_to < addr) || ok<=0) {
                // something when wrong! rollback
                if (dyn->need_dump) dynarec_log(LOG_NONE, "Could not forward extend block for %d bytes %p -> %p\n", dyn->forward_to - dyn->forward, (void*)dyn->forward, (void*)dyn->forward_to);
                ok = 0;
                dyn->size = dyn->forward_size;
                ninst = dyn->forward_ninst;
                addr = dyn->forward;
                dyn->forward = 0;
                dyn->forward_to = 0;
                dyn->forward_size = 0;
                dyn->forward_ninst = 0;
            }
            // else just continue
        } else if (!ok && !need_epilog && !dyn->peeking_flags && BOX64DRENV(dynarec_bigblock) && (getProtection(addr + 3) & ~PROT_READ))
            if(*(uint32_t*)addr!=0) {   // check if need to continue (but is next 4 bytes are 0, stop)
                uintptr_t next = get_closest_next(dyn, addr);
                if(next && (
                    (((next-addr)<15) && is_nops(dyn, addr, next-addr))))
                {
                    ok = 1;
                    if(dyn->insts[ninst].x64.has_callret && !dyn->insts[ninst].x64.has_next) {
                        dyn->insts[ninst].x64.has_next = 1;  // this block actually continue
                    } else {
                        // need to find back that instruction to copy the caches, as previous version cannot be used anymore
                        // and pred table is not ready yet
                        reset_n = get_first_jump_addr(dyn, next);
                    }
                    if (dyn->need_dump) dynarec_log(LOG_NONE, "Extend block %p, %s%p -> %p (ninst=%d, jump from %d)\n", dyn, dyn->insts[ninst].x64.has_callret ? "(opt. call) " : "", (void*)addr, (void*)next, ninst + 1, dyn->insts[ninst].x64.has_callret ? ninst : reset_n);
                } else if (next && (int)(next - addr) < BOX64ENV(dynarec_forward) && (getProtection(next) & PROT_READ) /*BOX64DRENV(dynarec_bigblock)>=stopblock*/) {
                    if (!((BOX64DRENV(dynarec_bigblock) < stopblock) && !isJumpTableDefault64((void*)next))) {
                        if(dyn->forward) {
                            if(next<dyn->forward_to)
                                dyn->forward_to = next;
                            reset_n = -2;
                            ok = 1;
                        } else {
                            dyn->forward = addr;
                            dyn->forward_to = next;
                            dyn->forward_size = dyn->size;
                            dyn->forward_ninst = ninst;
                            reset_n = -2;
                            ok = 1;
                        }
                    }
                }
            }
        #endif
        if(ok<0)  {
            ok = 0; need_epilog=1;
            #if STEP == 0
            if(ninst) {
                --ninst;
                if(!dyn->insts[ninst].x64.barrier) {
                    BARRIER(BARRIER_FLOAT);
                }
                ++ninst;
            }
            if(dyn->forward) {
                // stopping too soon
                dyn->size = dyn->forward_size;
                ninst = dyn->forward_ninst+1;
                addr = dyn->forward;
                dyn->forward = 0;
                dyn->forward_to = 0;
                dyn->forward_size = 0;
                dyn->forward_ninst = 0;
            }
            if(ninst && interblock_flags_needed(dyn, addr, rex.is32bits))
                dyn->insts[ninst - 1].x64.need_after |= X_PEND;
            #endif
        }
        if((ok>0) && dyn->insts[ninst].x64.has_callret) {
            reset_n = -2;
            if((ninst+1) < dyn->size) dyn->insts[ninst+1].x64.barrier |= BARRIER_FLOAT; // the next instruction starts with no cache
        }
        PURGE_YMM();
        ++ninst;
        #if STEP == 0
        memset(&dyn->insts[ninst], 0, sizeof(instruction_native_t));
        int callret_fn_boundary = 0;
        #if !defined(_WIN32) && !defined(__MINGW32__) && !defined(BOX64EC)
        if ((ok > 0) && dyn->insts[ninst - 1].x64.has_callret &&
            IsElfFunctionStart(my_context, skip_x86_nops_for_boundary(addr)))
            callret_fn_boundary = 1;
        #endif
        if ((ok > 0) && (callret_fn_boundary || ((BOX64DRENV(dynarec_bigblock) < stopblock) && !isJumpTableDefault64((void*)addr)) || (nodynarec_tree && rb_get(nodynarec_tree, addr))))
#else
        if((ok>0) && (ninst==dyn->size))
        #endif
        {
            #if STEP == 0
            if(dyn->forward) {
                // stopping too soon
                dyn->size = dyn->forward_size;
                ninst = dyn->forward_ninst+1;
                addr = dyn->forward;
                dyn->forward = 0;
                dyn->forward_to = 0;
                dyn->forward_size = 0;
                dyn->forward_ninst = 0;
            }
            #endif
            MESSAGE(LOG_DEBUG, "Stopping block %p (%d / %d)\n",(void*)init_addr, ninst, dyn->size);
            if (!dyn->need_dump && nodynarec_tree && rb_get(nodynarec_tree, addr))
                dynarec_log(LOG_INFO, "Stopping block in no-dynarec zone\n");
            --ninst;
            if(!dyn->insts[ninst].x64.barrier) {
                BARRIER(BARRIER_FLOAT);
            }
            #if STEP == 0
            if(interblock_flags_needed(dyn, addr, rex.is32bits))
                dyn->insts[ninst].x64.need_after |= X_PEND;
            #endif
            ++ninst;
            NOTEST(x3);
            #if defined (RV64) || defined(LA64) || defined(PPC64LE)
            fpu_purgecache(dyn, ninst, 0, x1, x2, x3);
            #else
            fpu_purgecache(dyn, ninst, 0, x1, x2, x3, 0);
            #endif
            jump_to_next(dyn, addr, 0, ninst, rex.is32bits);
            ok=0; need_epilog=0;
        }
    }
    if(need_epilog) {
        NOTEST(x3);
        #if defined (RV64) || defined(LA64) || defined(PPC64LE)
        fpu_purgecache(dyn, ninst, 0, x1, x2, x3);
        #else
        fpu_purgecache(dyn, ninst, 0, x1, x2, x3, 0);
        #endif
        jump_to_epilog(dyn, ip, 0, ninst);  // no linker here, it's an unknown instruction
    }
    FINI;
    MESSAGE(LOG_DUMP, "---- END OF BLOCK ---- (%d)\n", dyn->size);
    return addr;
}
