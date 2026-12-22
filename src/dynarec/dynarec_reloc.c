// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <string.h>

#include "os.h"
#include "alternate.h"
#include "dynarec_private.h"
#include "emu/x64run_private.h"
#include "dynablock_private.h"
#include "dynarec_arch.h"
#include "custommem.h"
#include "debug.h"

#define RELOC_TBL64C        1
#define RELOC_TBL64ADDR     2
#define RELOC_TBL64RETENDBL 3
#define RELOC_CANCELBLOCK   4
#define RELOC_TBL64TBLJMPH  5
#define RELOC_TBL64TBLJMPL  6

typedef union reloc_s {
    uint8_t type;
    struct {
        uint8_t     type;
        uint8_t     C;
        uint16_t    idx;
    } table64c;
    struct {
        uint8_t     type;
        uint8_t     nothing;
        uint16_t    idx;
    } table64addr;
    struct {
        uint8_t     type;
        uint8_t     delta;
        uint16_t    idx;
    } table64retendbl;
    struct {
        uint8_t     type;
        uint8_t     deltah;
        uint16_t    idx;
    } table64jmptblh;
    struct {
        uint32_t    type:8;
        uint32_t    deltal:24;
    } table64jmptbll;
    uint32_t x;
} reloc_t;

#ifdef BOX64_HAVE_SERVER
int DynarecSnapshotRelocsValid(const dynarec_literal_t* literals, size_t count)
{
    if (count > DYNAREC_SNAPSHOT_MAX_LITERALS)
        return 0;
    for (size_t i = 0; i < count; ++i) {
        const dynarec_literal_t* literal = &literals[i];
        if (literal->reserved || literal->kind > DYNAREC_LITERAL_JUMP_TABLE || (literal->kind == DYNAREC_LITERAL_SYMBOL && (literal->value <= const_none || literal->value >= const_last)))
            return 0;
    }
    return 1;
}

int ResolveDynarecSnapshotRelocs(uint64_t* table, const dynarec_literal_t* literals, size_t count, uintptr_t base)
{
    if (!DynarecSnapshotRelocsValid(literals, count))
        return 0;
    for (size_t i = 0; i < count; ++i) {
        const dynarec_literal_t* literal = &literals[i];
        switch (literal->kind) {
            case DYNAREC_LITERAL_SYMBOL:
                table[i] = getConst(literal->value);
                if (!table[i])
                    return 0;
                break;
            case DYNAREC_LITERAL_JUMP_TABLE:
                if (((literal->value + base) >> 48) || hasAlternate((void*)(literal->value + base)))
                    return 0;
                table[i] = getJumpTableAddress64(literal->value + base);
                break;
            case DYNAREC_LITERAL_GUEST_ADDRESS:
                table[i] = literal->value + base;
                break;
            default:
                table[i] = literal->value;
                break;
        }
    }
    return 1;
}
#endif

static void add_table64_const_reloc(dynarec_native_t* dyn, native_consts_t C, uint64_t value, int pass)
{
    if (isTable64(dyn, value))
        return;
    if(pass<3)  {
        dyn->reloc_size++;
        return;
    }
    // generating the reloc
    reloc_t reloc = {0};
    reloc.table64c.type = RELOC_TBL64C;
    reloc.table64c.C = C;
    reloc.table64c.idx = dyn->table64size;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
}

void AddRelocTable64Const(dynarec_native_t* dyn, int ninst, native_consts_t C, int pass)
{
    if (dyn->need_reloc)
        add_table64_const_reloc(dyn, C, getConst(C), pass);
}

#if defined(ARM64) || defined(RV64) || defined(LA64)
int Table64RelocConst(dynarec_native_t* dyn, native_consts_t symbol, int pass)
{
#ifdef BOX64_HAVE_SERVER
    if (dyn->snapshot)
        return Table64SnapshotLiteral(dyn, symbol, DYNAREC_LITERAL_SYMBOL, pass);
#endif
    uint64_t value = getConst(symbol);
    if (dyn->need_reloc)
        add_table64_const_reloc(dyn, symbol, value, pass);
    return Table64(dyn, value, pass);
}

int Table64GuestAddress(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
#ifdef BOX64_HAVE_SERVER
    if (dyn->snapshot)
        return Table64SnapshotLiteral(dyn, addr, DYNAREC_LITERAL_GUEST_ADDRESS, pass);
#endif
    if (dyn->need_reloc)
        AddRelocTable64Addr(dyn, ninst, addr, pass);
    return Table64(dyn, addr, pass);
}

int Table64JumpTarget(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
#ifdef BOX64_HAVE_SERVER
    if (dyn->snapshot)
        return Table64SnapshotLiteral(dyn, addr, DYNAREC_LITERAL_JUMP_TABLE, pass);
#endif
    if (dyn->need_reloc)
        AddRelocTable64JmpTbl(dyn, ninst, addr, pass);
    return Table64(dyn, getJumpTableAddress64(addr), pass);
}

int Table64ReturnTarget(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
#ifdef BOX64_HAVE_SERVER
    if (dyn->snapshot)
        return Table64SnapshotLiteral(dyn, addr, DYNAREC_LITERAL_JUMP_TABLE, pass);
#endif
    if (dyn->need_reloc)
        AddRelocTable64RetEndBlock(dyn, ninst, addr, pass);
    return Table64(dyn, getJumpTableAddress64(addr), pass);
}
#endif

void AddRelocTable64RetEndBlock(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
    if(!dyn->need_reloc)
        return;
    if(isTable64(dyn, getJumpTableAddress64(addr)))
        return; // no need, already handled
    // TODO: check iif addr is in current map
    if(pass<3) {
        dyn->reloc_size++;
        return;
    }
    reloc_t reloc = {0};
    intptr_t delta = addr-(dyn->start + dyn->isize);
    if(delta>255 || delta<0) {
        dynarec_log(LOG_INFO, "Warning Relocation Ret End Block not possible: delta=%lld, aborting block\n", delta);
        dyn->abort = 1;
    }
    reloc.table64retendbl.type = RELOC_TBL64RETENDBL;
    reloc.table64retendbl.delta = delta;
    reloc.table64retendbl.idx = dyn->table64size;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
}

void AddRelocCancelBlock(dynarec_native_t* dyn, int ninst, int pass)
{
    if(!dyn->need_reloc)
        return;
    if(pass<3) {
        dyn->reloc_size++;
        return;
    }
    reloc_t reloc = {0};
    reloc.type = RELOC_CANCELBLOCK;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
}

void AddRelocTable64Addr(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
    if(!dyn->need_reloc)
        return;
    if(isTable64(dyn, addr))
        return; // no need, already handled
    // check if addr is in the same mmap area
    // else, use a cancel block instead
    uintptr_t start;
    int ok = 1;
    if(!IsAddrFileMapped(dyn->start, NULL, &start))
        ok = 0;
    else {
        uintptr_t end = start + SizeFileMapped(dyn->start);
        if(addr<start || addr>=end)
            ok = 0;
        if(ok && ((addr-start)>=0x100000000LL))
            ok = 0;
    }
    if(!ok) return AddRelocCancelBlock(dyn, ninst, pass);
    if(pass<3) {
        dyn->reloc_size++;
        return;
    }
    reloc_t reloc = {0};
    reloc.type = RELOC_TBL64ADDR;
    reloc.table64addr.idx = dyn->table64size;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
}


void AddRelocTable64JmpTbl(dynarec_native_t* dyn, int ninst, uintptr_t addr, int pass)
{
    if(!dyn->need_reloc)
        return;
    if(isTable64(dyn, getJumpTableAddress64(addr)))
        return; // no need, already handled
    // check if addr is in the same mmap area
    // else, use a cancel block instead
    uintptr_t start;
    int ok = 1;
    if(!IsAddrFileMapped(dyn->start, NULL, &start))
        ok = 0;
    else {
        uintptr_t end = start + SizeFileMapped(dyn->start);
        if(addr<start || addr>=end)
            ok = 0;
        if(ok && ((addr-start)>=0x100000000LL))
            ok = 0;
    }
    if(!ok) return AddRelocCancelBlock(dyn, ninst, pass);
    if(pass<3) {
        dyn->reloc_size+=2;
        return;
    }
    uintptr_t delta = addr - start;
    reloc_t reloc = {0};
    reloc.type = RELOC_TBL64TBLJMPH;
    reloc.table64jmptblh.idx = dyn->table64size;
    reloc.table64jmptblh.deltah = delta>>24;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
    reloc.type = RELOC_TBL64TBLJMPL;
    reloc.table64jmptbll.deltal = delta&0xffffff;
    dyn->relocs[dyn->reloc_size++] = reloc.x;
}
