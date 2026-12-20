// SPDX-License-Identifier: MIT
#ifndef __MY_CPUID_H__
#define __MY_CPUID_H__

#if defined(BOX64EC) && defined(WOA)
#define X86_SMSW_CR0 0x80010031u // expose PG, WP, NE, ET and PE
#else
#define X86_SMSW_CR0 0x11u // expose PE and ET
#endif

#include <stdint.h>
typedef struct x64emu_s x64emu_t;

void my_cpuid(x64emu_t* emu);
#endif //__MY_CPUID_H__
