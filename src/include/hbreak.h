#ifndef __HARDWARE_BREAK__H_
#define __HARDWARE_BREAK__H_
#include <stdint.h>

typedef struct x64emu_s x64emu_t;

#ifdef _WIN32
void setDebugRegisters(x64emu_t* emu, const uint64_t dr[8]);
#endif
// return the lowest Execute hardware breakpoint address in [start, end], or 0 if none
uintptr_t isRangeHB_EXE(uintptr_t start, uintptr_t end);
// return 1 if a Execute hardware breakpoint exist at the address
int isAddressHB_EXE(x64emu_t* emu, uintptr_t addr);
// mark a SingleStep
void markSingleStep(x64emu_t* emu);

#endif //__HARDWARE_BREAK__H_
