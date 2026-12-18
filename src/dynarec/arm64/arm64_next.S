// SPDX-License-Identifier: MIT
//arm update linker table for dynarec
//called with pointer to emu as 1st parameter

#include "arm64_mapping.h"

.text
.align 4

.extern LinkNext
.extern LinkNextInvalid

.global arm64_next
.global arm64_next_invalid

    .8byte  0   // NULL pointer before arm64_next, for getDB
arm64_next:
    // emu is r0
    // IP address is r1
    str     x14, [x0, #(8 * 4)]   // RSP
    str     x27, [x0, #(8 * 17)]  // RIP
    sub     sp,  sp,  (8 * 12)
    stp     x0,  x1,  [sp, (8 *  0)]
    stp     x10, x11, [sp, (8 *  2)]
    stp     x12, x13, [sp, (8 *  4)]
    stp     x14, x15, [sp, (8 *  6)]
    stp     x16, x17, [sp, (8 *  8)]
    stp     ARM64_GUEST_R8, x27, [sp, (8 * 10)]    // also save x27(rip) to allow change in LinkNext

#if defined(_WIN32) && !defined(WOA)
    ldr     x18, [x0, 3104]
#endif
    mov     x1, x27     // xRIP, should not be needed most of the time
    mov     x2, x30      // "from" is in lr, so put in x2
    add     x3, sp, 8*11    // x3 is address to change rip
    // call the function
    arm64_restore_rounding 4, 5
    bl      LinkNext
    // preserve return value
    mov     x3, x0
    // pop regs
    ldp     x0, x1,   [sp, (8 *  0)]
    ldp     x10, x11, [sp, (8 *  2)]
    ldp     x12, x13, [sp, (8 *  4)]
    ldp     x14, x15, [sp, (8 *  6)]
    ldp     x16, x17, [sp, (8 *  8)]
    ldp     ARM64_GUEST_R8, x27, [sp, (8 * 10)]
    add     sp,  sp, (8 * 12)
    mrs     x5, fpcr
    str     x5, [x28, ARM64_FRAME_FPCR_OFFSET]
    arm64_sync_rounding 4, 5
    // return offset is jump address
    br      x3


arm64_next_invalid:
    // emu is r0
    // IP address is r1
    str     x14, [x0, #(8 * 4)]   // RSP
    str     x27, [x0, #(8 * 17)]  // RIP
    sub     sp,  sp,  (8 * 12)
    stp     x0,  x1,  [sp, (8 *  0)]
    stp     x10, x11, [sp, (8 *  2)]
    stp     x12, x13, [sp, (8 *  4)]
    stp     x14, x15, [sp, (8 *  6)]
    stp     x16, x17, [sp, (8 *  8)]
    stp     ARM64_GUEST_R8, x27, [sp, (8 * 10)]    // also save x27(rip) to allow change in LinkNext

#if defined(_WIN32) && !defined(WOA)
    ldr     x18, [x0, 3104]
#endif
    mov     x1, x27     // xRIP, should not be needed most of the time
    mov     x2, x30      // "from" is in lr, so put in x2
    add     x3, sp, 8*11    // x3 is address to change rip
    // call the function
    arm64_restore_rounding 4, 5
    bl      LinkNextInvalid
    // preserve return value
    mov     x3, x0
    // pop regs
    ldp     x0, x1,   [sp, (8 *  0)]
    ldp     x10, x11, [sp, (8 *  2)]
    ldp     x12, x13, [sp, (8 *  4)]
    ldp     x14, x15, [sp, (8 *  6)]
    ldp     x16, x17, [sp, (8 *  8)]
    ldp     ARM64_GUEST_R8, x27, [sp, (8 * 10)]
    add     sp,  sp, (8 * 12)
    mrs     x5, fpcr
    str     x5, [x28, ARM64_FRAME_FPCR_OFFSET]
    arm64_sync_rounding 4, 5
    // return offset is jump address
    br      x3

