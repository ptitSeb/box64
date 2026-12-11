// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <dlfcn.h>

#include "debug.h"
#include "core.h"
#include "../include/libbox64.h"
#include "env.h"
#include "auxval.h"
#include "box64context.h"
#include "box64stack.h"
#include "callback.h"
#include "bridge.h"
#include "wrapper.h"
#include "custommem.h"
#include "elfloader.h"
#include "hostext.h"
#include "library.h"
#include "librarian.h"
#include "sysinfo.h"
#include "x64emu.h"
#include "x64tls.h"
#include "pathcoll.h"

#ifndef STATICBUILD
void init_guestalloc(void);
#endif

extern char** environ;
extern int box64_quit;
extern const char* box64_guest_name;

void* my_dlopen(x64emu_t* emu, void* filename, int flag);
void* my_dlsym(x64emu_t* emu, void* handle, void* symbol);
int my_dlclose(x64emu_t* emu, void* handle);
char* my_dlerror(x64emu_t* emu);

void py_tramp_fini(void);

static int libbox64_inited = 0;
static int libbox64_finished = 0;
static char libbox64_error_msg[512] = { 0 };
static char* libbox64_guest_name = NULL;

static void libbox64_set_error(const char* msg)
{
    if (!msg)
        msg = "";
    snprintf(libbox64_error_msg, sizeof(libbox64_error_msg), "%s", msg);
}

EXPORT int libbox64_is_init(void)
{
    return libbox64_inited;
}

static const char* libbox64_host_path(void)
{
    static char exe[4096] = { 0 };
    if (!exe[0]) {
        ssize_t l = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
        if (l > 0)
            exe[l] = '\0';
        else
            strcpy(exe, "libbox64");
    }
    return exe;
}

static void libbox64_setup_host_env(void)
{
    int envc = 0;
    while (environ && environ[envc])
        ++envc;
    my_context->argc = 1;
    my_context->argv[0] = box_strdup(libbox64_host_path());
    my_context->envc = envc;
    my_context->envv = (char**)box_calloc(envc + 1, sizeof(char*));
    for (int i = 0; i < envc; ++i)
        my_context->envv[i] = box_strdup(environ[i]);
}

static void libbox64_replace_self_handle(void)
{
    Dl_info info;
    if (dladdr((void*)&libbox64_init, &info) && info.dli_fname) {
        void* self = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD);
        if (!self)
            self = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL);
        if (self)
            my_context->box64lib = self;
    }
}

EXPORT int libbox64_init(void)
{
    if (libbox64_inited)
        return LIBBOX64_OK;
    if (libbox64_finished) {
        libbox64_set_error("the libbox64 runtime cannot be re-initialized after fini");
        return LIBBOX64_ERROR;
    }

    libbox64_error_msg[0] = '\0';

#ifndef STATICBUILD
    init_guestalloc();
#endif
    init_auxval(0, NULL, environ);

    box64_pagesize = sysconf(_SC_PAGESIZE);
    if (!box64_pagesize)
        box64_pagesize = 4096;

    LoadEnvVariables();
    InitializeEnvFiles();
    InitializeSystemInfo();

#ifdef DYNAREC
    if (DetectHostCpuFeatures())
        PrintHostCpuFeatures();
    else {
        printf_log(LOG_INFO, "Minimum CPU requirements not met, disabling DynaRec\n");
        SET_BOX64ENV(dynarec, 0);
    }
#endif
    SetYmmMode();

    box64_quit = 0;
    box64_is32bits = 0;
    box64_hasinterp = 1;
    box64_nolibs = 0;

    libbox64_guest_name = box_strdup("libbox64");
    box64_guest_name = libbox64_guest_name;

    my_context = NewBox64Context(1);
    my_context->no_main_elf = 1;
    my_context->fullpath = box_strdup(libbox64_host_path());
    my_context->box64path = box_strdup(libbox64_host_path());
    my_context->elfcap = 16;
    my_context->elfs = (elfheader_t**)box_calloc(my_context->elfcap, sizeof(elfheader_t*));
    my_context->elfsize = 1;

    libbox64_replace_self_handle();

    addLibPaths(my_context);
    LoadLDPath(my_context);
    ApplyEnvFileEntry(box64_guest_name);

    libbox64_setup_host_env();

    if (CalcStackSize(my_context)) {
        libbox64_set_error("Cannot allocate emulated stack");
        FreeBox64Context(&my_context);
        return LIBBOX64_ERROR;
    }

    x64emu_t* emu = NewX64Emu(my_context, my_context->exit_bridge, (uintptr_t)my_context->stack, my_context->stacksz, 0);
    SetupX64Emu(emu, NULL);
    SetupInitialStack(emu);
    refreshTLSData(emu);
    thread_set_emu(emu);

    my_context->ep = my_context->exit_bridge;

    loadProtectionFromMap();

    // extensions expect the CPython C API in the global scope, preload the wrapper
    {
        void* h = my_dlopen(emu, (void*)"libpython3.so", 0x102 /* RTLD_NOW|RTLD_GLOBAL */);
        if (h)
            printf_log(LOG_DEBUG, "libbox64: wrapped libpython in the global scope\n");
    }

    libbox64_inited = 1;
    return LIBBOX64_OK;
}

EXPORT void libbox64_fini(void)
{
    if (!libbox64_inited)
        return;
    libbox64_inited = 0;
    libbox64_finished = 1;
    endBox64();
    if (!my_context) py_tramp_fini();
}

EXPORT int libbox64_add_library_path(const char* path)
{
    if (!libbox64_inited)
        return LIBBOX64_NOT_INIT;
    if (!path)
        return LIBBOX64_ERROR;
    AddPath(path, &my_context->box64_ld_lib, 1);
    return LIBBOX64_OK;
}

EXPORT void* libbox64_dlopen(const char* path, int flags)
{
    if (!libbox64_inited) {
        libbox64_set_error("libbox64 is not initialized");
        return NULL;
    }
    if (!path) {
        libbox64_set_error("NULL library path");
        return NULL;
    }
    x64emu_t* emu = thread_get_emu();
    void* ret = my_dlopen(emu, (void*)path, flags);
    if (!ret) {
        const char* err = my_dlerror(emu);
        libbox64_set_error(err ? err : "unknown dlopen error");
        printf_log(LOG_INFO, "libbox64_dlopen(\"%s\") failed: %s\n", path, libbox64_error_msg);
        return NULL;
    }
    return ret;
}

EXPORT int libbox64_dlclose(void* handle)
{
    if (!libbox64_inited)
        return LIBBOX64_NOT_INIT;
    x64emu_t* emu = thread_get_emu();
    int ret = my_dlclose(emu, handle);
    if (ret) {
        const char* err = my_dlerror(emu);
        libbox64_set_error(err ? err : "unknown dlclose error");
        return LIBBOX64_ERROR;
    }
    return LIBBOX64_OK;
}

EXPORT void* libbox64_dlsym(void* handle, const char* name)
{
    if (!libbox64_inited) {
        libbox64_set_error("libbox64 is not initialized");
        return NULL;
    }
    if (!name) {
        libbox64_set_error("NULL symbol name");
        return NULL;
    }
    x64emu_t* emu = thread_get_emu();
    void* ret = my_dlsym(emu, handle, (void*)name);
    if (!ret) {
        const char* err = my_dlerror(emu);
        libbox64_set_error(err ? err : "symbol not found");
        return NULL;
    }
    return ret;
}

EXPORT int libbox64_is_guest_address(const void* address)
{
    return libbox64_inited && address && FindElfAddress(my_context, (uintptr_t)address) != NULL;
}

EXPORT void* libbox64_bridge_callback(void* callback, const char* signature)
{
    static const struct {
        const char* signature;
        wrapper_t wrapper;
    } wrappers[] = {
        { "vppp",  vFppp  },
        { "ppLpp", pFpLpp },
    };

    if (!libbox64_inited) {
        libbox64_set_error("libbox64 is not initialized");
        return NULL;
    }
    if (!callback) {
        libbox64_set_error("NULL callback pointer");
        return NULL;
    }
    if (!signature || !*signature) {
        libbox64_set_error("empty callback signature");
        return NULL;
    }

    for (size_t i = 0; i < sizeof(wrappers) / sizeof(wrappers[0]); ++i) {
        if (strcmp(signature, wrappers[i].signature) == 0)
            return (void*)AddCheckBridge(my_context->system, wrappers[i].wrapper, callback, 0, "libbox64_callback");
    }

    libbox64_set_error("unsupported callback signature");
    return NULL;
}

// Exposed for importers that drive the PEP 489 path themselves.
void py_patch_module_def(void* def);

EXPORT void libbox64_patch_module_def(void* def)
{
    if (libbox64_inited) py_patch_module_def(def);
}

EXPORT const char* libbox64_error(void)
{
    return libbox64_error_msg;
}

EXPORT int libbox64_call(void* fnc, const char* fmt, const uint64_t* args, uint64_t* ret, double* dret)
{
    if (!libbox64_inited)
        return LIBBOX64_NOT_INIT;
    if (!fnc) {
        libbox64_set_error("NULL function pointer");
        return LIBBOX64_ERROR;
    }
    if (!fmt || !fmt[0]) {
        libbox64_set_error("empty format string");
        return LIBBOX64_ERROR;
    }
    const char rtype = fmt[0];
    const char* afmt = fmt + 1;
    if (!args && *afmt) {
        libbox64_set_error("NULL argument array for a nonempty signature");
        return LIBBOX64_ERROR;
    }
    if (rtype == 'f' || rtype == 'd') {
        double d = RunFunctionFmtArrayD((uintptr_t)fnc, afmt, args);
        if (rtype == 'f') {
            // the result is in the low 32bits of xmm0
            uint64_t bits;
            float f;
            memcpy(&bits, &d, sizeof(bits));
            memcpy(&f, &bits, sizeof(f));
            d = f;
        }
        if (dret) *dret = d;
        if (ret) {
            uint64_t u = 0;
            if (rtype == 'f') {
                float f = (float)d;
                memcpy(&u, &f, sizeof(f));
            } else {
                memcpy(&u, &d, sizeof(u));
            }
            *ret = u;
        }
    } else {
        uint64_t r = RunFunctionFmtArray((uintptr_t)fnc, afmt, args);
        if (ret) *ret = r;
        if (dret) *dret = 0.;
    }
    return LIBBOX64_OK;
}
