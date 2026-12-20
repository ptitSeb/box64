// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <ntstatus.h>
#include <winternl.h>

#include "os.h"
#include "debug.h"
#include "env.h"
#include "wine/compiler.h"
#ifdef WOA
NTSYSAPI ULONG __cdecl DbgPrint(const char*, ...);
#else
#include "wine/debug.h"
#endif

#ifdef BOX64EC
#include "box64ec.h"
#ifndef STATUS_DYNAMIC_CODE_BLOCKED
#define STATUS_DYNAMIC_CODE_BLOCKED ((NTSTATUS)0xc0000604)
#endif
LONG Box64EC_DynamicCodeBlocked;
extern void Box64EC_InternalMapEnter(void);
extern void Box64EC_InternalMapLeave(void);
NTSTATUS WINAPI RtlAddGrowableFunctionTable(void**, PRUNTIME_FUNCTION, DWORD, DWORD, ULONG_PTR, ULONG_PTR);
void WINAPI RtlDeleteGrowableFunctionTable(void*);
#endif

#define HandleToULong(h) ((ULONG)(ULONG_PTR)(h))

NTSTATUS WINAPI NtYieldExecution(void);
NTSTATUS WINAPI NtAllocateVirtualMemoryEx(HANDLE, PVOID*, SIZE_T*, ULONG, ULONG, MEM_EXTENDED_PARAMETER*, ULONG);

int box64_isAddressSpace32 = 0;

enum {
    CPU_FEATURE_VME   = 0x00000005,
    CPU_FEATURE_TSC   = 0x00000002,
    CPU_FEATURE_CMOV  = 0x00000008,
    CPU_FEATURE_PGE   = 0x00000014,
    CPU_FEATURE_PSE   = 0x00000024,
    CPU_FEATURE_MTRR  = 0x00000040,
    CPU_FEATURE_CX8   = 0x00000080,
    CPU_FEATURE_MMX   = 0x00000100,
    CPU_FEATURE_X86   = 0x00000200,
    CPU_FEATURE_PAT   = 0x00000400,
    CPU_FEATURE_FXSR  = 0x00000800,
    CPU_FEATURE_SEP   = 0x00001000,
    CPU_FEATURE_SSE   = 0x00002000,
    CPU_FEATURE_SSSE3 = 0x00008000,
    CPU_FEATURE_SSE2  = 0x00010000,
    CPU_FEATURE_SSE3  = 0x00080000,
    CPU_FEATURE_CX128 = 0x00100000,
    CPU_FEATURE_PAE   = 0x00200000,
    CPU_FEATURE_DAZ   = 0x00400000,
    CPU_FEATURE_XSAVE = 0x00800000,
    CPU_FEATURE_SSE41 = 0x01000000,
    CPU_FEATURE_SSE42 = 0x02000000,
    CPU_FEATURE_RDFS  = 0x10000000,
    CPU_FEATURE_NX    = 0x20000000,
    CPU_FEATURE_AVX   = 0x40000000,
    CPU_FEATURE_AVX2  = 0x80000000u,
};

static ULONG wine_processor_feature_bits(void)
{
    ULONG features = CPU_FEATURE_VME | CPU_FEATURE_TSC | CPU_FEATURE_CMOV |
                     CPU_FEATURE_PGE | CPU_FEATURE_PSE | CPU_FEATURE_MTRR |
                     CPU_FEATURE_CX8 | CPU_FEATURE_MMX | CPU_FEATURE_X86 |
                     CPU_FEATURE_PAT | CPU_FEATURE_FXSR | CPU_FEATURE_SEP |
                     CPU_FEATURE_SSE | CPU_FEATURE_SSSE3 |
                     CPU_FEATURE_SSE2 | CPU_FEATURE_SSE3 | CPU_FEATURE_CX128 |
                     CPU_FEATURE_PAE | CPU_FEATURE_DAZ | CPU_FEATURE_SSE41 |
                     CPU_FEATURE_RDFS | CPU_FEATURE_NX;

    if (BOX64ENV(sse42))
        features |= CPU_FEATURE_SSE42;
    if (BOX64ENV(avx))
        features |= CPU_FEATURE_XSAVE | CPU_FEATURE_AVX;
    if (BOX64ENV(avx) == 2)
        features |= CPU_FEATURE_AVX2;
    return features;
}

BOOLEAN Box64WineIsProcessorFeaturePresent(UINT feature)
{
    static const ULONGLONG features =
        (1ull << PF_COMPARE_EXCHANGE_DOUBLE) |
        (1ull << PF_MMX_INSTRUCTIONS_AVAILABLE) |
        (1ull << PF_XMMI_INSTRUCTIONS_AVAILABLE) |
        (1ull << PF_RDTSC_INSTRUCTION_AVAILABLE) |
        (1ull << PF_PAE_ENABLED) |
        (1ull << PF_XMMI64_INSTRUCTIONS_AVAILABLE) |
        (1ull << PF_SSE_DAZ_MODE_AVAILABLE) |
        (1ull << PF_NX_ENABLED) |
        (1ull << PF_SSE3_INSTRUCTIONS_AVAILABLE) |
        (1ull << PF_COMPARE_EXCHANGE128) |
        (1ull << PF_RDWRFSGSBASE_AVAILABLE) |
        (1ull << PF_FASTFAIL_AVAILABLE) |
        (1ull << PF_RDTSCP_INSTRUCTION_AVAILABLE) |
        (1ull << PF_SSSE3_INSTRUCTIONS_AVAILABLE) |
        (1ull << PF_SSE4_1_INSTRUCTIONS_AVAILABLE);

    if (feature == PF_SSE4_2_INSTRUCTIONS_AVAILABLE)
        return BOX64ENV(sse42) != 0;
    if (feature == PF_XSAVE_ENABLED || feature == PF_AVX_INSTRUCTIONS_AVAILABLE)
        return BOX64ENV(avx) != 0;
    if (feature == PF_AVX2_INSTRUCTIONS_AVAILABLE)
        return BOX64ENV(avx) == 2;
    return feature < 64 && (features & (1ull << feature));
}

void Box64WineUpdateProcessorInformation(SYSTEM_CPU_INFORMATION* info,
                                         USHORT architecture)
{
    if (!info)
        return;
    info->ProcessorArchitecture = architecture;
    if (BOX64ENV(cputype)) {
        info->ProcessorLevel = 23;
        info->ProcessorRevision = 0x710c;
    } else {
        info->ProcessorLevel = 6;
        info->ProcessorRevision = 0x4601;
    }
    info->ProcessorFeatureBits = wine_processor_feature_bits();
}

int GetTID(void)
{
    return HandleToULong(((HANDLE*)NtCurrentTeb())[9]);
}

int SchedYield(void)
{
    return (NtYieldExecution() != STATUS_NO_YIELD_PERFORMED);
}

int IsBridgeSignature(char s, char c)
{
    return FALSE;
}

void* GetSeg43Base(void* emu)
{
    return NULL;
}

void* GetSegmentBase(void* emu, uint32_t desc)
{
    printf_log(LOG_NONE, "GetSegmentBase does not apply to Wine dlls\n");
    return NULL;
}

void* EmuFork(void* emu, int forktype) { return NULL; }


void EmuX64Syscall(void* emu)
{
#ifdef BOX64EC
    extern void Box64EC_EmulateSyscall(void* emu);
    Box64EC_EmulateSyscall(emu);
#else
    printf_log(LOG_NONE, "EmuX64Syscall NYI\n");
#endif
}

void EmuX64Syscall_linux(void* emu)
{
    printf_log(LOG_NONE, "EmuX64Syscall_linux NYI\n");
}

void EmuX86Syscall(void* emu)
{
    printf_log(LOG_NONE, "EmuX86Syscall NYI\n");
}

const char* GetBridgeName(void* p)
{
    return NULL;
}

const char* GetNativeName(void* p, int lib)
{
    return NULL;
}

void* GetNativeFnc(uintptr_t fnc)
{
    return NULL;
}

void PersonalityAddrLimit32Bit(void)
{
}

int IsAddrElfOrFileMapped(uintptr_t addr)
{
    return 0;
}


int IsNativeCall(uintptr_t addr, int is32bits, uintptr_t* calladdress, uint16_t* retn)
{
    return 0;
}


ULONG_PTR default_zero_bits32 = 0x7fffffff;

static uint32_t prot_unix_to_win32(uint32_t unx)
{
    if ((unx & (PROT_READ | PROT_WRITE | PROT_EXEC)) == (PROT_READ | PROT_WRITE | PROT_EXEC))
        return PAGE_EXECUTE_READWRITE;
    if ((unx & (PROT_READ | PROT_EXEC)) == (PROT_READ | PROT_EXEC))
        return PAGE_EXECUTE_READ;
    if ((unx & PROT_EXEC) == PROT_EXEC)
        return PAGE_EXECUTE_READ;
    if ((unx & (PROT_READ | PROT_WRITE)) == (PROT_READ | PROT_WRITE))
        return PAGE_READWRITE;
    if ((unx & PROT_READ) == PROT_READ)
        return PAGE_READONLY;
    return 0;
}

int mprotect(void* addr, size_t len, int prot)
{
    NTSTATUS ntstatus;
    ULONG old_prot;
    SIZE_T allocsize = len;
#ifdef BOX64EC
    Box64EC_InternalMapEnter();
#endif
    ntstatus = NtProtectVirtualMemory(NtCurrentProcess(), &addr, &allocsize, prot_unix_to_win32(prot), &old_prot);
#ifdef BOX64EC
    Box64EC_InternalMapLeave();
#endif
    if (ntstatus != STATUS_SUCCESS) {
        return -1;
    }
    return 0;
}

void* mmap(void* addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    NTSTATUS ntstatus;
    SIZE_T sz = length;
    ULONG_PTR limit;
    void* ret = NULL;

    if (addr != NULL) {
        return MAP_FAILED;
    }
    if (fd && fd != -1) {
        return MAP_FAILED;
    }
    if (offset) {
        return MAP_FAILED;
    }

    if (flags & MAP_32BIT)
        limit = default_zero_bits32;
    else
        limit = 0;

#ifdef BOX64EC
    Box64EC_InternalMapEnter();
#endif
    ntstatus = NtAllocateVirtualMemory(NtCurrentProcess(), &ret, limit, &sz, MEM_COMMIT | MEM_RESERVE, prot_unix_to_win32(prot));
#ifdef BOX64EC
    Box64EC_InternalMapLeave();
#endif
    if (ntstatus != STATUS_SUCCESS)
        return MAP_FAILED;
    return ret;
}

#ifdef BOX64EC
void* InternalMmapDynarec(size_t length)
{
    // Dynarec blocks are ARM64EC code, so the chunk is allocated as EC code
    SIZE_T sz = length;
    void* ret = NULL;
    NTSTATUS ntstatus;
    MEM_EXTENDED_PARAMETER param = { 0 };

    if (Box64EC_IsDynamicCodeBlocked())
        return MAP_FAILED;
    param.Type = MemExtendedParameterAttributeFlags;
    param.ULong64 = MEM_EXTENDED_PARAMETER_EC_CODE;
    Box64EC_InternalMapEnter();
    ntstatus = NtAllocateVirtualMemoryEx(NtCurrentProcess(), &ret, &sz, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE, &param, 1);
    Box64EC_InternalMapLeave();
    if (ntstatus == STATUS_DYNAMIC_CODE_BLOCKED)
        __atomic_store_n(&Box64EC_DynamicCodeBlocked, 1, __ATOMIC_RELAXED);
    if (ntstatus != STATUS_SUCCESS)
        return MAP_FAILED;
    return ret;
}

int RegisterDynarecUnwind(void* code, size_t code_size, box64ec_dynarec_unwind_t* unwind, void** table)
{
    // Phantom parent prolog matching arm64_prolog_ec.S's 160-byte frame
    static const uint8_t codes[] = {
        0xe5, 0xe1,
        0xd9, 0x90, 0xd9, 0x0e, 0xd8, 0x8c, 0xd8, 0x0a,
        0xe7, 0x17, 0x09, 0xd2, 0x08, 0xc9, 0x86, 0xc8, 0x84,
        0xc8, 0x02, 0x52, 0x0a, 0xe4, 0xe3, 0xe3, 0xe3, 0xe3,
    };
    const size_t max_function_size = ((1u << 18) - 1u) * 4u;
    uintptr_t code_addr = (uintptr_t)code;
    unsigned count = (unsigned)((code_size + max_function_size - 1) / max_function_size);
    NTSTATUS status;

    if ((code_size & 3) || !count || count > BOX64EC_DYNAREC_UNWIND_ENTRIES ||
        (uintptr_t)&unwind->info[count - 1] < code_addr ||
        (uintptr_t)&unwind->info[count - 1] - code_addr > UINT32_MAX)
        return 0;

    memset(unwind, 0, sizeof(*unwind));
    for (unsigned i = 0; i < count; ++i) {
        ARM64_RUNTIME_FUNCTION* function = (ARM64_RUNTIME_FUNCTION*)&unwind->functions[i];
        size_t offset = i * max_function_size;
        size_t length = code_size - offset;
        if (length > max_function_size)
            length = max_function_size;
        function->BeginAddress = (uint32_t)offset;
        function->UnwindData = (uint32_t)((uintptr_t)&unwind->info[i] - code_addr);
        unwind->info[i][0] = (uint32_t)(length / 4) | (7u << 27);
        memcpy(&unwind->info[i][1], codes, sizeof(codes));
    }

    status = RtlAddGrowableFunctionTable(table, (PRUNTIME_FUNCTION)unwind->functions, count, count, code_addr, code_addr + code_size);
    return status == STATUS_SUCCESS;
}

void UnregisterDynarecUnwind(void* table)
{
    if (table)
        RtlDeleteGrowableFunctionTable(table);
}
#endif

int munmap(void* addr, size_t length)
{
    (void)length;
    SIZE_T zero_size = 0;
    int ret = 0;
#ifdef BOX64EC
    Box64EC_InternalMapEnter();
#endif
    if (NtFreeVirtualMemory(NtCurrentProcess(), &addr, &zero_size, MEM_RELEASE))
        ret = -1;
#ifdef BOX64EC
    Box64EC_InternalMapLeave();
#endif
    return ret;
}

void* InternalMmap(void* addr, unsigned long length, int prot, int flags, int fd, ssize_t offset)
{
#ifdef WOW64
    // Keep translated code and jump tables out of the 32-bit guest address space.
    // Hangover already enforces this 4 GiB minimum, but code here is harmless for it anyway.
    if (!addr && flags == (MAP_ANONYMOUS | MAP_PRIVATE) && fd == -1 && !offset) {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        MEM_ADDRESS_REQUIREMENTS range = {
            .LowestStartingAddress = (void*)0x100000000ULL,
            .HighestEndingAddress = info.lpMaximumApplicationAddress,
        };
        MEM_EXTENDED_PARAMETER param = { .Type = MemExtendedParameterAddressRequirements, .Pointer = &range };
        SIZE_T size = length;
        void* base = NULL;
        if (NT_SUCCESS(NtAllocateVirtualMemoryEx(NtCurrentProcess(), &base, &size, MEM_COMMIT | MEM_RESERVE, prot_unix_to_win32(prot), &param, 1)))
            return base;
    }
#endif
    return mmap(addr, length, prot, flags, fd, offset);
}

int InternalMunmap(void* addr, unsigned long length)
{
    return munmap(addr, length);
}

void* WinMalloc(size_t size)
{
    void* ret;
    ret = RtlAllocateHeap(GetProcessHeap(), 0, size);
    return ret;
}

void* WinRealloc(void* ptr, size_t size)
{
    void* ret;
    if (!ptr)
        return WinMalloc(size);
    ret = RtlReAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, ptr, size);
    return ret;
}

void* WinCalloc(size_t nmemb, size_t size)
{
    void* ret;
    ret = RtlAllocateHeap(GetProcessHeap(), HEAP_ZERO_MEMORY, nmemb * size);
    return ret;
}

void WinFree(void* ptr)
{
    RtlFreeHeap(GetProcessHeap(), 0, ptr);
}

void free(void* ptr)
{
    RtlFreeHeap(GetProcessHeap(), 0, ptr);
}

void PrintfFtrace(int prefix, const char* fmt, ...)
{
    char buf[1024];
    size_t off = 0;

    if (prefix) {
        const char* pfx = prefix > 1 ? "[\033[31mBOX64\033[0m] " : "[BOX64] ";
        off = strlen(pfx);
        memcpy(buf, pfx, off);
    }
    va_list args;
    va_start(args, fmt);
    int n = _vsnprintf(buf + off, sizeof(buf) - 1 - off, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(buf) - 1 - off)
        buf[sizeof(buf) - 1] = '\0';
    else
        buf[off + (size_t)n] = '\0';
#ifdef WOA
    DbgPrint("%s", buf);
#else
    __wine_dbg_output(buf);
#endif
}

void* GetEnv(const char* name)
{
    static char buf[1024] = { 0 };
    DWORD len = GetEnvironmentVariableA(name, buf, sizeof(buf));
    return (len > 0 && len < sizeof(buf)) ? buf : NULL;
}

int FileExist(const char* filename, int flags)
{
    DWORD attrs = GetFileAttributesA(filename);
    if (attrs == INVALID_FILE_ATTRIBUTES) return 0;
    if (flags == -1) return 1;

    if (flags & IS_FILE) {
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) || (attrs & FILE_ATTRIBUTE_DEVICE) || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return 0;
        }
    } else {
        if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
            return 0;
    }

    if (flags & IS_EXECUTABLE) {
        printf_log(LOG_NONE, "Warning: Executable check not implemented for Windows\n");
    }

    return 1;
}

int MakeDir(const char* folder)
{
    // TODO
    return 0;
}

size_t FileSize(const char* filename)
{
    // TODO
    return 0;
}
