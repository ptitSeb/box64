// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <assert.h>

#include "os.h"
#include "debug.h"
#include "box64context.h"
#include "custommem.h"
#include "box64cpu.h"
#include "emu/x64emu_private.h"
#include "x64emu.h"
#include "box64stack.h"
#include "callback.h"
#include "emu/x64run_private.h"
#include "x64trace.h"
#include "dynablock.h"
#include "dynablock_private.h"
#include "alternate.h"

#include "dynarec_native.h"
#include "dynarec_arch.h"
#include "dynarec_next.h"
#include "gdbjit.h"
#include "khash.h"
#ifdef WOA
NTSYSAPI NTSTATUS NTAPI NtFlushInstructionCache(HANDLE process, const void* base, SIZE_T size);
#endif
#include "hbreak.h"

KHASH_MAP_INIT_INT64(table64, uint32_t)
KHASH_SET_INIT_INT64(nextset)
KHASH_MAP_INIT_INT64(jumpaddr, int)

#define PEEK_FLAGS_INSTS 16

typedef struct peek_flags_state_s {
    dynarec_native_t dyn;
    instruction_native_t insts[PEEK_FLAGS_INSTS + 2];
    int jmps[PEEK_FLAGS_INSTS + 2];
    uintptr_t next[PEEK_FLAGS_INSTS + 2];
} peek_flags_state_t;

typedef struct dynarec_workspace_s {
    instruction_native_t insts[MAX_INSTS + 2];
    int jmps[MAX_INSTS + 2];
    uintptr_t next[MAX_INSTS + 2];
    callret_t callrets[MAX_INSTS + 2];
    int preds[MAX_INSTS * 2 + 2]; // each conditional jump can contribute two edges.
    kh_nextset_t* nextset;
    kh_jumpaddr_t* jumpaddr;
    peek_flags_state_t peek_flags;
} dynarec_workspace_t;

// Local compilation reuses this workspace under mutex_dyndump.
static dynarec_workspace_t runtime_workspace;

void printf_x64_instruction(dynarec_native_t* dyn, zydis_dec_t* dec, instruction_x64_t* inst, const char* name) {
    uint8_t *ip = (uint8_t*)inst->addr;
    if (ip[0] == 0xcc && IsBridgeSignature(ip[1], ip[2])) {
        uintptr_t a = *(uintptr_t*)(ip+3);
        if(a==0) {
            dynarec_log(LOG_NONE, "%s%p: Exit x64emu%s\n", (dyn->need_dump == 2)?"\e[01;33m":"", (void*)ip, (dyn->need_dump == 2)?"\e[m":"");
        } else {
            dynarec_log(LOG_NONE, "%s%p: Native call to %p%s\n", (dyn->need_dump == 2)?"\e[01;33m":"", (void*)ip, (void*)a, (dyn->need_dump == 2)?"\e[m":"");
        }
    } else {
        if(dec) {
            dynarec_log(LOG_NONE, "%s%p: %s", (dyn->need_dump == 2) ? "\e[01;33m" : "", ip, DecodeX64Trace(dec, inst->addr, 1));
        } else {
            dynarec_log(LOG_NONE, "%s%p: ", (dyn->need_dump == 2)?"\e[01;33m":"", ip);
            for(int i=0; i<inst->size; ++i) {
                dynarec_log_prefix(0, LOG_NONE, "%02X ", ip[i]);
            }
            dynarec_log_prefix(0, LOG_NONE, " %s", name);
        }
        // print Call function name if possible
        if(dyn->need_dump != 3 && (ip[0]==0xE8 || ip[0]==0xE9)) { // Call / Jmp
            uintptr_t nextaddr = (uintptr_t)ip + 5 + *((int32_t*)(ip+1));
            PrintFunctionAddr(nextaddr, "=> ");
        } else if(dyn->need_dump != 3 && ip[0]==0xFF) {
            if(ip[1]==0x25) {
                uintptr_t nextaddr = (uintptr_t)ip + 6 + *((int32_t*)(ip+2));
                PrintFunctionAddr(nextaddr, "=> ");
            }
        }
        // end of line and colors
        dynarec_log_prefix(0, LOG_NONE, "%s\n", (dyn->need_dump == 2)?"\e[m":"");
    }
}

void add_next(dynarec_native_t* dyn, uintptr_t addr)
{
    if (dyn->peeking_flags) {
        if (dyn->next_sz < dyn->next_cap)
            dyn->next[dyn->next_sz++] = addr;
        return;
    }
    if (!BOX64DRENV(dynarec_bigblock))
        return;
    int ret;
    kh_put(nextset, dyn->workspace->nextset, addr, &ret);
    if(!ret)
        return;
    // add slots
    if(dyn->next_sz == dyn->next_cap) {
        printf_log(LOG_NONE, "Warning, overallocating next\n");
    }
    dyn->next[dyn->next_sz++] = addr;
}
uintptr_t get_closest_next(dynarec_native_t *dyn, uintptr_t addr) {
    // get closest, but no addresses before
    uintptr_t best = 0;
    int i = 0;
    while(i<dyn->next_sz) {
        uintptr_t next = dyn->next[i];
        if(!next || next<addr) {
            if (next && !dyn->peeking_flags) {
                kh_nextset_t* next_set = dyn->workspace->nextset;
                khint_t k = kh_get(nextset, next_set, next);
                if(k != kh_end(next_set))
                    kh_del(nextset, next_set, k);
            }
            dyn->next[i] = dyn->next[--dyn->next_sz];
            continue;
        }
        if((next<best) || !best)
            best = next;
        ++i;
    }
    return best;
}
void add_jump(dynarec_native_t *dyn, int ninst) {
    // add slots
    if(dyn->jmp_sz == dyn->jmp_cap) {
        printf_log(LOG_NONE, "Warning, overallocating jmps\n");
    }
    dyn->jmps[dyn->jmp_sz++] = ninst;
    if (dyn->insts[ninst].x64.jmp && !dyn->peeking_flags) {
        kh_jumpaddr_t* jump_map = dyn->workspace->jumpaddr;
        int ret;
        khint_t k = kh_put(jumpaddr, jump_map, dyn->insts[ninst].x64.jmp, &ret);
        if(ret > 0)
            kh_value(jump_map, k) = ninst;
    }
}
int get_first_jump(dynarec_native_t *dyn, int next) {
    if(next<0 || next>dyn->size)
        return -2;
    return get_first_jump_addr(dyn, dyn->insts[next].x64.addr);
}
int get_first_jump_addr(dynarec_native_t *dyn, uintptr_t next) {
    if (!dyn->peeking_flags) {
        kh_jumpaddr_t* jump_map = dyn->workspace->jumpaddr;
        khint_t k = kh_get(jumpaddr, jump_map, next);
        if(k != kh_end(jump_map)) {
            int ninst = kh_value(jump_map, k);
            if(ninst >= 0 && ninst < dyn->size && dyn->insts[ninst].x64.jmp == next)
                return ninst;
        }
    }
    for(int i=0; i<dyn->jmp_sz; ++i)
        if(dyn->insts[dyn->jmps[i]].x64.jmp == next)
            return dyn->jmps[i];
    return -2;
}

#define PK(A) (*((uint8_t*)(addr+(A))))
int is_nops(dynarec_native_t *dyn, uintptr_t addr, int n)
{
    if(!n)
        return 1;
    if(PK(0)==0x90)
        return is_nops(dyn, addr+1, n-1);
    if(n>1 && PK(0)==0x66)  // if opcode start with 0x66, and there is more after, than is *can* be a NOP
        return is_nops(dyn, addr+1, n-1);
    if(n>1 && PK(0)==0xF3 && PK(1)==0x90)
        return is_nops(dyn, addr+2, n-2);
    if(n>2 && PK(0)==0x0f && PK(1)==0x1f && PK(2)==0x00)
        return is_nops(dyn, addr+3, n-3);
    if(n>2 && PK(0)==0x8d && PK(1)==0x76 && PK(2)==0x00)    // lea esi, [esi]
        return is_nops(dyn, addr+3, n-3);
    if(n>3 && PK(0)==0x0f && PK(1)==0x1f && PK(2)==0x40 && PK(3)==0x00)
        return is_nops(dyn, addr+4, n-4);
    if(n>3 && PK(0)==0x8d && PK(1)==0x74 && PK(2)==0x26 && PK(3)==0x00)
        return is_nops(dyn, addr+4, n-4);
    if(n>4 && PK(0)==0x0f && PK(1)==0x1f && PK(2)==0x44 && PK(3)==0x00 && PK(4)==0x00)
        return is_nops(dyn, addr+5, n-5);
    if(n>5 && PK(0)==0x8d && PK(1)==0xb6 && PK(2)==0x00 && PK(3)==0x00 && PK(4)==0x00 && PK(5)==0x00)
        return is_nops(dyn, addr+6, n-6);
    if(n>6 && PK(0)==0x0f && PK(1)==0x1f && PK(2)==0x80 && PK(3)==0x00 && PK(4)==0x00 && PK(5)==0x00 && PK(6)==0x00)
        return is_nops(dyn, addr+7, n-7);
    if(n>6 && PK(0)==0x8d && PK(1)==0xb4 && PK(2)==0x26 && PK(3)==0x00 && PK(4)==0x00 && PK(5)==0x00 && PK(6)==0x00) // lea esi, [esi+0]
        return is_nops(dyn, addr+7, n-7);
    if(n>7 && PK(0)==0x0f && PK(1)==0x1f && PK(2)==0x84 && PK(3)==0x00 && PK(4)==0x00 && PK(5)==0x00 && PK(6)==0x00 && PK(7)==0x00)
        return is_nops(dyn, addr+8, n-8);
    return 0;
}
#undef PK

void addInst(instsize_t* insts, size_t* size, int x64_size, int native_size)
{
    // x64 instruction is <16 bytes
    int toadd;
    if(x64_size>native_size)
        toadd = 1 + x64_size/15;
    else
        toadd = 1 + native_size/15;
    while(toadd) {
        if(x64_size>15)
            insts[*size].x64 = 15;
        else
            insts[*size].x64 = x64_size;
        x64_size -= insts[*size].x64;
        if(native_size>15)
            insts[*size].nat = 15;
        else
            insts[*size].nat = native_size;
        native_size -= insts[*size].nat;
        ++(*size);
        --toadd;
    }
}

static kh_table64_t* khtable64 = NULL;

int isTable64(dynarec_native_t *dyn, uint64_t val)
{
    if(!khtable64)
        return 0;
    if(kh_get(table64, khtable64, val)==kh_end(khtable64))
        return 0;
    return 1;
}
// add a value to table64 (if needed) and gives back the imm19 to use in LDR_literal
int Table64(dynarec_native_t *dyn, uint64_t val, int pass)
{
    if(!khtable64)
        khtable64 = kh_init(table64);
    // find the value if already present
    khint_t k = kh_get(table64, khtable64, val);
    uint32_t idx = 0;
    if(k!=kh_end(khtable64)) {
        idx = kh_value(khtable64, k);
    } else {
        idx = dyn->table64size++;
        if(pass==3) {
            if(idx < dyn->table64cap)
                dyn->table64[idx] = val;
            else
                printf_log(LOG_NONE, "Warning, table64 bigger than expected %d vs %d\n", idx, dyn->table64cap);
        }
        int ret;
        k = kh_put(table64, khtable64, val, &ret);
        kh_value(khtable64, k) = idx;
    }
    // calculate offset
    int delta = dyn->tablestart + idx*sizeof(uint64_t) - (uintptr_t)dyn->block;
    return delta;
}

void ResetTable64(dynarec_native_t* dyn)
{
    dyn->table64size = 0;
    if(khtable64) {
        kh_clear(table64, khtable64);
    }
}

static void recurse_mark_alive(dynarec_native_t* dyn, int i)
{
    if(dyn->insts[i].x64.alive)
        return;
    dyn->insts[i].x64.alive = 1;
    if(dyn->insts[i].x64.jmp && dyn->insts[i].x64.jmp_insts!=-1)
        recurse_mark_alive(dyn, dyn->insts[i].x64.jmp_insts);
    if(i<dyn->size-1 && dyn->insts[i].x64.has_next)
        recurse_mark_alive(dyn, i+1);
}

static void sizePredecessors(dynarec_native_t* dyn)
{
    // compute total size of predecessor to allocate the array
    // mark alive...
    recurse_mark_alive(dyn, 0);
    // first compute the jumps
    int jmpto;
    for(int i=0; i<dyn->size; ++i) {
        if(dyn->insts[i].x64.alive && dyn->insts[i].x64.jmp && ((jmpto=dyn->insts[i].x64.jmp_insts)!=-1)) {
            dyn->insts[jmpto].pred_sz++;
        }
    }
    // remove "has_next" from orphan branch
    for(int i=0; i<dyn->size-1; ++i) {
        if(dyn->insts[i].x64.has_next && !dyn->insts[i+1].x64.alive)
            dyn->insts[i].x64.has_next = 0;
    }
    // second the "has_next"
    for(int i=0; i<dyn->size-1; ++i) {
        if(dyn->insts[i].x64.has_next) {
            dyn->insts[i+1].pred_sz++;
        }
    }
}
static void fillPredecessors(dynarec_native_t* dyn)
{
    // fill pred pointer
    int* p = dyn->predecessor;
    for(int i=0; i<dyn->size; ++i) {
        dyn->insts[i].pred = p;
        p += dyn->insts[i].pred_sz;
        dyn->insts[i].pred_sz=0;  // reset size, it's reused to actually fill pred[]
    }
    // fill pred
    for(int i=0; i<dyn->size; ++i) if(dyn->insts[i].x64.alive) {
        if((i!=dyn->size-1) && dyn->insts[i].x64.has_next)
            dyn->insts[i+1].pred[dyn->insts[i+1].pred_sz++] = i;
        if(dyn->insts[i].x64.jmp && (dyn->insts[i].x64.jmp_insts!=-1)) {
            int j = dyn->insts[i].x64.jmp_insts;
            dyn->insts[j].pred[dyn->insts[j].pred_sz++] = i;
        }
    }
}

// updateNeed for the current block. recursive function that goes backward
static int updateNeed(dynarec_native_t* dyn, int ninst, uint8_t need) {
    while (ninst>=0) {
        // need pending but instruction is only a subset: remove pend and use an X_ALL instead
        need |= dyn->insts[ninst].x64.need_after;
        if((need&X_PEND) && ((dyn->insts[ninst].x64.state_flags==SF_SUBSET) || (dyn->insts[ninst].x64.state_flags==SF_SET) || (dyn->insts[ninst].x64.state_flags==SF_SET_NODF))) {
            need &=~X_PEND;
            need |= X_ALL;
            STOP_NATIVE_FLAGS(dyn, ninst);
        }
        if((need&X_PEND) && dyn->insts[ninst].x64.state_flags==SF_SUBSET_PENDING) {
            need |= X_ALL&~(dyn->insts[ninst].x64.set_flags);
        }
        dyn->insts[ninst].x64.gen_flags = need&dyn->insts[ninst].x64.set_flags;
        if((need&X_PEND) && (dyn->insts[ninst].x64.state_flags&SF_PENDING))
            dyn->insts[ninst].x64.gen_flags |= X_PEND;
        dyn->insts[ninst].x64.need_after = need;
        need = dyn->insts[ninst].x64.need_after&~dyn->insts[ninst].x64.gen_flags;

        if(dyn->insts[ninst].x64.may_set)
            need |= dyn->insts[ninst].x64.gen_flags;    // forward the flags
        else if((need&X_PEND) && (dyn->insts[ninst].x64.set_flags&SF_PENDING))
            need &=~X_PEND;         // Consume X_PEND if relevant
        need |= dyn->insts[ninst].x64.use_flags;
        if(dyn->insts[ninst].x64.need_before == need)
            return ninst - 1;
        dyn->insts[ninst].x64.need_before = need;
        if(dyn->insts[ninst].x64.barrier&BARRIER_FLAGS) {
            need = need?X_PEND:0;
        }
        int ok = 0;
        for(int i=0; i<dyn->insts[ninst].pred_sz; ++i) {
            if(dyn->insts[ninst].pred[i] == ninst-1)
                ok = 1;
            else
                updateNeed(dyn, dyn->insts[ninst].pred[i], need);
        }
        --ninst;
        if(!ok)
            return ninst;
    }
    return ninst;
}

void* current_helper = NULL;
void* redundant_helper = NULL;
// TODO: ninst could be a uint16_t instead of an int, that could same some temp. memory

void ClearCache(void* start, size_t len)
{
#ifdef WOA
    NtFlushInstructionCache((HANDLE)(intptr_t)-1, start, len);
#elif defined(ARM64)
    // manually clear cache, I have issue with regular function on Ampere with kernel 6.12.4
    uintptr_t xstart = (uintptr_t)start;
    uintptr_t xend = (uintptr_t)start + len + 1;
    // Cache Type Info. Only grab the info once
    static uint64_t ctr_el0 = 0;
    if (ctr_el0 == 0)
        __asm __volatile("mrs %0, ctr_el0" : "=r"(ctr_el0));
    const int ctr_el0_idc = (ctr_el0>>28)&1;    // 0: datacache needs to be cleaned too, 1: no need
    const int ctr_el0_dic = (ctr_el0>>29)&1;    // 0: instruction cache needs to be cleaned, 1: no need
    const uintptr_t dcache_line_size = 4 << ((ctr_el0 >> 16) & 15);
    const uintptr_t icache_line_size = 4 << ((ctr_el0 >> 0) & 15);
    if (!ctr_el0_idc) {
        //purge each dcache line if no icache is defined...
        for (uint64_t addr=xstart&~(dcache_line_size-1); addr<xend; addr+=dcache_line_size)
            __asm __volatile("dc cvau, %0" ::"r"(addr));
    }
    __asm __volatile("dsb ish");
    if (!ctr_el0_dic) {
        // purge each icache line
        for (uint64_t addr=xstart&~(icache_line_size-1); addr<xend; addr+=icache_line_size)
            __asm __volatile("ic ivau, %0" ::"r"(addr));
        __asm __volatile("dsb ish");
    }
    __asm __volatile("isb sy");
#else
    __builtin___clear_cache(start, start+len+1);
#endif
}

NEW_JUMPBUFF(dynarec_jmpbuf);
int fillblock_active = 0;

void cancelFillBlock()
{
    LongJmp(GET_JUMPBUFF(dynarec_jmpbuf), 1);
}

void CancelBlock64(int need_lock)
{
    if(need_lock)
        mutex_lock(&my_context->mutex_dyndump);
    dynarec_native_t* helper = (dynarec_native_t*)current_helper;
    if(helper) {
        #ifdef GDBJIT
        if(helper->gdbjit_block) {
            GdbJITBlockFree((gdbjit_block_t*)helper->gdbjit_block);
            helper->gdbjit_block = NULL;
            if(helper->dynablock)
                helper->dynablock->gdbjit_block = NULL;
        }
        #endif
        if(helper->dynablock && helper->dynablock->actual_block) {
            FreeDynarecMap((uintptr_t)helper->dynablock->actual_block);
            helper->dynablock->actual_block = NULL;
        }
    }
    fillblock_active = 0;
    current_helper = NULL;
    redundant_helper = NULL;
    if(need_lock)
        mutex_unlock(&my_context->mutex_dyndump);
}

uintptr_t native_pass0(dynarec_native_t* dyn, uintptr_t addr, int alternate, int is32bits, int inst_max);
uintptr_t native_pass1(dynarec_native_t* dyn, uintptr_t addr, int alternate, int is32bits, int inst_max);
uintptr_t native_pass2(dynarec_native_t* dyn, uintptr_t addr, int alternate, int is32bits, int inst_max);
uintptr_t native_pass3(dynarec_native_t* dyn, uintptr_t addr, int alternate, int is32bits, int inst_max);

static int peek_flags_readable(uintptr_t addr)
{
    const uintptr_t size = PEEK_FLAGS_INSTS * 16;
    uintptr_t end = addr + size - 1;
    if (end < addr)
        return 0;
    for (uintptr_t page = ALIGN_DOWN(addr); page <= end; page += box64_pagesize) {
        uint32_t prot = getProtection(page);
        if (!(prot & PROT_READ) || !(prot & PROT_EXEC) || (prot & (PROT_WRITE | PROT_DYNAREC | PROT_NOPROT | PROT_NEVERCLEAN | PROT_NEVERCLEAN_MIXED)))
            return 0;
    }
    return 1;
}

int interblock_flags_needed(dynarec_native_t* dyn, uintptr_t addr, int is32bits)
{
    if (!BOX64ENV(dynarec_df) || !addr || dyn->peeking_flags)
        return 1;
    if (BOX64ENV(dynarec_test) || BOX64ENV(dynarec_trace))
        return 1;

    if (nodynarec_tree && rb_get(nodynarec_tree, addr))
        return 1;
    if (checkInHotPage(addr) && !BOX64ENV(dynarec_dirty))
        return 1;
    #ifdef HAVE_ALTJUMP
    if (getAlternateJump((void*)addr, is32bits))
        return 1;
    #endif
    const uint32_t req_prot = (box64_pagesize == 4096) ? (PROT_EXEC | PROT_READ) : PROT_READ;
    uint32_t prot = getProtection_fast(addr);
    if ((prot & req_prot) != req_prot || (prot & (PROT_WRITE | PROT_DYNAREC | PROT_NOPROT | PROT_NEVERCLEAN | PROT_NEVERCLEAN_MIXED)))
        return 1;

    if (!peek_flags_readable(addr))
        return 1;

    if (dyn->start == addr)
        return 1;

    peek_flags_state_t* peek = &dyn->workspace->peek_flags;
    memset(peek, 0, sizeof(*peek));
    dynarec_native_t* peek_dyn = &peek->dyn;

    peek_dyn->workspace = dyn->workspace;
    peek_dyn->start = addr;
    peek_dyn->end = addr + SizeFileMapped(addr);
    if (peek_dyn->end == peek_dyn->start)
        peek_dyn->end = (uintptr_t)~0ULL;
    peek_dyn->cap = PEEK_FLAGS_INSTS + 2;
    peek_dyn->insts = peek->insts;
    peek_dyn->jmp_cap = PEEK_FLAGS_INSTS + 2;
    peek_dyn->jmps = peek->jmps;
    peek_dyn->next_cap = PEEK_FLAGS_INSTS + 2;
    peek_dyn->next = peek->next;
    peek_dyn->env = GetCurEnvByAddr(addr);
    if (peek_dyn->env && (peek_dyn->env->dynarec_test || peek_dyn->env->dynarec_trace))
        return 1;
    peek_dyn->is_file_mapped = IsAddrElfOrFileMapped(addr);

    peek_dyn->peeking_flags = 1;
    native_pass0(peek_dyn, addr, 0, is32bits, PEEK_FLAGS_INSTS);

    if (peek_dyn->size <= 0 || peek_dyn->size > PEEK_FLAGS_INSTS)
        return 1;

    for (int i = 0; i < peek_dyn->size; ++i) {
        instruction_x64_t* inst = &peek_dyn->insts[i].x64;
        if (inst->use_flags || inst->jmp || inst->has_callret || !inst->has_next)
            return 1;
        if (inst->set_flags == X_ALL && (inst->state_flags == SF_SET || inst->state_flags == SF_SET_NODF))
            return 0;
    }
    return 1;
}

dynablock_t* CreateEmptyBlock(uintptr_t addr, int is32bits, int is_new) {
    size_t sz = JMPNEXT_SIZE + sizeof(dynablock_t);
    void* actual_p = (void*)AllocDynarecMap(addr, sz, is_new);
    void* p = actual_p + sizeof(void*);
    if(actual_p==NULL) {
        dynarec_log(LOG_INFO, "AllocDynarecMap(%p, %zu) failed, canceling block\n", (void*)addr, sz);
        CancelBlock64(0);
        return NULL;
    }
    dynablock_t* block = (dynablock_t*)(actual_p+JMPNEXT_SIZE);
    memset(block, 0, sizeof(dynablock_t));
    // fill the block
    block->x64_addr = (void*)addr;
    block->x64_readaddr = addr;
    block->isize = 0;
    block->done = 0;
    block->size = sz;
    block->actual_block = actual_p;
    block->block = p;
    block->jmpnext = p;
    block->is32bits = is32bits;
    *(dynablock_t**)actual_p = block;
    *(void**)(p+JMPNEXT_SIZE-2*sizeof(void*)) = native_epilog;
    CreateJmpNext(block->jmpnext, p+JMPNEXT_SIZE-2*sizeof(void*));
    // all done...
    ClearCache(actual_p+sizeof(void*), JMPNEXT_SIZE-sizeof(void*));   // need to clear the cache before execution...
    return block;
}

/*
 * A dynablock uses one allocation. Offsets are relative to its start.
 *
 * 0 - Pointer to the dynablock_t
 * sizeof(void*) - Native instructions, padded to 8 bytes
 * layout.table64 - 64-bit literals
 * layout.jmpnext - Fallback entry for block validation. Its JMPNEXT_SIZE bytes contain a second dynablock_t pointer, the native jump stub, and the target pointer.
 * layout.instsize - Compressed guest and native instruction lengths
 * layout.arch - Optional architecture-specific recovery metadata
 * layout.callrets - CALLRET patch sites
 * layout.dynablock - The dynablock_t, aligned to 8 bytes
 * layout.relocs - Optional relocation records
 *
 * An empty block holds only the fallback entry and the dynablock_t.
 * Its stub targets native_epilog instead of native_next.
 */
typedef struct block_layout_s {
    size_t native_size;
    size_t table64;
    size_t jmpnext;
    size_t instsize;
    size_t arch;
    size_t callrets;
    size_t dynablock;
    size_t relocs;
    size_t total;
} block_layout_t;

static block_layout_t get_dynablock_layout(dynarec_native_t* dyn, size_t native_size)
{
    block_layout_t layout;
    layout.native_size = native_size;
    layout.table64 = sizeof(void*) + layout.native_size;
    layout.jmpnext = layout.table64 + dyn->table64size * sizeof(uint64_t);
    layout.instsize = layout.jmpnext + JMPNEXT_SIZE;
    size_t instsize_bytes = (dyn->insts_size + 2) * sizeof(instsize_t);
    layout.arch = layout.instsize + ((instsize_bytes + 7) & ~(size_t)7);
    layout.callrets = layout.arch + ARCH_SIZE(dyn);
    size_t callrets_end = layout.callrets + dyn->callret_size * sizeof(callret_t);
    layout.dynablock = (callrets_end + 7) & ~(size_t)7;
    layout.relocs = layout.dynablock + sizeof(dynablock_t);
    layout.total = layout.relocs + dyn->reloc_size * sizeof(uint32_t);
    return layout;
}

static dynablock_t* alloc_block(dynarec_native_t* dyn, const block_layout_t* layout, uintptr_t entry, int is_new)
{
    uint8_t* buffer = (uint8_t*)AllocDynarecMap(entry, layout->total, is_new);
    if(!buffer) {
        dynarec_log(LOG_INFO, "AllocDynarecMap(%p, %zu) failed, canceling block\n", (void*)dyn->start, layout->total);
        return NULL;
    }

    dynablock_t* block = (dynablock_t*)(buffer + layout->dynablock);
    memset(block, 0, sizeof(*block));
    block->x64_addr = (void*)dyn->start;
    block->x64_readaddr = dyn->start;
    block->actual_block = buffer;
    block->prefixsize = dyn->prefixsize;
    block->table64 = buffer + layout->table64;
    block->table64size = dyn->table64size;
    block->relocs = dyn->need_reloc ? buffer + layout->relocs : NULL;
    *(dynablock_t**)buffer = block;
    return block;
}

static void* emit_block(dynarec_native_t* dyn, const block_layout_t* layout, uint8_t* buffer,
                        int alternate, int is32bits, int inst_max)
{
    dyn->block = buffer + sizeof(void*);
    dyn->native_start = (uintptr_t)dyn->block;
    dyn->table64 = (uint64_t*)(buffer + layout->table64);
    dyn->tablestart = (uintptr_t)dyn->table64;
    dyn->jmp_next = (uintptr_t)(buffer + layout->jmpnext + sizeof(void*));
    dyn->instsize = (instsize_t*)(buffer + layout->instsize);
    dyn->relocs = dyn->need_reloc ? (uint32_t*)(buffer + layout->relocs) : NULL;
    dyn->callrets = (callret_t*)(buffer + layout->callrets);
    if(dyn->callret_size)
        memcpy(dyn->callrets, dyn->workspace->callrets, dyn->callret_size * sizeof(callret_t));
    dyn->callret_size = 0;
    dyn->table64cap = dyn->table64size;
    dyn->native_size = 0;
    ResetTable64(dyn);
    dyn->insts_size = 0;
    dyn->reloc_size = 0;
    native_pass3(dyn, dyn->start, alternate, is32bits, inst_max);
    if(dyn->abort)
        return NULL;

    dyn->jmp_sz = dyn->jmp_cap = 0;
    dyn->jmps = NULL;
    dyn->table64 = NULL;
    dyn->instsize = NULL;
    dyn->predecessor = NULL;
    size_t arch_size = layout->callrets - layout->arch;
    return arch_size ? ARCH_FILL(dyn, buffer + layout->arch, arch_size) : NULL;
}

static void fill_block_metadata(dynarec_native_t* dyn, dynablock_t* block, const block_layout_t* layout,
                                void* arch, uintptr_t end, int is32bits)
{
    uint8_t* buffer = block->actual_block;
    uint8_t* next = buffer + layout->jmpnext;
    block->instsize = (instsize_t*)(buffer + layout->instsize);
    block->size = layout->total;
    block->isize = dyn->size;
    block->block = buffer + sizeof(void*);
    block->jmpnext = next + sizeof(void*);
#ifdef ARCH_CRC_INLINE
    block->always_test = 0;
    block->autocrc = dyn->always_test ? 1 : 0;
#else
    block->always_test = dyn->always_test;
    block->autocrc = 0;
#endif
    block->dirty = block->always_test;
    block->is32bits = is32bits;
    block->relocsize = dyn->reloc_size * sizeof(uint32_t);
    block->arch = arch;
    block->arch_size = arch ? layout->callrets - layout->arch : 0;
    block->callret_size = dyn->callret_size;
    block->callrets = dyn->callrets;
    block->native_size = layout->native_size;
    *(dynablock_t**)next = block;
    void** next_target = (void**)(next + JMPNEXT_SIZE - sizeof(void*));
    *next_target = native_next;
    CreateJmpNext(block->jmpnext, next_target);
    ClearCache(block->jmpnext, JMPNEXT_SIZE - sizeof(void*));
    block->x64_size = end - dyn->start;
#ifdef GDBJIT
    if(dyn->gdbjit_block) {
        GdbJITBlockCleanup(dyn->gdbjit_block);
        if(BOX64ENV(dynarec_gdbjit) != 3)
            GdbJITBlockReady(dyn->gdbjit_block);
        block->gdbjit_block = dyn->gdbjit_block;
    }
#endif
    ClearCache(block->block, layout->native_size);
}

static dynablock_t* fill_block64(dynarec_workspace_t* workspace, uintptr_t addr, int is32bits, int inst_max, int is_new, int noalt)
{
    const uint32_t req_prot = (box64_pagesize==4096)?(PROT_EXEC|PROT_READ):PROT_READ;
    uintptr_t old_addr = addr;
    #ifdef HAVE_ALTJUMP
    uintptr_t altjump = noalt?0:getAlternateJump((void*)addr, is32bits);
    if(altjump) {
        dynarec_log(LOG_INFO, "Building a Dynablock for %p with an alternate content at %p\n", (void*)addr, (void*)altjump);
        addr = altjump;
    }
    #else
    uintptr_t altjump = 0;
    #endif
    if(nodynarec_tree && rb_get(nodynarec_tree, addr)) {
        dynarec_log(LOG_INFO, "Create empty block in no-dynarec zone\n");
        return BOX64ENV(nodynarec_delay)?NULL:CreateEmptyBlock(old_addr, is32bits, is_new);
    }
    int is_inhotpage = checkInHotPage(addr);
    if(is_inhotpage && !BOX64ENV(dynarec_dirty)) {
        dynarec_log(LOG_DEBUG, "Not creating dynablock at %p as in a HotPage\n", (void*)addr);
        return NULL;
    }
    uint32_t prot = getProtection_fast(addr);
#ifndef _WIN32
    if((prot&req_prot)!=req_prot) {// cannot be run, get out of the Dynarec
        dynarec_log(LOG_DEBUG, "Not creating dynablock at %p because EXEC protection is missing\n", (void*)addr);
        return NULL;
    }
#endif
    if(current_helper) {
        if(current_helper==redundant_helper) {
            dynarec_log(LOG_INFO, "%04d|Warning: previous FillBlock did not cleaned up correctly (helper=%p, x64addr=%p, db=%p)\n", GetTID(), current_helper, (void*)((dynarec_native_t*)current_helper)->start, ((dynarec_native_t*)current_helper)->dynablock);
            return NULL;
        }
        dynarec_log(LOG_INFO, "Warning: some static area curruption appeared (current=%p, redundant=%p)\n", current_helper, redundant_helper);
    }
    // protect the 1st page
    #ifdef BOX64EC
    uint32_t unprotect_gen = getUnprotectGeneration();
    #endif
    protectDB(addr, 1);
    if(box64_pagesize>4096)
        prot = getProtection_fast(addr);    // update protection as it might got a NEVERCLEAN tag because of the protectDB for large pagesize
    // init the helper
    dynarec_native_t helper = {0};
    dynarec_native_t* dyn = &helper;
    if(!workspace->nextset)
        workspace->nextset = kh_init(nextset);
    if(!workspace->jumpaddr)
        workspace->jumpaddr = kh_init(jumpaddr);
    if(!workspace->nextset || !workspace->jumpaddr)
        return NULL;
    kh_clear(nextset, workspace->nextset);
    kh_clear(jumpaddr, workspace->jumpaddr);
    redundant_helper = current_helper = &helper;
    helper.workspace = workspace;
    helper.dynablock = NULL;
    helper.start = addr;
    helper.cap = MAX_INSTS;
    helper.insts = workspace->insts;
    helper.jmps = workspace->jmps;
    helper.jmp_cap = MAX_INSTS;
    helper.next = workspace->next;
    helper.next_cap = MAX_INSTS;
    helper.table64 = NULL;
    helper.env = GetCurEnvByAddr(addr);
    if(prot&PROT_NEVERCLEAN) {
        helper.always_test = 1;
    }
    ResetTable64(&helper);
    helper.table64cap = 0;
    helper.end = addr + SizeFileMapped(addr);
    if(helper.end == helper.start)  // that means there is no mmap with a file associated to the memory
        helper.end = (uintptr_t)~0LL;
    helper.need_reloc = IsAddrNeedReloc(addr);
    size_t insts_rsize = 0;
    size_t oldinstsize = 0;
    uintptr_t end = 0;
    dynablock_t* block = NULL;
    #define BUILD_INIT 0
    #define BUILD_PASS0 1
    #define BUILD_PASS1 2
    #define BUILD_PASS2 3
    #define BUILD_PASS3 4
    #define BUILD_DONE 100
    #define BUILD_ABORT_NULL    200
    #define BUILD_ABORT_EMPTY   201
    int state = BUILD_INIT;
    while(state!=BUILD_DONE) switch(state) {
        case BUILD_INIT:
            state = BUILD_PASS0;
            if (SigSetJmp(GET_JUMPBUFF(dynarec_jmpbuf), 1)) {
                if(state==BUILD_PASS0 && helper.size>1) {
                    --helper.size;
                    end = helper.insts[helper.size].x64.addr;
                    if(interblock_flags_needed(&helper, end, is32bits))
                        helper.insts[helper.size - 1].x64.need_after |= X_PEND;
                    printf_log(LOG_INFO, "FillBlock at %p triggered a segfault, truncating at %d(%p)\n", (void*)addr, helper.size, (void*)end);
                    state = BUILD_PASS1;
                } else {
                    printf_log(LOG_INFO, "FillBlock at %p triggered a segfault (state=%d, size=%d), canceling\n", (void*)addr, state, helper.size);
                    state = BUILD_ABORT_EMPTY;
                }
            } else
                fillblock_active = 1;
            break;
        case BUILD_ABORT_NULL:
            CancelBlock64(0);
            return NULL;
        case BUILD_ABORT_EMPTY:
            CancelBlock64(0);
            return CreateEmptyBlock(old_addr, is32bits, is_new);
        case BUILD_PASS0:
            // pass 0, addresses, x64 jump addresses, overall size of the block
            end = native_pass0(&helper, addr, altjump?1:0, is32bits, inst_max);
            if(helper.abort) {
                if(helper.size<2) {
                    if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Abort dynablock on pass0\n");
                    state = BUILD_ABORT_EMPTY;
                    continue;
                }
                if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Dynablock shorten on pass0 at ninst=%d\n", helper.size);
                --helper.size;
                // preserve flags at the new block exit
                helper.insts[helper.size - 1].x64.need_after |= X_PEND;
                helper.abort = 0;
            }
            // basic checks
            if(!helper.size) {
                dynarec_log(LOG_INFO, "Warning, null-sized dynarec block (%p)\n", (void*)addr);
                state = BUILD_ABORT_EMPTY;
                continue;
            }
            if(!is_inhotpage && !isprotectedDB(addr, 1)) {
                dynarec_log(LOG_INFO, "Warning, write on current page on pass0, aborting dynablock creation (%p)\n", (void*)addr);
                state = BUILD_ABORT_NULL;
                continue;
            }
            // If an execution hardware breakpoint falls inside the block being built, cut the
            // block just before it instead of cancelling the whole block.
            uintptr_t hb = isRangeHB_EXE(addr, end);
            if(hb) {
                size_t k = 0;
                while(k < helper.size && helper.insts[k].x64.addr < hb)
                    ++k;
                if(!k) {
                    // the breakpoint sits on the very first instruction: nothing can be translated
                    if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Dynablock at %p starts on a hardware breakpoint %p, cancelling\n", (void*)addr, (void*)hb);
                    state = BUILD_ABORT_NULL;
                    continue;
                }
                if(k < helper.size) {
                    if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Dynablock at %p cut before hardware breakpoint %p (%d to %d insts)\n", (void*)addr, (void*)hb, (int)helper.size, (int)k);
                    for(size_t i=k; i<helper.size; ++i)
                        helper.isize -= helper.insts[i].x64.size;
                    helper.size = k;
                    // drop recorded jumps that pointed at the removed instructions
                    {
                        int w = 0;
                        for(int ii=0; ii<helper.jmp_sz; ++ii)
                            if(helper.jmps[ii] < (int)k)
                                helper.jmps[w++] = helper.jmps[ii];
                        helper.jmp_sz = w;
                    }
                    // preserve flags at the new block exit
                    helper.insts[helper.size-1].x64.need_after |= X_PEND;
                    // the block now ends right before the breakpoint
                    end = helper.insts[helper.size-1].x64.addr + helper.insts[helper.size-1].x64.size;
                }
                // k==helper.size: the breakpoint is past the last translated instruction, nothing to cut
            }
            state = BUILD_PASS1;
            //fallthru
        case BUILD_PASS1:
            if(BOX64ENV(dynarec_x87double)==2) {
                helper.need_x87check = 1;
            }
            // protect the block of it goes over the 1st page
            if(!is_inhotpage)
                if(ALIGN_DOWN(addr) != ALIGN_DOWN(end)) // need to protect some other pages too
                    protectDB(addr, end-addr);  //end is 1byte after actual end
            // compute hash signature
            uint32_t hash = X31_hash_code((void*)addr, end-addr);
            // calculate barriers
            for(int ii=0; ii<helper.jmp_sz; ++ii) {
                int i = helper.jmps[ii];
                uintptr_t j = helper.insts[i].x64.jmp;
                helper.insts[i].x64.jmp_insts = -1;
                #ifndef ARCH_NOP
                if(j<addr || j>=end || j==helper.insts[i].x64.addr)
                #else
                if(j<addr || j>=end)
                #endif
                {
                    int need_df = helper.insts[i].x64.has_callret || !j || j == helper.insts[i].x64.addr || interblock_flags_needed(dyn, j, is32bits);
                    if (need_df)
                        helper.insts[i].x64.need_after |= X_PEND;
                    if(helper.insts[i].barrier_maybe) {
                        helper.insts[i].x64.barrier|=BARRIER_FLOAT;
                        helper.insts[i].barrier_maybe = 0;
                    }
                } else {
                    // find jump address instruction
                    int k=-1;
                    int search = ((j>=helper.insts[0].x64.addr) && j<helper.insts[0].x64.addr+helper.isize)?1:0;
                    int imin = 0;
                    int imax = helper.size-1;
                    int i2 = helper.size/2;
                    // dichotomy search
                    while(search) {
                        if(helper.insts[i2].x64.addr == j) {
                            k = i2;
                            search = 0;
                        } else if(helper.insts[i2].x64.addr>j) {
                            imax = i2;
                            i2 = (imax+imin)/2;
                        } else {
                            imin = i2;
                            i2 = (imax+imin)/2;
                        }
                        if(search && (imax-imin)<2) {
                            search = 0;
                            if(helper.insts[imin].x64.addr==j)
                                k = imin;
                            else if(helper.insts[imax].x64.addr==j)
                                k = imax;
                        }
                    }
                    /*for(int i2=0; i2<helper.size && k==-1; ++i2) {
                        if(helper.insts[i2].x64.addr==j)
                            k=i2;
                    }*/
                    if(k!=-1) {
                        // special case, loop on itself with some nop in between
                        if(k<i && !helper.insts[i].x64.has_next && is_nops(&helper, helper.insts[k].x64.addr, helper.insts[i].x64.addr-helper.insts[k].x64.addr)) {
                            #ifndef ARCH_NOP
                            helper.always_test = 1;
                            k = -1;
                            #else
                            helper.insts[k].x64.self_loop = 1;
                            #endif
                        }
                        helper.insts[i].x64.jmp_insts = k;
                        helper.insts[i].barrier_maybe = 0;
                    } else {
                        helper.insts[i].x64.need_after |= X_PEND;
                        if(helper.insts[i].barrier_maybe) {
                            helper.insts[i].x64.barrier|=BARRIER_FLOAT;
                            helper.insts[i].barrier_maybe = 0;
                        }
                    }
                }
            }
            // fill predecessors with the jump address
            sizePredecessors(&helper);
            helper.predecessor = workspace->preds;
            fillPredecessors(&helper);

            PREUPDATE_SPECIFICS(&helper);

            int pos = helper.size-1;
            while (pos>=0)
                pos = updateNeed(&helper, pos, 0);
            #if defined(LA64) || defined(RV64)
            updateUpperLiveness(&helper);
            updateRspMerge(&helper, is32bits);
            #endif
            #if defined(RV64)
            updateStackStrongmem(&helper, is32bits);
            #endif
            // remove fpu stuff on non-executed code
            for(int i=1; i<helper.size-1; ++i)
                if(!helper.insts[i].pred_sz) {
                    int ii = i;
                    while(ii<helper.size && !helper.insts[ii].pred_sz) {
                        fpu_reset_ninst(&helper, ii);
                        RAZ_SPECIFIC(&helper, ii);
                        // skipped call has no return path that requires a cache reset
                        helper.insts[ii].x64.has_callret = 0;
                        ++ii;
                    }
                    i = ii;
                }
            // remove trailling dead code
            while(helper.size && !helper.insts[helper.size-1].x64.alive) {
                helper.isize-=helper.insts[helper.size-1].x64.size;
                --helper.size;
            }
            if(!helper.size) {
                // NULL block after removing dead code, how is that possible?
                dynarec_log(LOG_INFO, "Warning, null-sized dynarec block after trimming dead code (%p)\n", (void*)addr);
                CancelBlock64(0);
                return CreateEmptyBlock(old_addr, is32bits, is_new);
            }
            UPDATE_SPECIFICS(&helper);
            // check for still valid close loop
            for(int ii=0; ii<helper.jmp_sz && !helper.always_test; ++ii) {
                int i = helper.jmps[ii];
                if(helper.insts[i].x64.alive && (helper.insts[i].x64.jmp==helper.insts[i].x64.addr)) {
                    #ifndef ARCH_NOP
                    helper.always_test = 1;
                    #else
                    helper.insts[i].x64.self_loop = 1;
                    #endif
                }
            }
            // no need for next anymore
            helper.next_sz = helper.next_cap = 0;
            helper.next = NULL;
            ResetTable64(&helper);
            helper.reloc_size = 0;
            // pass 1, float optimizations, first pass for flags
            native_pass1(&helper, addr, altjump?1:0, is32bits, inst_max);
            if(helper.abort) {
                if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Abort dynablock on pass1\n");
                state = BUILD_ABORT_NULL;
                continue;
            }
            state = BUILD_PASS2;
            //fallthrough
        case BUILD_PASS2:
            if(BOX64ENV(dynarec_x87double)==2) {
                if(helper.need_x87check==1)
                    helper.need_x87check = 0;
            }
            POSTUPDATE_SPECIFICS(&helper);
            ResetTable64(&helper);
            helper.reloc_size = 0;
            // pass 2, instruction size
            helper.callrets = workspace->callrets;
            native_pass2(&helper, addr, altjump?1:0, is32bits, inst_max);
            if(helper.abort) {
                if(dyn->need_dump || BOX64ENV(dynarec_log))dynarec_log(LOG_NONE, "Abort dynablock on pass2\n");
                state = BUILD_ABORT_NULL;
                continue;
            }
            state = BUILD_PASS3;
            //fallthrough
        case BUILD_PASS3: {
            size_t native_size = (helper.native_size + 7) & ~(size_t)7;
            // shorten oversized blocks before reserving the output buffer.
            if(inst_max == MAX_INSTS && native_size > MAXBLOCK_SIZE) {
                int imax = 0;
                size_t max_size = 0;
                while((max_size<MAXBLOCK_SIZE) && (imax<helper.size)) {
                    max_size += helper.insts[imax].size;
                    ++imax;
                }
                if(!imax) {
                    state = BUILD_ABORT_NULL;
                    continue;
                }
                --imax;
                if(dyn->need_dump || BOX64ENV(dynarec_log)) dynarec_log(LOG_NONE, "Dynablock oversized, with %zu (max=%zd), recomputing cutting at %d from %d\n", native_size, (size_t)MAXBLOCK_SIZE, imax, helper.size);
                CancelBlock64(0);
                return fill_block64(workspace, old_addr, is32bits, imax, is_new, noalt);
            }

            block_layout_t layout = get_dynablock_layout(&helper, native_size);
            block = alloc_block(&helper, &layout, old_addr, is_new);
            if(!block) {
                state = BUILD_ABORT_NULL;
                continue;
            }
            helper.dynablock = block;
            uint8_t* buffer = block->actual_block;
            void* entry = buffer + sizeof(void*);
            insts_rsize = layout.arch - layout.instsize;
            if(dyn->need_dump && dyn->need_dump != 3) {
                dynarec_log(LOG_NONE, "%s%04d|Emitting %zu bytes for %u %s bytes (native=%zu, table64=%zu, instsize=%zu, arch=%zu, callrets=%zu, entry=%p)", (dyn->need_dump>1)?"\e[01;36m":"", GetTID(), helper.native_size, helper.isize, is32bits?"x86":"x64", layout.native_size, layout.jmpnext-layout.table64, insts_rsize, layout.callrets-layout.arch, helper.callret_size*sizeof(callret_t), entry);
                PrintFunctionAddr(helper.start, " => ");
                dynarec_log_prefix(0, LOG_NONE, "%s\n", (dyn->need_dump>1)?"\e[m":"");
            }
#ifdef GDBJIT
            if (helper.gdbjit_block) {
                GdbJITBlockFree((gdbjit_block_t*)helper.gdbjit_block);
                helper.gdbjit_block = NULL;
            }
            if (BOX64ENV(dynarec_gdbjit) && (!BOX64ENV(dynarec_gdbjit_end) || (addr >= BOX64ENV(dynarec_gdbjit_start) && addr < BOX64ENV(dynarec_gdbjit_end)))) {
                helper.gdbjit_block = GdbJITNewBlock((GDB_CORE_ADDR)entry, (GDB_CORE_ADDR)entry + layout.native_size, helper.start);
            }
#endif
            int oldtable64size = helper.table64size;
            size_t oldnativesize = helper.native_size;
            oldinstsize = helper.insts_size;
            int oldsize = helper.size;
            void* arch = emit_block(&helper, &layout, buffer, altjump?1:0, is32bits, inst_max);
            if(helper.abort) {
                if(dyn->need_dump || BOX64ENV(dynarec_log)) dynarec_log(LOG_NONE, "Abort dynablock on pass3\n");
                state = BUILD_ABORT_NULL;
                continue;
            }
            fill_block_metadata(&helper, block, &layout, arch, end, is32bits);
            block->hash = X31_hash_code((void*)block->x64_readaddr, block->x64_size);
            // Check if something changed, to abort if it is
            if((helper.abort || (block->hash != hash))) {
                dynarec_log(LOG_DEBUG, "Warning, a block changed while being processed hash(%p:%ld)=%x/%x\n", block->x64_readaddr, block->x64_size, block->hash, hash);
                state = BUILD_ABORT_NULL;
                continue;
            }
            if((oldnativesize!=helper.native_size) || (oldtable64size<helper.table64size)) {
                printf_log(LOG_NONE, "Warning, size difference in block between pass2 (%zu, %d) & pass3 (%zu, %d)!\n", oldnativesize+oldtable64size*8, oldsize, helper.native_size+helper.table64size*8, helper.size);
                uint8_t *dump = (uint8_t*)helper.start;
                printf_log(LOG_NONE, "Dump of %d x64 opcodes:\n", helper.size);
                for(int i=0; i<helper.size; ++i) {
                    printf_log(LOG_NONE, "%s%p:", (helper.insts[i].size2!=helper.insts[i].size)?"=====> ":"", dump);
                    for(; dump<(uint8_t*)helper.insts[i+1].x64.addr; ++dump)
                        printf_log_prefix(0, LOG_NONE, " %02X", *dump);
                    printf_log_prefix(0, LOG_NONE, "\t%d -> %d", helper.insts[i].size2, helper.insts[i].size);
                    #if !defined(RV64)
                    if(helper.insts[i].ymm0_pass2 || helper.insts[i].ymm0_pass3)
                        printf_log_prefix(0, LOG_NONE, "\t %04x -> %04x", helper.insts[i].ymm0_pass2, helper.insts[i].ymm0_pass3);
                    #endif
                    printf_log_prefix(0, LOG_NONE, "\n");
                }
                printf_log(LOG_NONE, "Table64 \t%d -> %d\n", oldtable64size*8, helper.table64size*8);
                printf_log(LOG_NONE, " ------------\n");
                state = BUILD_ABORT_NULL;
                continue;
            }
            state = BUILD_DONE;
            break;
        }
    }
    fillblock_active = 0;   // disable the use of the LongJump if Segfault/Sigbus
    // ok, free the helper now
    ResetTable64(&helper);
    //dynaFree(helper.insts);
    helper.insts = NULL;
    if(insts_rsize/sizeof(instsize_t)<helper.insts_size) {
        printf_log(LOG_NONE, "Warning, insts_size difference in block between pass2 (%zu) and pass3 (%zu), allocated: %zu\n", oldinstsize, helper.insts_size, insts_rsize/sizeof(instsize_t));
    }
    #ifdef BOX64EC
    // also when it was unprotected and protected again meanwhile
    if(!is_inhotpage && (!isprotectedDB(addr, end-addr) || unprotect_gen != getUnprotectGeneration())) {
    #else
    if(!is_inhotpage && !isprotectedDB(addr, end-addr)) {
    #endif
        dynarec_log(LOG_INFO, "Warning, block unprotected while being processed %p:%ld, marking as need_test\n", block->x64_addr, block->x64_size);
        block->dirty = 1;
        //protectDB(addr, end-addr);
    }
#ifdef ARCH_CRC_INLINE
    if(is_inhotpage && !block->autocrc)
        block->always_test = 2;
#else
    if(is_inhotpage)
        block->always_test = 2;
#endif
    if(block->always_test) {
        dynarec_log(LOG_INFO, "Note: block marked as always dirty %p:%ld\n", block->x64_addr, block->x64_size);
        #ifdef ARCH_NOP
        // mark callrets to trigger SIGILL to check clean state
        if(block->callret_size) {
            for(int i=0; i<block->callret_size; ++i)
                *(uint32_t*)(block->block+block->callrets[i].offs) = ARCH_UDF;
            ClearCache(block->block, block->size);
        }
        #endif
    }
    if(altjump) block->x64_addr = (void*)old_addr; // set the not-alt addr if a shadow jump was used
    redundant_helper = current_helper = NULL;
    //block->done = 1;
    return block;
}

dynablock_t* FillBlock64(uintptr_t addr, int is32bits, int inst_max, int is_new, int noalt)
{
    return fill_block64(&runtime_workspace, addr, is32bits, inst_max, is_new, noalt);
}
