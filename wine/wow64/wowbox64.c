/*
 * Copyright 2022-2025 André Zwing
 * Copyright 2023 Alexandre Julliard
 */
#include <stddef.h>
#include <stdio.h>
#include <windows.h>
#include <ntstatus.h>
#include <winternl.h>
#include <winnt.h>

#include "debug.h"
#include "os.h"
#include "custommem.h"
#include "dynablock.h"
#include "dynarec/arm64/dynarec_arm64_arch.h"
#include "env.h"
#include "emu/x64emu_private.h"
#include "emu/x87emu_private.h"
#include "emu/x64run_private.h"
#include "x64trace.h"
#include "box64context.h"
#include "box64cpu.h"
#include "box64cpu_util.h"
#include "build_info.h"
#include "freq.h"
#include "hbreak.h"
#include "rbtree.h"
#include "wine/compiler.h"
#include "wine/debug.h"
#include "hostext.h"
#include "sysinfo.h"

void adjustregs(x64emu_t* emu, void* pc);

uintptr_t box64_pagesize = 4096;

uint32_t default_gs = 0x2b;
uint32_t default_fs = 0;

int box64_rdtsc = 0;
uint8_t box64_rdtsc_shift = 0;
int box64_is32bits = 0;
int box64_unittest_mode = 0;
int box64_wine = 0; // this is for the emulated x86 Wine.
sysinfo_t box64_sysinfo = {0};

static uint32_t x86emu_parity_tab[8] = {
    0x96696996,
    0x69969669,
    0x69969669,
    0x96696996,
    0x69969669,
    0x96696996,
    0x96696996,
    0x69969669,
};

NTSYSAPI BOOLEAN WINAPI RtlIsCurrentThread(HANDLE thread);

#ifdef WOA
static UINT16* bopcode;
static NTSTATUS (WINAPI* wow64_system_service)(UINT, UINT*);
static void (WINAPI* wow64_process_pending_work)(void);
static NTSTATUS (WINAPI* wow64_raise_exception)(int, EXCEPTION_RECORD*);
#else
NTSTATUS WINAPI Wow64RaiseException(int code, EXCEPTION_RECORD* record);

static UINT16 DECLSPEC_ALIGN(4096) bopcode[4096 / sizeof(UINT16)];
static UINT16 DECLSPEC_ALIGN(4096) unxcode[4096 / sizeof(UINT16)];

typedef UINT64 unixlib_handle_t;
NTSTATUS(WINAPI* __wine_unix_call_dispatcher)(unixlib_handle_t, unsigned int, void*);
#endif

#define ROUND_ADDR(addr, mask) ((void*)((UINT_PTR)(addr) & ~(UINT_PTR)(mask)))
#define ROUND_SIZE(addr, size) (((SIZE_T)(size) + ((UINT_PTR)(addr) & page_mask) + page_mask) & ~page_mask)
static const UINT_PTR page_mask = 0xfff;

/* reserved TEB64 TLS slots for Wow64
#define WOW64_TLS_CPURESERVED      1
#define WOW64_TLS_TEMPLIST         3
#define WOW64_TLS_USERCALLBACKDATA 5
#define WOW64_TLS_APCLIST          7
#define WOW64_TLS_FILESYSREDIR     8
#define WOW64_TLS_WOW64INFO        10
#define WOW64_TLS_MAX_NUMBER       19
*/
#define WOW64_TLS_ENTRY_CONTEXT (WOW64_TLS_MAX_NUMBER - 1)
#define WOW64_TLS_EMU           (WOW64_TLS_MAX_NUMBER - 2)

int is_addr_unaligned(uintptr_t addr)
{
    // FIXME
    return 0;
}

int is_addr_autosmc(uintptr_t addr)
{
    // FIXME
    return 0;
}

#ifdef DYNAREC
int nUnalignedRange(uintptr_t start, size_t size)
{
    // FIXME
    return 0;
}
void getUnalignedRange(uintptr_t start, size_t size, uintptr_t addrs[])
{
    //FIXME
}
#endif

typedef void (*wrapper_t)(x64emu_t* emu, uintptr_t fnc);
int isSimpleWrapper(wrapper_t fun)
{
    return 0;
}

int isRetX87Wrapper(wrapper_t fun)
{
    return 0;
}

cpu_ext_t cpuext = {0};

static box64context_t box64_context;
box64context_t* my_context = &box64_context;


void fpu_to_box(WOW64_CONTEXT* ctx, x64emu_t* emu)
{
    XMM_SAVE_AREA32* fpu = (XMM_SAVE_AREA32*)ctx->ExtendedRegisters;

    emu->mxcsr.x32 = fpu->MxCsr;
    emu->cw.x16 = fpu->ControlWord;
    emu->sw.x16 = fpu->StatusWord;
    if (BOX64ENV(x87fip))
    emu->fpu_ip = fpu->ErrorOffset;

    LD2D(&ctx->FloatSave.RegisterArea[0], &emu->x87[0]);
    LD2D(&ctx->FloatSave.RegisterArea[10], &emu->x87[1]);
    LD2D(&ctx->FloatSave.RegisterArea[20], &emu->x87[2]);
    LD2D(&ctx->FloatSave.RegisterArea[30], &emu->x87[3]);
    LD2D(&ctx->FloatSave.RegisterArea[40], &emu->x87[4]);
    LD2D(&ctx->FloatSave.RegisterArea[50], &emu->x87[5]);
    LD2D(&ctx->FloatSave.RegisterArea[60], &emu->x87[6]);
    LD2D(&ctx->FloatSave.RegisterArea[70], &emu->x87[7]);
    memcpy(emu->xmm, fpu->XmmRegisters, sizeof(emu->xmm));
}

void box_to_fpu(WOW64_CONTEXT* ctx, x64emu_t* emu)
{
    XMM_SAVE_AREA32* fpu = (XMM_SAVE_AREA32*)ctx->ExtendedRegisters;

    fpu->MxCsr = emu->mxcsr.x32;
    fpu->ControlWord = emu->cw.x16;
    fpu->StatusWord = emu->sw.x16;
    if (BOX64ENV(x87fip)) {
    fpu->ErrorOffset = emu->fpu_ip;
    ctx->FloatSave.ErrorOffset = emu->fpu_ip;
    }

    D2LD(&emu->x87[0], &ctx->FloatSave.RegisterArea[0]);
    D2LD(&emu->x87[1], &ctx->FloatSave.RegisterArea[10]);
    D2LD(&emu->x87[2], &ctx->FloatSave.RegisterArea[20]);
    D2LD(&emu->x87[3], &ctx->FloatSave.RegisterArea[30]);
    D2LD(&emu->x87[4], &ctx->FloatSave.RegisterArea[40]);
    D2LD(&emu->x87[5], &ctx->FloatSave.RegisterArea[50]);
    D2LD(&emu->x87[6], &ctx->FloatSave.RegisterArea[60]);
    D2LD(&emu->x87[7], &ctx->FloatSave.RegisterArea[70]);
    memcpy(fpu->XmmRegisters, emu->xmm, sizeof(emu->xmm));
}

static NTSTATUS invalidate_mapped_section(PVOID addr)
{
    MEMORY_BASIC_INFORMATION mem_info;
    SIZE_T size;
    void* base;

    NTSTATUS ret = NtQueryVirtualMemory(NtCurrentProcess(), addr, MemoryBasicInformation, &mem_info, sizeof(mem_info), NULL);

    if (!NT_SUCCESS(ret))
        return ret;

    base = mem_info.AllocationBase;
    size = (char*)mem_info.BaseAddress + mem_info.RegionSize - (char*)base;

    while (!NtQueryVirtualMemory(NtCurrentProcess(), (char*)base + size, MemoryBasicInformation, &mem_info, sizeof(mem_info), NULL) && mem_info.AllocationBase == base) {
        size += mem_info.RegionSize;
    }

    unprotectDB((uintptr_t)base, (DWORD64)size, 1);
    return STATUS_SUCCESS;
}

void WINAPI BTCpuFlushInstructionCache2(LPCVOID addr, SIZE_T size)
{
    printf_log(LOG_DEBUG, "BTCpuFlushInstructionCache2(%p, %zu)\n", addr, size);
    unprotectDB((uintptr_t)addr, (size_t)size, 1);
}

void WINAPI BTCpuFlushInstructionCacheHeavy(LPCVOID addr, SIZE_T size)
{
    printf_log(LOG_DEBUG, "BTCpuFlushInstructionCacheHeavy(%p, %zu)\n", addr, size);
    unprotectDB((uintptr_t)addr, (size_t)size, 1);
}

void* WINAPI BTCpuGetBopCode(void)
{
    printf_log(LOG_DEBUG, "BTCpuGetBopCode()\n");
    return bopcode;
}

#ifndef WOA
void* WINAPI __wine_get_unix_opcode(void)
{
    printf_log(LOG_DEBUG, "__wine_get_unix_opcode()\n");
    return (UINT32*)&unxcode;
}
#endif

NTSTATUS WINAPI BTCpuGetContext(HANDLE thread, HANDLE process, void* unknown, WOW64_CONTEXT* ctx)
{
    printf_log(LOG_DEBUG, "BTCpuGetContext(%p, %p, %p, %p)\n", thread, process, unknown, ctx);
    return NtQueryInformationThread(thread, ThreadWow64Context, ctx, sizeof(*ctx), NULL);
}

BOOLEAN WINAPI BTCpuIsProcessorFeaturePresent(UINT feature)
{
    return Box64WineIsProcessorFeaturePresent(feature);
}

void WINAPI BTCpuUpdateProcessorInformation(SYSTEM_CPU_INFORMATION* info)
{
    Box64WineUpdateProcessorInformation(info, PROCESSOR_ARCHITECTURE_INTEL);
}

void WINAPI BTCpuNotifyMemoryDirty(PVOID addr, SIZE_T size)
{
    printf_log(LOG_DEBUG, "BTCpuNotifyMemoryDirty(%p, %zu)\n", addr, size);
    unprotectDB((uintptr_t)addr, (size_t)size, 1);
}

void WINAPI BTCpuNotifyMemoryFree(PVOID addr, SIZE_T size, ULONG free_type
#ifdef WOA
    , BOOL is_post, NTSTATUS status
#endif
)
{
#ifdef WOA
    if (is_post || !addr)
        return;
#endif
    printf_log(LOG_DEBUG, "BTCpuNotifyMemoryFree(%p, %zu, %u)\n", addr, size, free_type);
    if (!size)
        invalidate_mapped_section(addr);
    else if (free_type & MEM_DECOMMIT)
        unprotectDB((uintptr_t)ROUND_ADDR(addr, page_mask), (DWORD64)ROUND_SIZE(addr, size), 1);
}

void WINAPI BTCpuNotifyMemoryProtect(PVOID addr, SIZE_T size, DWORD new_protect
#ifdef WOA
    , BOOL is_post, NTSTATUS status
#endif
)
{
#ifdef WOA
    if (is_post || !addr || !size)
        return;
    unprotectDB((uintptr_t)addr, size, 1);
#else
    printf_log(LOG_DEBUG, "BTCpuNotifyMemoryProtect(%p, %zu, %08x)\n", addr, size, new_protect);
    if (!(new_protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)))
        return;
    unprotectDB((uintptr_t)addr, size, 1);
#endif
}

void WINAPI BTCpuNotifyMemoryAlloc(PVOID addr, SIZE_T size, ULONG type, DWORD protect, BOOL is_post, NTSTATUS status)
{
    const DWORD exec = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;

    // V8 can recommit or reset code pages without calling BTCpuNotifyMemoryProtect.
    if (!addr || !size || !((type & MEM_RESET) || ((type & MEM_COMMIT) && (protect & exec))))
        return;
    // A block validated before the reset took effect needs another check.
    if (!is_post || ((type & MEM_RESET) && NT_SUCCESS(status)))
        unprotectDB((uintptr_t)addr, size, 1);
}

#ifdef WOA
void WINAPI BTCpuNotifyUnmapViewOfSection(PVOID addr, BOOL is_post, NTSTATUS status)
{
    if (!is_post && addr)
        invalidate_mapped_section(addr);
}

void WINAPI BTCpuNotifyReadFile(HANDLE file, PVOID addr, SIZE_T size, BOOL is_post, NTSTATUS status)
{
    if (!is_post && addr && size)
        unprotectDB((uintptr_t)addr, size, 1);
}

static NTSTATUS init_native_wow64(void)
{
    HMODULE module;
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, L"wow64.dll");
    NTSTATUS status = LdrGetDllHandle(NULL, 0, &name, &module);
    if (status)
        return status;

    wow64_system_service = RtlFindExportedRoutineByName(module, "Wow64SystemServiceEx");
    wow64_process_pending_work = RtlFindExportedRoutineByName(module, "Wow64ProcessPendingCrossProcessItems");
    wow64_raise_exception = RtlFindExportedRoutineByName(module, "Wow64RaiseException");
    if (!wow64_system_service || !wow64_raise_exception)
        return STATUS_PROCEDURE_NOT_FOUND;

    void* bridge = NULL;
    SIZE_T size = sizeof(*bopcode);
    status = NtAllocateVirtualMemory(NtCurrentProcess(), &bridge, 0x7fffffff, &size,
                                     MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (status)
        return status;
    bopcode = bridge;
    *bopcode = 0x2ecd;
    return STATUS_SUCCESS;
}
#else
void WINAPI BTCpuNotifyUnmapViewOfSection(PVOID addr, ULONG flags)
{
    printf_log(LOG_DEBUG, "BTCpuNotifyUnmapViewOfSection(%p, %u)\n", addr, flags);
    invalidate_mapped_section(addr);
}
#endif

NTSTATUS WINAPI BTCpuProcessInit(void)
{
    printf_log(LOG_DEBUG, "BTCpuProcessInit()\n");
#ifndef WOA
    HMODULE module;
    UNICODE_STRING str;
    void** p__wine_unix_call_dispatcher;
#endif

#define STATIC_ASSERT(COND, MSG) typedef char static_assertion_##MSG[(!!(COND)) * 2 - 1]
    /* otherwise adjust arm64_epilog.S and arm64_next.S */
    STATIC_ASSERT(offsetof(x64emu_t, win64_teb) == 3104, offset_of_b_must_be_4);
#undef STATIC_ASSERT

    LoadEnvVariables();
    init_custommem_helper(&box64_context);
    InitializeEnvFiles();
    InitializeSystemInfo();

    if (!BOX64ENV(nobanner)) PrintBox64Version(1);
    if (DetectHostCpuFeatures())
        PrintHostCpuFeatures();
    else {
        printf_log(LOG_INFO, "Minimum CPU requirements not met, disabling DynaRec\n");
        SET_BOX64ENV(dynarec, 0);
    }

    printf_log(LOG_DEBUG, "Using separate xmm/ymm registers\n");

    TCHAR filename[MAX_PATH];
    if (GetModuleFileNameA(NULL, filename, MAX_PATH)) {
        char* shortname = strrchr(filename, '\\');
        if (shortname) {
            shortname++;
            ApplyEnvFileEntry(shortname);
        }
    }

    PrintEnvVariables(&box64env, LOG_INFO);

#ifdef WOA
    NTSTATUS status = init_native_wow64();
    if (status)
        return status;
#else
    memset(bopcode, 0xc3, sizeof(bopcode));
    memset(unxcode, 0xc3, sizeof(unxcode));
    bopcode[0] = 0x2ecd;
    unxcode[0] = 0x2ecd;

    if ((ULONG_PTR)bopcode >> 32 || (ULONG_PTR)unxcode >> 32) {
        printf_log(LOG_NONE, "box64cpu loaded above 4G, disabling\n");
        return STATUS_INVALID_ADDRESS;
    }

    RtlInitUnicodeString(&str, L"ntdll.dll");
    NTSTATUS status = LdrGetDllHandle(NULL, 0, &str, &module);
    if (status)
        return status;
    p__wine_unix_call_dispatcher = RtlFindExportedRoutineByName(module, "__wine_unix_call_dispatcher");
    if (!p__wine_unix_call_dispatcher || !*p__wine_unix_call_dispatcher)
        return STATUS_PROCEDURE_NOT_FOUND;
    __wine_unix_call_dispatcher = *p__wine_unix_call_dispatcher;
#endif

    box64_context.db_sizes = rbtree_init("db_sizes");
    RtlInitializeCriticalSection(&box64_context.mutex_dyndump);
    RtlInitializeCriticalSection(&box64_context.mutex_trace);
    RtlInitializeCriticalSection(&box64_context.mutex_tls);
    RtlInitializeCriticalSection(&box64_context.mutex_thread);
    RtlInitializeCriticalSection(&box64_context.mutex_bridge);
    RtlInitializeCriticalSection(&box64_context.mutex_lock);

    InitX64Trace(&box64_context);

    return STATUS_SUCCESS;
}

static void load_debug_registers(x64emu_t* emu, const WOW64_CONTEXT* ctx)
{
    const uint64_t dr[8] = {ctx->Dr0, ctx->Dr1, ctx->Dr2, ctx->Dr3, 0, 0, ctx->Dr6, ctx->Dr7};
    setDebugRegisters(emu, dr);
    emu->flags.no_tf = ACCESS_FLAG(F_TF);
}

static void save_guest_context(WOW64_CONTEXT* ctx, x64emu_t* emu)
{
    CHECK_FLAGS(emu);
    ctx->Eax = R_EAX;
    ctx->Ecx = R_ECX;
    ctx->Edx = R_EDX;
    ctx->Ebx = R_EBX;
    ctx->Esp = R_ESP;
    ctx->Ebp = R_EBP;
    ctx->Esi = R_ESI;
    ctx->Edi = R_EDI;
    ctx->Eip = R_RIP;
    ctx->EFlags = emu->eflags.x64;
    ctx->Dr6 = emu->dr[6];
    box_to_fpu(ctx, emu);
}

void WowBox64_RaiseGuestException(x64emu_t* emu, EXCEPTION_RECORD* rec)
{
    WOW64_CPURESERVED* cpu = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
    CONTEXT* entry_context = NtCurrentTeb()->TlsSlots[WOW64_TLS_ENTRY_CONTEXT];
    save_guest_context((WOW64_CONTEXT*)(cpu + 1), emu);
    printf_log(LOG_DEBUG, "WOWBox64 guest exception 0x%08lx at %p\n", rec->ExceptionCode, rec->ExceptionAddress);

#ifdef WOA
    NTSTATUS status = wow64_raise_exception(-1, rec);
#else
    NTSTATUS status = Wow64RaiseException(-1, rec);
#endif
    if (NT_SUCCESS(status))
        status = NtContinue(entry_context, FALSE);
    RtlRaiseStatus(status);
}

NTSTATUS WINAPI BTCpuResetToConsistentState(EXCEPTION_POINTERS* ptrs)
{
    printf_log(LOG_DEBUG, "BTCpuResetToConsistentState(%p)\n", ptrs);
    x64emu_t* emu = NtCurrentTeb()->TlsSlots[WOW64_TLS_EMU];
    if (!emu) return STATUS_SUCCESS;

    EXCEPTION_RECORD* rec = ptrs->ExceptionRecord;
    CONTEXT* ctx = ptrs->ContextRecord;

    int write_fault = rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters == 2 && rec->ExceptionInformation[0] == 1;
    if (write_fault) {
        uintptr_t addr = rec->ExceptionInformation[1];
        uint32_t prot = getProtection(addr);
        if (prot & PROT_DYNAREC) {
            unprotectDB(addr, 1, 1);
            NtContinue(ctx, FALSE);
        } else if (prot & PROT_WRITE) {
            // Another writer may have lifted our protection before we got here.
            // The guest can also have made the page read-only since then.
            MEMORY_BASIC_INFORMATION info;
            if (NT_SUCCESS(NtQueryVirtualMemory(NtCurrentProcess(), (void*)addr, MemoryBasicInformation, &info, sizeof(info), NULL)) &&
                info.State == MEM_COMMIT && !(info.Protect & PAGE_GUARD) &&
                (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)))
                NtContinue(ctx, FALSE);
        }
    }

    dynablock_t* db = FindDynablockFromNativeAddress((void*)ctx->Pc);
    if (!db)
        return STATUS_SUCCESS;

    {
        WOW64_CPURESERVED* cpu = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
        WOW64_CONTEXT* wctx = (WOW64_CONTEXT*)(cpu + 1);
        uintptr_t x64pc = getX64Address(db, ctx->Pc);

        for (int i = 0; i < 8; i++) // x10-x17 hold RAX-RDI
            emu->regs[i].q[0] = (uint32_t)ctx->X[10 + i];
        emu->eflags.x64 = (uint32_t)ctx->X[26];
        R_RIP = x64pc ? x64pc : (uint32_t)ctx->X[27];
        if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
            if (x64pc) {
                if (write_fault) adjustregs(emu, (void*)ctx->Pc);
                adjust_arch(db, emu, ctx, x64pc);
            }
            rec->ExceptionAddress = ULongToPtr(R_EIP);
            WowBox64_RaiseGuestException(emu, rec);
        }
        save_guest_context(wctx, emu);
    }

    /* Replace the host context with one captured before JIT entry so host code can unwind */
    memcpy(ctx, NtCurrentTeb()->TlsSlots[WOW64_TLS_ENTRY_CONTEXT], sizeof(*ctx));
    return STATUS_SUCCESS;
}

NTSTATUS WINAPI BTCpuSetContext(HANDLE thread, HANDLE process, void* unknown, WOW64_CONTEXT* ctx)
{
    printf_log(LOG_DEBUG, "BTCpuSetContext(%p, %p, %p, %p)\n", thread, process, unknown, ctx);
    NTSTATUS status = NtSetInformationThread(thread, ThreadWow64Context, ctx, sizeof(*ctx));
    // Reload the guest registers when the current thread resumes through NtContinue.
    if (NT_SUCCESS(status) && RtlIsCurrentThread(thread)) {
        WOW64_CPURESERVED* cpu = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
        cpu->Flags |= WOW64_CPURESERVED_FLAG_RESET_STATE;
    }
    return status;
}

void WINAPI BTCpuSimulate(void)
{
    printf_log(LOG_DEBUG, "BTCpuSimulate()\n");
    WOW64_CPURESERVED* cpu = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
    x64emu_t* emu = NtCurrentTeb()->TlsSlots[WOW64_TLS_EMU];
    WOW64_CONTEXT* ctx = (WOW64_CONTEXT*)(cpu + 1);
    CONTEXT entry_context;

    RtlCaptureContext(&entry_context);
    NtCurrentTeb()->TlsSlots[WOW64_TLS_ENTRY_CONTEXT] = &entry_context;

    R_EAX = ctx->Eax;
    R_EBX = ctx->Ebx;
    R_ECX = ctx->Ecx;
    R_EDX = ctx->Edx;
    R_ESI = ctx->Esi;
    R_EDI = ctx->Edi;
    R_EBP = ctx->Ebp;
    R_RIP = ctx->Eip;
    R_ESP = ctx->Esp;
    R_CS = ctx->SegCs & 0xffff;
#ifdef WOA
    if (R_CS == 0x1b)
        R_CS = 0x23;
#endif
    R_DS = ctx->SegDs & 0xffff;
    R_ES = ctx->SegEs & 0xffff;
    R_FS = ctx->SegFs & 0xffff;
    R_GS = ctx->SegGs & 0xffff;
    R_SS = ctx->SegSs & 0xffff;
    emu->eflags.x64 = ctx->EFlags;
    load_debug_registers(emu, ctx);
    emu->segs_offs[_FS] = calculate_fs();
    emu->win64_teb = (uint64_t)NtCurrentTeb();

    fpu_to_box(ctx, emu);

    if (box64env.dynarec)
        DynaRun(emu);
    else
        Run(emu, 0);
}

NTSTATUS WINAPI BTCpuThreadInit(void)
{
    printf_log(LOG_DEBUG, "BTCpuThreadInit()\n");
    WOW64_CONTEXT* ctx;
    x64emu_t* emu = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*emu));

    if (!emu)
        return STATUS_NO_MEMORY;
    RtlWow64GetCurrentCpuArea(NULL, (void**)&ctx, NULL);
    emu->context = &box64_context;

    // setup cpu helpers
    for (int i = 0; i < 16; ++i)
        emu->sbiidx[i] = &emu->regs[i];
    emu->sbiidx[4] = &emu->zero;
    emu->x64emu_parity_tab = x86emu_parity_tab;

    reset_fpu(emu);

    NtCurrentTeb()->TlsSlots[WOW64_TLS_EMU] = emu;
    return STATUS_SUCCESS;
}

void WINAPI BTCpuThreadTerm(HANDLE thread, LONG exit_code)
{
    if (RtlIsCurrentThread(thread)) {
#ifndef WOA
        OBJECT_BASIC_INFORMATION access;
        if (NtQueryObject(thread, ObjectBasicInformation, &access, sizeof(access), NULL) ||
            !(access.GrantedAccess & THREAD_TERMINATE))
            return;
#endif
        x64emu_t* emu = NtCurrentTeb()->TlsSlots[WOW64_TLS_EMU];
        NtCurrentTeb()->TlsSlots[WOW64_TLS_EMU] = NULL;
        if (emu) {
            setDebugRegisters(emu, (const uint64_t[8]){0});
            WinFree(emu);
        }
    }
}

void EmitInterruptionImpl(x64emu_t* emu, int code)
{
#ifdef WOA
    if (code == 0x81) {
        uint64_t counter = ReadTSC(emu);
        R_EAX = (uint32_t)counter;
        R_EDX = (uint32_t)(counter >> 32);
        R_RIP += 2;
        return;
    }
#endif
    if (code == 0x2e /* NT syscall */) {
        WOW64_CPURESERVED* cpu = NtCurrentTeb()->TlsSlots[WOW64_TLS_CPURESERVED];
        WOW64_CONTEXT* ctx = (WOW64_CONTEXT*)(cpu + 1);
        int id = R_EAX;
#ifdef WOA
        if (ULongToPtr(R_RIP) != bopcode)
            return;
#else
        BOOL is_unix_call = FALSE;

        if (ULongToPtr(R_RIP) == &unxcode)
            is_unix_call = TRUE;
        else if (ULongToPtr(R_RIP) != &bopcode)
            return;
#endif

        R_RIP = Pop32(emu);
        ctx->Eip = R_RIP;
        ctx->Esp = R_ESP;
        ctx->Ebx = R_EBX;
        ctx->Esi = R_ESI;
        ctx->Edi = R_EDI;
        ctx->Ebp = R_EBP;
        ctx->EFlags = emu->eflags.x64;
        cpu->Flags = 0;

        box_to_fpu(ctx, emu);

#ifdef WOA
        if (wow64_process_pending_work)
            wow64_process_pending_work();
        R_EAX = wow64_system_service(id, ULongToPtr(ctx->Esp + 4));
#else
        if (is_unix_call) {
            uintptr_t handle_low = Pop32(emu);
            uintptr_t handle_high = Pop32(emu);
            unsigned int code = Pop32(emu);
            uintptr_t args = Pop32(emu);

            ctx->Esp = R_ESP;
            R_EAX = __wine_unix_call_dispatcher(handle_low | (handle_high << 32), code, (void*)args);
        } else {
            R_EAX = Wow64SystemServiceEx(id, ULongToPtr(ctx->Esp + 4));
        }
#endif

        fpu_to_box(ctx, emu);

        R_EBX = ctx->Ebx;
        R_ESI = ctx->Esi;
        R_EDI = ctx->Edi;
        R_EBP = ctx->Ebp;
        R_ESP = ctx->Esp;
        R_RIP = ctx->Eip;
        if (cpu->Flags & WOW64_CPURESERVED_FLAG_RESET_STATE) {
            cpu->Flags &= ~WOW64_CPURESERVED_FLAG_RESET_STATE;
            //R_EAX = ctx->Eax; // do not clobber return value
            R_ECX = ctx->Ecx;
            R_EDX = ctx->Edx;
            R_FS = ctx->SegFs & 0xffff;
            emu->segs_offs[_FS] = calculate_fs();
            emu->eflags.x64 = ctx->EFlags;
            RESET_FLAGS(emu);
            load_debug_registers(emu, ctx);
        }
    } else {
        printf_log(LOG_DEBUG, "Unhandled x86 interrupt 0x%02x at %p\n", code, (void*)(uintptr_t)R_RIP);
        RtlRaiseStatus(STATUS_ACCESS_VIOLATION);
    }
}

/* Calls a 2-argument function `Func` setting the parent unwind frame information to the given SP and PC */
static void __attribute__((naked)) SEHFrameTrampoline2Args(void* Arg0, int Arg1, void* Func, uint64_t Sp, uint64_t Pc)
{
    asm(".seh_proc SEHFrameTrampoline2Args\n\t"
        "stp x3, x4, [sp, #-0x10]!\n\t"
        ".seh_pushframe\n\t"
        "stp x29, x30, [sp, #-0x10]!\n\t"
        ".seh_save_fplr_x 16\n\t"
        ".seh_endprologue\n\t"
        "blr x2\n\t"
        "ldp x29, x30, [sp], 0x20\n\t"
        "ret\n\t"
        ".seh_endproc");
}

void EmitInterruption(x64emu_t* emu, int num, void* addr)
{
    CONTEXT* entry_context = NtCurrentTeb()->TlsSlots[WOW64_TLS_ENTRY_CONTEXT];
    SEHFrameTrampoline2Args(emu, num, (void*)EmitInterruptionImpl, entry_context->Sp, entry_context->Pc);
    NtCurrentTeb()->TlsSlots[WOW64_TLS_ENTRY_CONTEXT] = entry_context;
}

NTSTATUS WINAPI LdrDisableThreadCalloutsForDll(HMODULE);

BOOL WINAPI DllMainCRTStartup(HINSTANCE inst, DWORD reason, void* reserved)
{
    if (reason == DLL_PROCESS_ATTACH) LdrDisableThreadCalloutsForDll(inst);
    return TRUE;
}
