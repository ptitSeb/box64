#include <stdint.h>
#include <stdio.h>

#include "debug.h"
#include "myalign.h"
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

// Return the lowest Execute hardware breakpoint address in [start, end], or 0 if none.
uintptr_t isRangeHB_EXE(uintptr_t start, uintptr_t end)
{
    if(!(my_private_x64->u_debugreg[7]&0b11111111))
        return 0;
    uintptr_t res = 0;
    for(int i=0; i<4; ++i)
        if(my_private_x64->u_debugreg[7]&(1<<(i*2)) && !(my_private_x64->u_debugreg[7]&(0b11<<(16+4*i)))) {
            uintptr_t a = my_private_x64->u_debugreg[i];
            if((start<=a) && (end>=a) && (!res || a<res))
                res = a;
        }
    return res;
}

int isAddressHB_EXE(uintptr_t addr)
{
    if(!(my_private_x64->u_debugreg[7]&0b11111111))
        return 0;
    for(int i=0; i<4; ++i)
        if(my_private_x64->u_debugreg[7]&(1<<(i*2)) && !(my_private_x64->u_debugreg[7]&(0b11<<(16+4*i)))) {
            if(addr==my_private_x64->u_debugreg[i]) {
                my_private_x64->u_debugreg[6] |= 1<<i;
                return 1;
            }
        }
    return 0;
}

void markSingleStep()
{
    my_private_x64->u_debugreg[6] |= 1<<14;
}