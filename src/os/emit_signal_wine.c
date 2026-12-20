/*
 * Copyright 2022-2025 André Zwing
 * Copyright 2023 Alexandre Julliard
 */
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include <string.h>
#include <stdint.h>

#include "x64_signals.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "regs.h"
#include "debug.h"
#include "custommem.h"
#include "wine/compiler.h"
#ifdef BOX64EC
#include "box64ec.h"
#include "os.h"
#include "emu/x64run_private.h"

#endif
#ifdef WOW64
void WowBox64_RaiseGuestException(x64emu_t* emu, EXCEPTION_RECORD* rec);
#endif

#if defined(WOA) && defined(WOW64)
static int is_port_io(const uint8_t* instruction)
{
    for (unsigned length = 0; length < 15; ++length) {
        switch (instruction[length]) {
        case 0x26: case 0x2e: case 0x36: case 0x3e:
        case 0x64: case 0x65: case 0x66: case 0x67:
        case 0xf2: case 0xf3:
            continue;
        case 0x6c ... 0x6f:
        case 0xe4 ... 0xe7:
        case 0xec ... 0xef:
            return 1;
        default:
            return 0;
        }
    }
    return 0;
}
#endif

void EmitSignal(x64emu_t* emu, int sig, void* addr, int code)
{
#ifdef BOX64EC
    EXCEPTION_RECORD rec;

    memset(&rec, 0, sizeof(rec));
    rec.ExceptionAddress = addr;

    switch (sig) {
        case X64_SIGILL:
            printf_log(LOG_DEBUG, "box64ec SIGILL at %p code=%d\n", addr, code);
            rec.ExceptionCode = STATUS_ILLEGAL_INSTRUCTION;
            break;
        case X64_SIGSEGV:
            printf_log(LOG_DEBUG, "box64ec SIGSEGV at %p code=0x%x\n", addr, code);
            if (code == 0xbad0 && Box64EC_IsPrivilegedInstruction(addr)) {
                rec.ExceptionCode = STATUS_PRIVILEGED_INSTRUCTION;
                break;
            }
            /* Real AV shape (2 params). Do NOT mark NONCONTINUABLE - that
             * forces Wine into a second-chance path while still on the
             * emulator stack and nests past EmulatorStackBase. */
            rec.ExceptionCode = STATUS_ACCESS_VIOLATION;
            rec.NumberParameters = 2;
            rec.ExceptionInformation[0] = 0; /* read */
            rec.ExceptionInformation[1] = code == 0xbad0
                ? (ULONG_PTR)-1 : (ULONG_PTR)addr;
            break;
        case X64_SIGTRAP:
            printf_log(LOG_DEBUG, "box64ec SIGTRAP at %p code=%d\n", addr, code);
            rec.ExceptionCode = code == 1 ? STATUS_SINGLE_STEP : STATUS_BREAKPOINT;
            if (code == 1)
                emu->eflags.x64 &= ~(1u << 8);
            break;
        default:
            printf_log(LOG_DEBUG, "box64ec unknown signal %d at %p code=%d\n",
                             sig, addr, code);
            rec.ExceptionCode = STATUS_ILLEGAL_INSTRUCTION;
            break;
    }
    Box64EC_RaiseGuestException(&rec);
#else
    if (sig == X64_SIGTRAP && code == 1) {
        EXCEPTION_RECORD rec = {
            .ExceptionCode = STATUS_SINGLE_STEP,
            .ExceptionAddress = addr,
        };
        CLEAR_FLAG(F_TF);
        WowBox64_RaiseGuestException(emu, &rec);
        return;
    }
    if (sig == X64_SIGILL) {
        EXCEPTION_RECORD rec = {
            .ExceptionCode = STATUS_ILLEGAL_INSTRUCTION,
            .ExceptionAddress = addr,
        };
        WowBox64_RaiseGuestException(emu, &rec);
        return;
    }
#ifdef WOA
    if (sig == X64_SIGSEGV && code == 0xbad0 && addr && is_port_io(addr)) {
        EXCEPTION_RECORD rec = {
            .ExceptionCode = STATUS_PRIVILEGED_INSTRUCTION,
            .ExceptionAddress = addr,
        };
        WowBox64_RaiseGuestException(emu, &rec);
        return;
    }
#endif
    EXCEPTION_RECORD rec;

    switch (sig) {
        case X64_SIGSEGV:
            printf_log(LOG_DEBUG, "SIGSEGV at %p with code %d\n", addr, code);
            rec.ExceptionCode = STATUS_ACCESS_VIOLATION;
            break;
        default:
            printf_log(LOG_INFO, "Warning, unknown signal %d at %p with code %d\n", sig, addr, code);
            rec.ExceptionCode = STATUS_ACCESS_VIOLATION;
            break;
    }
    rec.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
    rec.ExceptionRecord = NULL;
    rec.ExceptionAddress = addr;
    rec.NumberParameters = 0;
    RtlRaiseException(&rec);
#endif
}

void CheckExec(x64emu_t* emu, uintptr_t addr)
{
#ifdef BOX64EC
    /* Hitting ARM64EC DLL code while simulating → leave the interpreter. */
    if (Box64EC_IsEcCode(addr)) {
        printf_log(LOG_DEBUG, "box64ec interpreter-ec-exit addr=%p rip=%p rsp=%p\n",
                    (void*)addr, (void*)(uintptr_t)R_RIP,
                    (void*)(uintptr_t)R_RSP);
        Box64EC_RequestExitToNative(emu, addr);
    }
#else
    (void)emu;
    (void)addr;
#endif
}

void EmitDiv0(x64emu_t* emu, void* addr, int code)
{
#ifdef BOX64EC
    EXCEPTION_RECORD rec;
    (void)emu; (void)code;
    memset(&rec, 0, sizeof(rec));
    printf_log(LOG_DEBUG, "box64ec DIV0 at %p\n", addr);
    rec.ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
    rec.ExceptionAddress = addr;
    Box64EC_RaiseGuestException(&rec);
#else
    EXCEPTION_RECORD rec;
    rec.ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
    rec.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
    rec.ExceptionRecord = NULL;
    rec.ExceptionAddress = addr;
    rec.NumberParameters = 0;
    RtlRaiseException(&rec);
#endif
}

void EmuInt3(void* opaque, void* addr)
{
#ifdef BOX64EC
    x64emu_t* emu = opaque;
    EXCEPTION_RECORD rec;

    /* The interpreter cursor is past INT3; Wine handlers resume at INT3. */
    R_RIP = *(uintptr_t*)addr - 1;
    memset(&rec, 0, sizeof(rec));
    printf_log(LOG_DEBUG, "box64ec INT3 at %p\n", (void*)(uintptr_t)R_RIP);
    rec.ExceptionCode = STATUS_BREAKPOINT;
    rec.ExceptionAddress = (void*)(uintptr_t)R_RIP;
    rec.NumberParameters = 1;
    Box64EC_RaiseGuestException(&rec);
#elif defined(WOA)
    x64emu_t* emu = opaque;
    EXCEPTION_RECORD rec = {
        .ExceptionCode = STATUS_BREAKPOINT,
        .ExceptionAddress = (void*)(*(uintptr_t*)addr - 1),
        .NumberParameters = 1,
    };
    WowBox64_RaiseGuestException(emu, &rec);
#else
    EXCEPTION_RECORD rec;

    rec.ExceptionCode = STATUS_BREAKPOINT;
    rec.ExceptionFlags = 0;
    rec.ExceptionRecord = NULL;
    rec.ExceptionAddress = addr;
    rec.NumberParameters = 0;
    RtlRaiseException(&rec);
#endif
}
