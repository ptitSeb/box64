// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <stdarg.h>

#include "wrappedlibs.h"

#include "debug.h"
#include "wrapper.h"
#include "bridge.h"
#include "librarian/library_private.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "callback.h"
#include "librarian.h"
#include "box64context.h"
#include "emu/x64emu_private.h"
#include "bridge.h"

#define LIBNAME libasound
const char* libasoundName = "libasound.so.2";

#include "generated/wrappedlibasoundtypes.h"

EXPORT uintptr_t my_snd_lib_error = 0;
static void default_error_handler(const char *file, int line, const char *function, int err, const char *fmt, va_list ap)
{
    (void)file; (void)line; (void)function; (void)err;
    vprintf(fmt, ap);
}

static void** native_snd_config = NULL;

#define ADDED_INIT() \
    my_snd_lib_error = AddCheckBridge(my_lib->w.bridge, vFpipipV, default_error_handler, 0, "ASoundCustomErrorHandler"); \
    native_snd_config = dlsym(my_lib->w.lib, "snd_config");

#define ADDED_FINI() \
    my_snd_lib_error = 0;   /* no removing of bridge */ \
    native_snd_config = NULL;

#include "wrappercallback.h"

#define SUPER() \
GO(0)   \
GO(1)   \
GO(2)   \
GO(3)

// snd_async_callback_t
#define GO(A)   \
static uintptr_t my_async_fct_##A = 0;                                          \
static void* my_async_##A(void* handler)                                        \
{                                                                               \
    return (void*)RunFunctionFmt(my_async_fct_##A, "p", handler);         \
}
SUPER()
#undef GO
static void* findAsyncFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_async_fct_##A == (uintptr_t)fct) return my_async_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_async_fct_##A == 0) {my_async_fct_##A = (uintptr_t)fct; return my_async_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound Async callback\n");
    return NULL;
}
// snd_mixer_elem_callback_t
#define GO(A)   \
static uintptr_t my_elem_fct_##A = 0;                                           \
static int my_elem_##A(void* elem, uint32_t mask)                               \
{                                                                               \
    return (int)RunFunctionFmt(my_elem_fct_##A, "pu", elem, mask);        \
}
SUPER()
#undef GO
static void* findElemFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_elem_fct_##A == (uintptr_t)fct) return my_elem_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_elem_fct_##A == 0) {my_elem_fct_##A = (uintptr_t)fct; return my_elem_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound Elem callback\n");
    return NULL;
}
// snd_pcm_hook_func_t
#define GO(A)   \
static uintptr_t my_pcm_hook_fct_##A = 0;                       \
static int my_pcm_hook_##A(void* a)                             \
{                                                               \
    return (int)RunFunctionFmt(my_pcm_hook_fct_##A, "p", a);    \
}
SUPER()
#undef GO
static void* findPCMHookFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_pcm_hook_fct_##A == (uintptr_t)fct) return my_pcm_hook_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_pcm_hook_fct_##A == 0) {my_pcm_hook_fct_##A = (uintptr_t)fct; return my_pcm_hook_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound PCMHook callback\n");
    return NULL;
}
//  snd_mixer_compare_t
#define GO(A)   \
static uintptr_t my_mixer_compare_fct_##A = 0;                       \
static int my_mixer_compare_##A(void* a, void* b)                    \
{                                                               \
    return (int)RunFunctionFmt(my_mixer_compare_fct_##A, "pp", a, b); \
}
SUPER()
#undef GO
static void* findMixerCompareFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_mixer_compare_fct_##A == (uintptr_t)fct) return my_mixer_compare_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_mixer_compare_fct_##A == 0) {my_mixer_compare_fct_##A = (uintptr_t)fct; return my_mixer_compare_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound Mixer Compare callback\n");
    return NULL;
}
//  private_free
#define GO(A)   \
static uintptr_t my_private_free_fct_##A = 0;                       \
static int my_private_free_##A(void* a)                             \
{                                                               \
    return (int)RunFunctionFmt(my_private_free_fct_##A, "p", a);    \
}
SUPER()
#undef GO
static void* findPrivateFreeFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_private_free_fct_##A == (uintptr_t)fct) return my_private_free_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_private_free_fct_##A == 0) {my_private_free_fct_##A = (uintptr_t)fct; return my_private_free_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound PrivateFree callback\n");
    return NULL;
}
//  snd_mixer_event_t
#define GO(A)   \
static uintptr_t my_mixer_event_fct_##A = 0;                                \
static int my_mixer_event_##A(void* a, uint32_t b, void* c, void* d)        \
{                                                                           \
    return (int)RunFunctionFmt(my_mixer_event_fct_##A, "pupp", a, b, c, d); \
}
SUPER()
#undef GO
static void* findMixerEventFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct))  return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_mixer_event_fct_##A == (uintptr_t)fct) return my_mixer_event_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_mixer_event_fct_##A == 0) {my_mixer_event_fct_##A = (uintptr_t)fct; return my_mixer_event_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for Asound MixerEvent callback\n");
    return NULL;
}


EXPORT int my_snd_async_add_handler(x64emu_t *emu, void *handler, int fd, void* callback, void *private_data)
{
    return my->snd_async_add_handler(handler, fd, findAsyncFct(callback), private_data);
}

EXPORT int my_snd_async_add_pcm_handler(x64emu_t *emu, void *handler, void* pcm,  void* callback, void *private_data)
{
    return my->snd_async_add_pcm_handler(handler, pcm, findAsyncFct(callback), private_data);
}

static void* current_error_handler = NULL;
static void dummy_error_handler(const char *file, int line, const char *function, int err, const char *fmt, ...)
{
    (void)function; (void)err;
    va_list ap;

    fprintf(stderr, "Warning: this is a dummy snd_lib error handler\n");
    fprintf(stderr, "Error in file %s on line %i: ", file, line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static void empty_error_handler(const char *file, int line, const char *function, int err, const char *fmt, ...)
{
    (void)file; (void)line; (void)function; (void)err; (void)fmt;
    // do nothing
}

EXPORT int my_snd_lib_error_set_handler(x64emu_t* emu, void* handler)
{
    current_error_handler = handler;
    void *error_handler;
    uint8_t *code = (uint8_t *)handler;
    if (code) {
        if ((code[0] == 0xC3) || ((code[0] == 0xF3) && (code[1] == 0xC3))) {
            error_handler = &empty_error_handler;
        } else {
            error_handler = &dummy_error_handler;
            printf_log(LOG_NONE, "Warning: snd_lib_error_set_handler: using dummy error handler\n");
        }
    } else error_handler = NULL;

    return my->snd_lib_error_set_handler(error_handler);
}

EXPORT void my_snd_mixer_elem_set_callback(x64emu_t* emu, void* handler, void* f)
{
    my->snd_mixer_elem_set_callback(handler, findElemFct(f));
}

EXPORT int my_snd_pcm_hook_add(x64emu_t* emu, void* hook, void* pcm, uint32_t type, void* f, void* data)
{
    return my->snd_pcm_hook_add(hook, pcm, type, findPCMHookFct(f), data);
}

EXPORT int my_snd_mixer_set_compare(x64emu_t* emu, void* mixer, void* f)
{
    return my->snd_mixer_set_compare(mixer, findMixerCompareFct(f));
}

EXPORT int my_snd_mixer_elem_new(x64emu_t* emu, void* elem, uint32_t type, int weight, void* data, void* f)
{
    return my->snd_mixer_elem_new(elem, type, weight, data, findPrivateFreeFct(f));
}

EXPORT void* my_snd_mixer_class_get_event(x64emu_t* emu, void* class)
{
    void* ret = my->snd_mixer_class_get_event(class);
    AddAutomaticBridge(my_lib->w.bridge, iFpupp, ret, 0, "snd_event_t");
    return ret;
}

EXPORT void* my_snd_mixer_class_get_compare(x64emu_t* emu, void* class)
{
    void* ret = my->snd_mixer_class_get_compare(class);
    AddAutomaticBridge(my_lib->w.bridge, iFpp, ret, 0, "snd_mixer_compare_t");
    return ret;
}

EXPORT int my_snd_mixer_class_set_event(x64emu_t* emu, void* class, void* f)
{
    return my->snd_mixer_class_set_event(class, findMixerEventFct(f));
}

EXPORT int my_snd_mixer_class_set_private_free(x64emu_t* emu, void* class, void* f)
{
    return my->snd_mixer_class_set_private_free(class, findPrivateFreeFct(f));
}

EXPORT int my_snd_mixer_class_set_compare(x64emu_t* emu, void* class, void* f)
{
    return my->snd_mixer_class_set_compare(class, findMixerCompareFct(f));
}

void* my_dlopen(x64emu_t* emu, void *filename, int flag);   // defined in wrappedlibdl.c
char* my_dlerror(x64emu_t* emu);
int my_dlclose(x64emu_t* emu, void *handle);
void* my_dlvsym(x64emu_t* emu, void *handle, void *symbol, void *version);
EXPORT void * my_snd_dlopen(x64emu_t* emu, void* name, int mode, void* errbuf, size_t errbuflen)
{
    void* ret = my_dlopen(emu, name, mode);  // Does NULL name (so dlopen libasound) need special treatment?
    if(!ret && errbuf && errbuflen) {
        const char* err = my_dlerror(emu);
        if(err) {
            strncpy(errbuf, err, errbuflen-1);
            ((char *)errbuf)[errbuflen-1] = '\0';
        } else {
            ((char *)errbuf)[0] = '\0';
        }
    }
    return ret;
}
EXPORT int my_snd_dlclose(x64emu_t* emu, void* handle)
{
    return my_dlclose(emu, handle);
}
EXPORT void* my_snd_dlsym(x64emu_t* emu, void* handle, void* name, void* version)
{
    return my_dlvsym(emu, handle, name, version);
}

// snd_config is a global that snd_config_update* changes; programs often use a R_X86_64_COPY of it
static void updateGlobalSndConfig()
{
    if(!native_snd_config)
        return;
    uintptr_t globoffs, globend;
    if(GetGlobalNoWeakSymbolStartEnd(my_context->maplib, "snd_config", &globoffs, &globend, -1, NULL, 0, NULL) && (globend-globoffs)==sizeof(void*) && (void**)globoffs!=native_snd_config)
        *(void**)globoffs = *native_snd_config;
}

EXPORT int my_snd_config_update(x64emu_t* emu)
{
    int ret = my->snd_config_update();
    updateGlobalSndConfig();
    return ret;
}
EXPORT int my_snd_config_update_free_global(x64emu_t* emu)
{
    int ret = my->snd_config_update_free_global();
    updateGlobalSndConfig();
    return ret;
}

#include "wrappedlib_init.h"
