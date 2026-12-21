// SPDX-License-Identifier: MIT
/*
 * Native context continuation for Box64EC.
 *
 * Exported NtContinue converts through ARM64EC_NT_CONTEXT and drops EC-disallowed
 * host regs. Resume from the emulator stack needs a native ARM64_NT_CONTEXT
 * continue via the Windows syscall stub or __wine_syscall_dispatcher.
 */
#include <string.h>
#include <stddef.h>
#include <windows.h>
#include <ntstatus.h>
#include <winternl.h>
#include <winnt.h>

#include "box64ec.h"
#include "box64ec_syscalls.h"
#include "debug.h"
#include "wine/compiler.h"

NTSYSAPI void* WINAPI RtlImageDirectoryEntryToData(HMODULE, BOOLEAN, USHORT, ULONG*);

#ifdef WOA
NTSTATUS WINAPI NtAllocateVirtualMemoryEx(HANDLE, PVOID*, SIZE_T*, ULONG, ULONG, MEM_EXTENDED_PARAMETER*, ULONG);
NTSYSAPI NTSTATUS WINAPI NtFlushInstructionCache(HANDLE process, const void* address, SIZE_T size);
void* Box64EC_NtContinueStub;
static const uintptr_t* syscall_entries;
static uint32_t syscall_count;
#else
void* Box64EC_WineSyscallDispatcher;
uint64_t Box64EC_NtContinueSyscallId = 0x43;
#endif
uintptr_t Box64EC_KiUserExceptionDispatcher;

extern NTSTATUS Box64EC_NtContinueNative(ARM64_NT_CONTEXT* ctx, BOOLEAN alert);

/* mingw may lack these ARM64EC image metadata definitions. */
typedef struct {
    ULONG Version;
    ULONG CodeMap;
    ULONG CodeMapCount;
    ULONG CodeRangesToEntryPoints;
    ULONG RedirectionMetadata;
    ULONG __os_arm64x_dispatch_call_no_redirect;
    ULONG __os_arm64x_dispatch_ret;
    ULONG __os_arm64x_dispatch_call;
    ULONG __os_arm64x_dispatch_icall;
    ULONG __os_arm64x_dispatch_icall_cfg;
    ULONG AlternateEntryPoint;
    ULONG AuxiliaryIAT;
    ULONG CodeRangesToEntryPointsCount;
    ULONG RedirectionMetadataCount;
} BOX64EC_IMAGE_ARM64EC_METADATA;

typedef struct {
    ULONG Source;
    ULONG Destination;
} BOX64EC_IMAGE_ARM64EC_REDIRECTION_ENTRY;

/* The native ARM64EC code an x64 entry point of ntdll redirects to, the address itself if none */
static uintptr_t ntdll_native_entry(HMODULE ntdll, uintptr_t address)
{
    uintptr_t base = (uintptr_t)ntdll;
    ULONG size = 0, i;
    IMAGE_LOAD_CONFIG_DIRECTORY64* lc;
    BOX64EC_IMAGE_ARM64EC_METADATA* meta;
    BOX64EC_IMAGE_ARM64EC_REDIRECTION_ENTRY* tab;

    lc = (IMAGE_LOAD_CONFIG_DIRECTORY64*)RtlImageDirectoryEntryToData(
        ntdll, TRUE, IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG, &size);
    if (!lc || !lc->CHPEMetadataPointer)
        return address;
    meta = (BOX64EC_IMAGE_ARM64EC_METADATA*)(uintptr_t)lc->CHPEMetadataPointer;
    if (!meta->RedirectionMetadata)
        return address;
    tab = (BOX64EC_IMAGE_ARM64EC_REDIRECTION_ENTRY*)(base + meta->RedirectionMetadata);
    for (i = 0; i < meta->RedirectionMetadataCount; ++i)
        if (base + tab[i].Source == address)
            return base + tab[i].Destination;
    return address;
}

static uintptr_t resolve_ki_user_exception_dispatcher(HMODULE ntdll)
{
    uintptr_t ffs = (uintptr_t)RtlFindExportedRoutineByName(ntdll, "KiUserExceptionDispatcher");

    return ffs ? ntdll_native_entry(ntdll, ffs) : 0;
}

#ifdef WOA
static NTSTATUS create_native_continue_stub(uint32_t index)
{
    void* code = NULL;
    SIZE_T size = 2 * sizeof(uint32_t);
    ULONG old;
    // A suspension can interrupt the stub before the SVC.
    // Windows must resume it as native code even after InSimulation has been cleared.
    MEM_EXTENDED_PARAMETER param = { 0 };
    param.Type = MemExtendedParameterAttributeFlags;
    param.ULong64 = MEM_EXTENDED_PARAMETER_EC_CODE;
    NTSTATUS status = NtAllocateVirtualMemoryEx(NtCurrentProcess(), &code, &size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE, &param, 1);
    if (status)
        return status;

    uint32_t instructions[] = {0xd4000001u | (index << 5), 0xd65f03c0u};
    memcpy(code, instructions, sizeof(instructions));
    status = NtProtectVirtualMemory(NtCurrentProcess(), &code, &size, PAGE_EXECUTE_READ, &old);
    if (!status)
        status = NtFlushInstructionCache(NtCurrentProcess(), code, sizeof(instructions));
    if (status) {
        size = 0;
        NtFreeVirtualMemory(NtCurrentProcess(), &code, &size, MEM_RELEASE);
        return status;
    }
    Box64EC_NtContinueStub = code;
    return STATUS_SUCCESS;
}

uintptr_t Box64EC_GetSyscallEntry(uint32_t index)
{
    return index < syscall_count ? syscall_entries[index] : 0;
}

static NTSTATUS resolve_native_continue(HMODULE ntdll)
{
    uintptr_t entry = (uintptr_t)RtlFindExportedRoutineByName(ntdll, "NtContinue");
    const uintptr_t* entries = RtlFindExportedRoutineByName(ntdll, "__arm64ec_syscall_ffs");
    const uint32_t* count = RtlFindExportedRoutineByName(ntdll, "__arm64ec_syscall_ffs_size");

    if (!entry || !entries || !count)
        return STATUS_NOT_SUPPORTED;

    syscall_entries = entries;
    syscall_count = *count;
    uintptr_t implementation = ntdll_native_entry(ntdll, entry);
    for (uint32_t index = 0; index < *count && index <= UINT16_MAX; ++index)
        if (entries[index] == implementation)
            return create_native_continue_stub(index);
    return STATUS_NOT_SUPPORTED;
}
#else
extern IMAGE_DOS_HEADER __ImageBase;

/* Wine does not fill the auxiliary IAT, so Box64EC's own calls into ntdll go through the x64 syscall stubs.
 * A game that hooks one of them (Resident Evil 2 hooks NtProtectVirtualMemory) would then get the calls
 * Box64EC makes from inside the JIT. Bind them to the native code, as the Windows loader does. */
static void bind_ntdll_imports(HMODULE ntdll)
{
    uintptr_t self = (uintptr_t)&__ImageBase;
    ULONG size = 0, old;
    IMAGE_IMPORT_DESCRIPTOR* desc = (IMAGE_IMPORT_DESCRIPTOR*)RtlImageDirectoryEntryToData(
        (HMODULE)self, TRUE, IMAGE_DIRECTORY_ENTRY_IMPORT, &size);

    for (; desc && desc->Name; ++desc) {
        uintptr_t* iat = (uintptr_t*)(self + desc->FirstThunk);
        void* address = iat;
        SIZE_T count = 0, length;

        if (strcmp((const char*)(self + desc->Name), "ntdll.dll"))
            continue;
        while (iat[count])
            ++count;
        length = count * sizeof(*iat);
        if (NtProtectVirtualMemory(NtCurrentProcess(), &address, &length, PAGE_READWRITE, &old)) {
            printf_log(LOG_INFO, "box64ec: cannot bind the ntdll imports, a game hooking ntdll may break Box64EC\n");
            continue;
        }
        for (SIZE_T i = 0; i < count; ++i)
            iat[i] = ntdll_native_entry(ntdll, iat[i]);
        NtProtectVirtualMemory(NtCurrentProcess(), &address, &length, old, &old);
    }
}

static int name_is_nt_syscall(const char* name)
{
    if (!name || name[0] != 'N' || name[1] != 't')
        return 0;
    if (strcmp(name, "NtGetTickCount") == 0)
        return 0;
    return 1;
}

static void parse_wine_syscall_numbers(HMODULE ntdll, uintptr_t ntdll_base)
{
    ULONG size = 0;
    IMAGE_EXPORT_DIRECTORY* exports;
    uint32_t* names;
    uint32_t* funcs;
    uint16_t* ords;
    uint32_t i, n = 0;
    /* Stack table: name RVA pairs sorted by function RVA ⇒ syscall id order */
    struct { uint32_t rva; const char* name; } table[0x200];

    exports = (IMAGE_EXPORT_DIRECTORY*)RtlImageDirectoryEntryToData(
        ntdll, TRUE, IMAGE_DIRECTORY_ENTRY_EXPORT, &size);
    if (!exports)
        return;

    names = (uint32_t*)(ntdll_base + exports->AddressOfNames);
    funcs = (uint32_t*)(ntdll_base + exports->AddressOfFunctions);
    ords  = (uint16_t*)(ntdll_base + exports->AddressOfNameOrdinals);

    for (i = 0; i < exports->NumberOfNames && n < 0x200; ++i) {
        const char* name = (const char*)(ntdll_base + names[i]);
        if (name_is_nt_syscall(name)) {
            table[n].name = name;
            table[n].rva = funcs[ords[i]];
            ++n;
        }
    }

    /* Insertion sort by RVA */
    for (i = 1; i < n; ++i) {
        uint32_t j = i;
        uint32_t tmp_rva = table[i].rva;
        const char* tmp_name = table[i].name;
        while (j > 0 && table[j - 1].rva > tmp_rva) {
            table[j] = table[j - 1];
            --j;
        }
        table[j].rva = tmp_rva;
        table[j].name = tmp_name;
    }

    for (i = 0; i < n; ++i) {
        if (strcmp(table[i].name, "NtContinue") == 0) {
            Box64EC_NtContinueSyscallId = i;
            printf_log(LOG_DEBUG, "box64ec: NtContinue syscall id=%u\n", i);
            break;
        }
    }
}
#endif

NTSTATUS Box64EC_InitSyscalls(void)
{
    UNICODE_STRING name;
    HMODULE ntdll = NULL;
    NTSTATUS status;

    RtlInitUnicodeString(&name, L"ntdll.dll");
    status = LdrGetDllHandle(NULL, 0, &name, &ntdll);
    if (status || !ntdll) {
        printf_log(LOG_DEBUG, "box64ec: LdrGetDllHandle(ntdll) failed %08x\n", (unsigned)status);
        return status ? status : STATUS_NOT_FOUND;
    }

#ifdef WOA
    status = resolve_native_continue(ntdll);
    if (status)
        return status;
#else
    void** disp = (void**)RtlFindExportedRoutineByName(ntdll, "__wine_syscall_dispatcher");
    if (disp && *disp) {
        Box64EC_WineSyscallDispatcher = *disp;
        printf_log(LOG_DEBUG, "box64ec: WineSyscallDispatcher=%p\n", *disp);
        parse_wine_syscall_numbers(ntdll, (uintptr_t)ntdll);
    } else {
        printf_log(LOG_DEBUG, "box64ec: no __wine_syscall_dispatcher (native SVC fallback)\n");
        Box64EC_WineSyscallDispatcher = NULL;
    }

    bind_ntdll_imports(ntdll);
#endif
    Box64EC_KiUserExceptionDispatcher = resolve_ki_user_exception_dispatcher(ntdll);
    printf_log(LOG_DEBUG, "box64ec: KiUserExceptionDispatcher=%p\n",
               (void*)Box64EC_KiUserExceptionDispatcher);

    return Box64EC_KiUserExceptionDispatcher ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
}

NTSTATUS Box64EC_ContinueNative(ARM64_NT_CONTEXT* ctx, BOOLEAN alert)
{
    if (!ctx)
        return STATUS_INVALID_PARAMETER;
    return Box64EC_NtContinueNative(ctx, alert);
}
