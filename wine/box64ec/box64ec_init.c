// SPDX-License-Identifier: MIT
#define WIN32_NO_STATUS
#include <windows.h>
#undef WIN32_NO_STATUS
#include <ntstatus.h>
#include <string.h>

#include "debug.h"
#include "env.h"
#include "sysinfo.h"
#include "box64context.h"
#include "build_info.h"
#include "custommem.h"
#include "hostext.h"
#include "rbtree.h"
#include "box64ec_private.h"
#include "box64ec_syscalls.h"
#include "wine/compiler.h"

uintptr_t box64_pagesize = 4096;
uint32_t default_fs = 0;
int box64_is32bits = 0;
int box64_unittest_mode = 0;
uint8_t box64_rdtsc_shift = 0;
#ifdef DYNAREC
int box64_rdtsc = 0;
// no unaligned access tracking yet
int is_addr_unaligned(uintptr_t addr) { return 0; }
#endif
int box64_wine = 1;
sysinfo_t box64_sysinfo = {0};
cpu_ext_t cpuext = {0};
unsigned int va_bits = 39;
uint64_t Box64EC_EcCodeBitmapLimit = 1ull << 39;
box64context_t Box64EC_Context;
box64context_t* my_context = &Box64EC_Context;

#ifdef WOA
void WINAPI ProcessTerm(HANDLE process, BOOL is_post, NTSTATUS status)
{
    (void)process;
    (void)is_post;
    (void)status;
}
#endif

NTSTATUS WINAPI ProcessInit(void)
{
    char filename[MAX_PATH];

    LoadEnvVariables();
    init_custommem_helper(&Box64EC_Context);
#ifdef DYNAREC
    Box64EC_Context.db_sizes = rbtree_init("db_sizes");
#endif
    InitializeEnvFiles();

    DWORD length = GetModuleFileNameA(NULL, filename, sizeof(filename));
    if (length && length < sizeof(filename)) {
        const char* profile = strrchr(filename, '\\');
        profile = profile ? profile + 1 : filename;
        ApplyEnvFileEntry(profile);
#ifdef WOA
        Box64EC_ApplyServiceProfile(profile);
#endif
    }

#ifdef DYNAREC
    // x87pc is a scratch register in the EC map
    if (BOX64ENV(dynarec_x87double) == 2) {
        printf_log(LOG_INFO, "BOX64_DYNAREC_X87DOUBLE=2 is not supported on Box64EC yet, turning it off\n");
        SET_BOX64ENV(dynarec_x87double, 1);
    }
    if (BOX64ENV(dynarec_callret) == 3) {
        printf_log(LOG_INFO, "BOX64_DYNAREC_CALLRET=3 (in_used tracking) is not supported on Box64EC, using 2\n");
        SET_BOX64ENV(dynarec_callret, 2);
    }
#endif

    InitializeSystemInfo();
    if (!BOX64ENV(nobanner)) PrintBox64Version(1);
    // as computeRDTSC on Linux: RDTSC reports the slow hardware counter at 2 GHz or more, and CPUID with it
    while ((box64_sysinfo.frequency << box64_rdtsc_shift) < 2000000000 && box64_rdtsc_shift < 31)
        ++box64_rdtsc_shift;
    box64_sysinfo.frequency <<= box64_rdtsc_shift;
#ifdef DYNAREC
    if (!DetectHostCpuFeatures()) {
        printf_log(LOG_INFO, "Minimum CPU requirements not met, disabling DynaRec\n");
        SET_BOX64ENV(dynarec, 0);
    }
    Box64EC_FastCallback = BOX64ENV(dynarec);
#else
    DetectHostCpuFeatures();
#endif

    printf_log(LOG_DEBUG, "Using separate xmm/ymm registers\n");

    NTSTATUS status = Box64EC_InitSyscalls();
    if (status)
        return status;
    UNICODE_STRING name;
    HMODULE ntdll;
    RtlInitUnicodeString(&name, L"ntdll.dll");
    status = LdrGetDllHandle(NULL, 0, &name, &ntdll);
    if (status)
        return status;
    status = Box64EC_TransitionProcessInit(ntdll);
    if (status)
        return status;
    if ((uintptr_t)&va_bits > (1ull << 39))
        va_bits = 48;
    Box64EC_EcCodeBitmapLimit = 1ull << (va_bits < 47 ? va_bits : 47);
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_dyndump);
    // Wine maps the main exe and early modules before loading this module, so NotifyMapViewOfSection never sees them
    PEB* peb = NtCurrentTeb()->ProcessEnvironmentBlock;
    void* main_image = *(void**)((char*)peb + 0x10); // PEB ImageBaseAddress
    Box64EC_SyncImageProtection(main_image);
    Box64EC_RegisterVolatileMetadata(main_image, 1);
    if (peb->Ldr) {
        LIST_ENTRY* head = &peb->Ldr->InMemoryOrderModuleList;
        for (LIST_ENTRY* entry = head->Flink; entry && entry != head; entry = entry->Flink) {
            LDR_DATA_TABLE_ENTRY* mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks);
            if (mod->DllBase && mod->DllBase != main_image) {
                Box64EC_SyncImageProtection(mod->DllBase);
                Box64EC_RegisterVolatileMetadata(mod->DllBase, 1);
            }
        }
    }
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_trace);
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_tls);
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_thread);
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_bridge);
    RtlInitializeCriticalSection(&Box64EC_Context.mutex_lock);
    return STATUS_SUCCESS;
}
