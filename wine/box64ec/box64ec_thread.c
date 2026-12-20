// SPDX-License-Identifier: MIT
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ntstatus.h>
#include <winternl.h>
#include <winnt.h>

#include "box64ec.h"
#include "box64ec_private.h"
#include "custommem.h"
#include "debug.h"
#include "env.h"
#include "hbreak.h"
#include "os.h"
#include "sysinfo.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "emu/x87emu_private.h"
#include "wine/compiler.h"

NTSYSAPI NTSTATUS NTAPI NtDuplicateObject(HANDLE source_process,
                                           HANDLE source_handle,
                                           HANDLE target_process,
                                           PHANDLE target_handle,
                                           ACCESS_MASK access,
                                           ULONG attributes,
                                           ULONG options);
NTSYSAPI NTSTATUS NTAPI NtSuspendThread(HANDLE thread, PULONG previous_count);
NTSYSAPI BOOLEAN WINAPI RtlIsCurrentThread(HANDLE thread);

static uint32_t x86emu_parity_tab[8] = {
    0x96696996, 0x69969669, 0x69969669, 0x96696996,
    0x69969669, 0x96696996, 0x96696996, 0x69969669,
};

NTSTATUS WINAPI ThreadInit(void)
{
    CHPE_V2_CPU_AREA_INFO* area = Box64EC_GetCpuArea();
    ARM64EC_NT_CONTEXT* ctx;
    x64emu_t* emu;
    box64ec_thr_t* thr;

    printf_log(LOG_DEBUG, "box64ec ThreadInit()\n");
    if (!area) {
        return STATUS_UNSUCCESSFUL;
    }

    emu = WinCalloc(1, sizeof(*emu));
    if (!emu) {
        return STATUS_NO_MEMORY;
    }
    thr = WinCalloc(1, sizeof(*thr));
    if (!thr) {
        WinFree(emu);
        return STATUS_NO_MEMORY;
    }
    area->EmulatorData[EC_DATA_THR] = thr;
    area->SuspendDoorbell = (ULONG*)&emu->suspend_doorbell;
    emu->live_mxcsr = emu->live_fpcr = BOX64EC_MXCSR_UNKNOWN;
    if (Box64EC_InitCallretStack(emu)) {
        area->SuspendDoorbell = NULL;
        area->EmulatorData[EC_DATA_THR] = NULL;
        WinFree(thr);
        WinFree(emu);
        return STATUS_NO_MEMORY;
    }

#ifdef WOA
    void* stack = NULL;
    SIZE_T stack_size = 0x40000;
    NTSTATUS status = NtAllocateVirtualMemory(NtCurrentProcess(), &stack, 0, &stack_size,
                                             MEM_RESERVE | MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
    if (status) {
        Box64EC_FreeCallretStack(emu);
        area->SuspendDoorbell = NULL;
        area->EmulatorData[EC_DATA_THR] = NULL;
        WinFree(thr);
        WinFree(emu);
        return status;
    }
    area->EmulatorStackLimit = (uintptr_t)stack;
    area->EmulatorStackBase = (uintptr_t)stack + stack_size;
#endif

    emu->context = &Box64EC_Context;
    for (int i = 0; i < 16; ++i)
        emu->sbiidx[i] = &emu->regs[i];
    emu->sbiidx[4] = &emu->zero;
    emu->x64emu_parity_tab = x86emu_parity_tab;
    reset_fpu(emu);
    emu->segs[_CS] = 0x33;
    emu->segs[_DS] = 0x2b;
    emu->segs[_ES] = 0x2b;
    emu->segs[_FS] = 0x53;
    emu->segs[_GS] = 0x2b;
    emu->segs[_SS] = 0x2b;
    emu->win64_teb = (uint64_t)NtCurrentTeb();
    emu->segs_offs[_GS] = (uintptr_t)emu->win64_teb;

    if (!area->ContextAmd64)
        area->ContextAmd64 = (ARM64EC_NT_CONTEXT*)&area->EmulatorDataInline;
    ctx = area->ContextAmd64;

    if (!ctx->AMD64_SegCs) {
        ctx->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS | CONTEXT_FLOATING_POINT;
        ctx->AMD64_SegCs = 0x33;
        ctx->AMD64_SegDs = 0x2b;
        ctx->AMD64_SegEs = 0x2b;
        ctx->AMD64_SegFs = 0x53;
        ctx->AMD64_SegGs = 0x2b;
        ctx->AMD64_SegSs = 0x2b;
        ctx->AMD64_EFlags = 0x202;
        ctx->AMD64_MxCsr = 0x1f80;
        ctx->AMD64_MxCsr_copy = 0x1f80;
        ctx->AMD64_ControlWord = 0x27f;
    }

    printf_log(LOG_DEBUG, "box64ec ThreadInit: emu_stack=%p..%p ctx=%p\n",
               (void*)(uintptr_t)area->EmulatorStackLimit,
               (void*)(uintptr_t)area->EmulatorStackBase,
               (void*)ctx);

    area->EmulatorData[EC_DATA_EMU] = emu;
    area->EmulatorData[EC_DATA_ENTER] = (void*)Box64EC_EnterX64;
    area->EmulatorData[EC_DATA_ENTER_CTX] = (void*)Box64EC_BeginSimulation;

    return STATUS_SUCCESS;
}

static void free_thread_state(CHPE_V2_CPU_AREA_INFO* area)
{
    x64emu_t* emu;
    void* thr;

    if (!area)
        return;
    InterlockedExchangePointer((void* volatile*)&area->SuspendDoorbell, NULL);
    /* Concurrent termination callbacks must claim each allocation only once. */
    emu = InterlockedExchangePointer(&area->EmulatorData[EC_DATA_EMU], NULL);
    thr = InterlockedExchangePointer(&area->EmulatorData[EC_DATA_THR], NULL);
    if (emu) {
        setDebugRegisters(emu, (const uint64_t[8]){0});
        Box64EC_FreeCallretStack(emu);
        FreeX64Emu(&emu);
    }
    if (thr) {
#ifdef WOA
        void* stack = (void*)(uintptr_t)area->EmulatorStackLimit;
        SIZE_T stack_size = 0;
        area->EmulatorStackLimit = 0;
        area->EmulatorStackBase = 0;
        NtFreeVirtualMemory(NtCurrentProcess(), &stack, &stack_size, MEM_RELEASE);
#endif
        WinFree(thr);
    }
}

void WINAPI ThreadTerm(HANDLE handle, LONG exit_code)
{
    typedef struct {
        NTSTATUS ExitStatus;
        PVOID TebBaseAddress;
        CLIENT_ID ClientId;
        ULONG_PTR AffinityMask;
        LONG Priority;
        LONG BasePriority;
    } thread_basic_information_t;

    CHPE_V2_CPU_AREA_INFO* area;
    thread_basic_information_t info;
    OBJECT_BASIC_INFORMATION access;
    HANDLE thread = NULL;
    NTSTATUS status;

    /* Wine invokes this callback before checking the original handle's access. */
    status = NtQueryObject(handle, ObjectBasicInformation, &access, sizeof(access), NULL);
    if (status || !(access.GrantedAccess & THREAD_TERMINATE))
        return;

    if (RtlIsCurrentThread(handle)) {
        area = Box64EC_GetCpuArea();
        printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p status=%08x area=%p\n",
                         handle, (unsigned)exit_code, area);
        free_thread_state(area);
        return;
    }

    status = NtDuplicateObject(NtCurrentProcess(), handle,
                               NtCurrentProcess(), &thread,
                               THREAD_QUERY_INFORMATION |
                               THREAD_SUSPEND_RESUME, 0, 0);
    if (status) {
        printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p duplicate failed=%08x\n",
                         handle, (unsigned)status);
        return;
    }

    status = NtQueryInformationThread(thread, ThreadBasicInformation,
                                      &info, sizeof(info), NULL);
    if (status) {
        printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p query failed=%08x\n",
                         handle, (unsigned)status);
        NtClose(thread);
        return;
    }
    if (!info.TebBaseAddress) {
        printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p has no TEB\n", handle);
        NtClose(thread);
        return;
    }

    mutex_lock(&Box64EC_Context.mutex_dyndump);
    status = NtSuspendThread(thread, NULL);
    if (status) {
        mutex_unlock(&Box64EC_Context.mutex_dyndump);
        printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p suspend failed=%08x\n",
                         handle, (unsigned)status);
        NtClose(thread);
        return;
    }

    area = *(CHPE_V2_CPU_AREA_INFO**)(
        (char*)info.TebBaseAddress + TEB_CHPE_V2_CPU_AREA_OFFSET);
    printf_log(LOG_DEBUG, "box64ec ThreadTerm handle=%p status=%08x area=%p\n",
                     handle, (unsigned)exit_code, area);

    free_thread_state(area);
    mutex_unlock(&Box64EC_Context.mutex_dyndump);
    NtClose(thread);
}
