// SPDX-License-Identifier: MIT
//
// Native trampoline templates for libbox64.
// A stub loads the guest function and the dispatcher from its own literal pool,
// puts the guest address in the argument register after the slot's arguments, and tail-jumps to the dispatcher.
// The template is copied into an executable pool at runtime and the two literals are patched,
// all code remains PC-relative, so the copy is valid.
//
// The labels stay local so the linker resolves the PC-relative loads without dynamic relocations.
// py_tramp_templates exposes start/size/guest/dispatch offsets to C.

#if defined(ARM64)

#define PY_TRAMP(N, R)                                  \
    .p2align 4;                                         \
    py_tramp_##N##_start:                               \
    ldr x##R, py_tramp_##N##_guest;                     \
    ldr x16, py_tramp_##N##_dispatch;                   \
    br x16;                                             \
    .p2align 3;                                         \
    py_tramp_##N##_guest: .quad 0;                      \
    py_tramp_##N##_dispatch: .quad 0;                   \
    py_tramp_##N##_end:

PY_TRAMP(1, 1)
PY_TRAMP(2, 2)
PY_TRAMP(3, 3)
PY_TRAMP(4, 4)

.section .data.rel.ro.local,"aw",%progbits
.p2align 3
.globl py_tramp_templates
.hidden py_tramp_templates
py_tramp_templates:
    .quad py_tramp_1_start, py_tramp_1_end - py_tramp_1_start, py_tramp_1_guest - py_tramp_1_start, py_tramp_1_dispatch - py_tramp_1_start
    .quad py_tramp_2_start, py_tramp_2_end - py_tramp_2_start, py_tramp_2_guest - py_tramp_2_start, py_tramp_2_dispatch - py_tramp_2_start
    .quad py_tramp_3_start, py_tramp_3_end - py_tramp_3_start, py_tramp_3_guest - py_tramp_3_start, py_tramp_3_dispatch - py_tramp_3_start
    .quad py_tramp_4_start, py_tramp_4_end - py_tramp_4_start, py_tramp_4_guest - py_tramp_4_start, py_tramp_4_dispatch - py_tramp_4_start

#elif defined(RV64)

.option norelax

#define PY_TRAMP(N, R)                                  \
    .p2align 4;                                         \
    py_tramp_##N##_start:                               \
    lla a##R, py_tramp_##N##_guest;                     \
    ld a##R, 0(a##R);                                   \
    lla t0, py_tramp_##N##_dispatch;                    \
    ld t0, 0(t0);                                       \
    jr t0;                                              \
    .p2align 3;                                         \
    py_tramp_##N##_guest: .quad 0;                      \
    py_tramp_##N##_dispatch: .quad 0;                   \
    py_tramp_##N##_end:

PY_TRAMP(1, 1)
PY_TRAMP(2, 2)
PY_TRAMP(3, 3)
PY_TRAMP(4, 4)

.section .data.rel.ro.local,"aw",%progbits
.p2align 3
.globl py_tramp_templates
.hidden py_tramp_templates
py_tramp_templates:
    .quad py_tramp_1_start, py_tramp_1_end - py_tramp_1_start, py_tramp_1_guest - py_tramp_1_start, py_tramp_1_dispatch - py_tramp_1_start
    .quad py_tramp_2_start, py_tramp_2_end - py_tramp_2_start, py_tramp_2_guest - py_tramp_2_start, py_tramp_2_dispatch - py_tramp_2_start
    .quad py_tramp_3_start, py_tramp_3_end - py_tramp_3_start, py_tramp_3_guest - py_tramp_3_start, py_tramp_3_dispatch - py_tramp_3_start
    .quad py_tramp_4_start, py_tramp_4_end - py_tramp_4_start, py_tramp_4_guest - py_tramp_4_start, py_tramp_4_dispatch - py_tramp_4_start

#elif defined(LA64)

#define PY_TRAMP(N, R)                                                          \
    .p2align 4;                                                                 \
    py_tramp_##N##_start:                                                       \
    /* pcaddi $r12, (target - PC) / 4 */                                        \
    .word 0x1800000c | (((py_tramp_##N##_guest - .) >> 2 & 0xfffff) << 5);      \
    ld.d $r##R, $r12, 0;                                                        \
    .word 0x1800000c | (((py_tramp_##N##_dispatch - .) >> 2 & 0xfffff) << 5);   \
    ld.d $r12, $r12, 0;                                                         \
    jirl $r0, $r12, 0;                                                          \
    .p2align 3;                                                                 \
    py_tramp_##N##_guest: .dword 0;                                             \
    py_tramp_##N##_dispatch: .dword 0;                                          \
    py_tramp_##N##_end:

PY_TRAMP(1, 5)
PY_TRAMP(2, 6)
PY_TRAMP(3, 7)
PY_TRAMP(4, 8)

.section .data.rel.ro.local,"aw",%progbits
.p2align 3
.globl py_tramp_templates
.hidden py_tramp_templates
py_tramp_templates:
    .dword py_tramp_1_start, py_tramp_1_end - py_tramp_1_start, py_tramp_1_guest - py_tramp_1_start, py_tramp_1_dispatch - py_tramp_1_start
    .dword py_tramp_2_start, py_tramp_2_end - py_tramp_2_start, py_tramp_2_guest - py_tramp_2_start, py_tramp_2_dispatch - py_tramp_2_start
    .dword py_tramp_3_start, py_tramp_3_end - py_tramp_3_start, py_tramp_3_guest - py_tramp_3_start, py_tramp_3_dispatch - py_tramp_3_start
    .dword py_tramp_4_start, py_tramp_4_end - py_tramp_4_start, py_tramp_4_guest - py_tramp_4_start, py_tramp_4_dispatch - py_tramp_4_start

#else

#error "libbox64 dynamic trampolines are not implemented for this host"

#endif

.section .note.GNU-stack,"",%progbits
