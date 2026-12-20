#ifndef __HARDWARE_BREAK__H_
#define __HARDWARE_BREAK__H_
#include <stdint.h>

// return the lowest Execute hardware breakpoint address in [start, end], or 0 if none
uintptr_t isRangeHB_EXE(uintptr_t start, uintptr_t end);
// return 1 if a Execute hardware breakpoint exist at the address
int isAddressHB_EXE(uintptr_t addr);
// mark a SingleStep
void markSingleStep();

#endif //__HARDWARE_BREAK__H_