#include <stdint.h>
#include <stdio.h>

#include "debug.h"
#ifdef _WIN32
#include <string.h>
#include "emu/x64emu_private.h"
#ifdef DYNAREC
#include "box64context.h"
#include "custommem.h"
#include "os.h"
#include "rbtree.h"
#endif
#else
#include "emu/x64emu_private.h"
#include "box64context.h"
#endif
#include "hbreak.h"

/*
    DR7 layout (slot i):

bit 2*i        Li  local enable          bit 2*i+1   Gi  global enable
bit 16+4*i     RWi 00=exec 01=data r/w 10=I/O 11=data access
bit 18+4*i     LENi 00=1 01=2 10=4 11=8 bytes (ignored for exec)
bit 8          GE   exact/single-step (obsolete; Linux ignores)
bit 9          SMM  service-level (not usable from user mode)
bit 10         OSWB "once only" activation (not usable from user mode)
*/

static inline int isExecutionBreakpoint(uint64_t dr7, int i)
{
    return (dr7 & (3u << (2 * i))) && !(dr7 & (3u << (16 + 4 * i)));
}

#if defined(_WIN32) && defined(DYNAREC)
// Blocks are shared.
// Count all active execution slots at each address, but leave trap delivery to the executing thread's own debug registers.
static rbtree_t* breakpoints;

static void updateExecutionBreakpoints(const uint64_t* old_dr, const uint64_t* new_dr)
{
    if (!((old_dr[7] | new_dr[7]) & 0xff))
        return;
    mutex_lock(&my_context->mutex_dyndump);
    for (int i = 0; i < 4; ++i) {
        uintptr_t old = isExecutionBreakpoint(old_dr[7], i) ? old_dr[i] : 0;
        uintptr_t addr = isExecutionBreakpoint(new_dr[7], i) ? new_dr[i] : 0;
        if (old == addr)
            continue;
        if (old) {
            uint32_t count = rb_get(breakpoints, old);
            if (count > 1)
                rb_set(breakpoints, old, old + 1, count - 1);
            else
                rb_unset(breakpoints, old, old + 1);
        }
        if (addr) {
            if (!breakpoints)
                breakpoints = rbtree_init("breakpoints");
            uint32_t count = rb_get(breakpoints, addr);
            rb_set(breakpoints, addr, addr + 1, count + 1);
            if (!count)
                cleanDBFromAddressRange(addr, 1, 1);
        }
    }
    mutex_unlock(&my_context->mutex_dyndump);
}

// Called with mutex_dyndump held while building the block.
uintptr_t isRangeHB_EXE(uintptr_t start, uintptr_t end)
{
    if (!breakpoints)
        return 0;
    uint32_t count;
    uintptr_t next;
    if (rb_get_end(breakpoints, start, &count, &next))
        return start;
    return next <= end ? next : 0;
}
#elif !defined(_WIN32)
// Return the lowest Execute hardware breakpoint address in [start, end], or 0 if none.
// Checks only the current thread's debug registers (per-thread breakpoints).
uintptr_t isRangeHB_EXE(uintptr_t start, uintptr_t end)
{
    x64emu_t* emu = thread_get_emu_no_create();
    if(!emu)
        return 0;
    const uint64_t* dr = emu->dr;
    if(!(dr[7]&0b11111111))
        return 0;
    uintptr_t res = 0;
    for(int i=0; i<4; ++i)
        if(isExecutionBreakpoint(dr[7], i)) {
            uintptr_t a = dr[i];
            if((start<=a) && (end>=a) && (!res || a<res))
                res = a;
        }
    return res;
}
#endif

#ifdef _WIN32
void setDebugRegisters(x64emu_t* emu, const uint64_t dr[8])
{
#ifdef DYNAREC
    updateExecutionBreakpoints(emu->dr, dr);
#endif
    memcpy(emu->dr, dr, sizeof(emu->dr));
}
#endif

static inline uint64_t* debug_registers(x64emu_t* emu)
{
    return emu->dr;
}

int isAddressHB_EXE(x64emu_t* emu, uintptr_t addr)
{
    uint64_t* dr = debug_registers(emu);
    if (!(dr[7] & 0xff))
        return 0;
    unsigned hits = 0;
    for (int i = 0; i < 4; ++i)
        if (isExecutionBreakpoint(dr[7], i) && addr == dr[i])
            hits |= 1u << i;
    dr[6] |= hits;
    return hits != 0;
}

void markSingleStep(x64emu_t* emu)
{
    debug_registers(emu)[6] |= 1 << 14;
}
