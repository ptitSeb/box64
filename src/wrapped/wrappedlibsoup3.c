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
#include "myalign.h"

const char* libsoup3Name = "libsoup-3.0.so.0";
#define ALTNAME "libsoup-3.0.so"

#define LIBNAME libsoup3

typedef size_t (*LFv_t)(void);
typedef void* (*pFLpA_t)(size_t, void*, va_list);

static pFLpA_t my_g_object_new_valist_ptr = NULL;

#define ADDED_FUNCTIONS()                       \
    GO(soup_session_get_type, LFv_t)            \
    GO(soup_server_get_type, LFv_t)             \
    GO(soup_auth_domain_basic_get_type, LFv_t)  \
    GO(soup_auth_domain_digest_get_type, LFv_t)

#include "wrappedlibsoup3types.h"

#include "wrappercallback.h"

extern void* findGAsyncReadyCallbackFct(void* fct);

#define SUPER() \
GO(0)   \
GO(1)   \
GO(2)   \
GO(3)   \
GO(4)   \
GO(5)   \
GO(6)   \
GO(7)

// GDestroyNotify
#define GO(A)                                                           \
static uintptr_t my_GDestroyNotify_fct_##A = 0;                         \
static void my_GDestroyNotify_##A(void* data)                           \
{                                                                       \
    RunFunctionFmt(my_GDestroyNotify_fct_##A, "p", data);               \
}
SUPER()
#undef GO
static void* findGDestroyNotifyFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_GDestroyNotify_fct_##A == (uintptr_t)fct) return my_GDestroyNotify_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_GDestroyNotify_fct_##A == 0) { my_GDestroyNotify_fct_##A = (uintptr_t)fct; return my_GDestroyNotify_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 GDestroyNotify callback\n");
    return NULL;
}

// GCallback (generic up to 10 args)
#define GO(A)                                                                                       \
static uintptr_t my_GCallback_fct_##A = 0;                                                          \
static void* my_GCallback_##A(void* a, void* b, void* c, void* d, void* e, void* f, void* g, void* h, void* i, void* j) \
{                                                                                                   \
    return (void*)RunFunctionFmt(my_GCallback_fct_##A, "pppppppppp", a, b, c, d, e, f, g, h, i, j); \
}
SUPER()
#undef GO
static void* findGCallbackFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_GCallback_fct_##A == (uintptr_t)fct) return my_GCallback_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_GCallback_fct_##A == 0) { my_GCallback_fct_##A = (uintptr_t)fct; return my_GCallback_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 GCallback callback\n");
    return NULL;
}

// SoupMessageHeadersForeachFunc: void (*)(const char *name, const char *value, gpointer user_data)
#define GO(A)                                                                           \
static uintptr_t my_SoupMessageHeadersForeachFunc_fct_##A = 0;                         \
static void my_SoupMessageHeadersForeachFunc_##A(void* name, void* value, void* data)   \
{                                                                                       \
    RunFunctionFmt(my_SoupMessageHeadersForeachFunc_fct_##A, "ppp", name, value, data); \
}
SUPER()
#undef GO
static void* findSoupMessageHeadersForeachFuncFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupMessageHeadersForeachFunc_fct_##A == (uintptr_t)fct) return my_SoupMessageHeadersForeachFunc_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupMessageHeadersForeachFunc_fct_##A == 0) { my_SoupMessageHeadersForeachFunc_fct_##A = (uintptr_t)fct; return my_SoupMessageHeadersForeachFunc_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupMessageHeadersForeachFunc callback\n");
    return NULL;
}

// SoupLoggerPrinter: void (*)(SoupLogger*, SoupLoggerLogLevel, char, const char*, gpointer)
#define GO(A)                                                                                   \
static uintptr_t my_SoupLoggerPrinter_fct_##A = 0;                                              \
static void my_SoupLoggerPrinter_##A(void* logger, int level, char dir, void* data, void* u)    \
{                                                                                               \
    RunFunctionFmt(my_SoupLoggerPrinter_fct_##A, "picpp", logger, level, dir, data, u);         \
}
SUPER()
#undef GO
static void* findSoupLoggerPrinterFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupLoggerPrinter_fct_##A == (uintptr_t)fct) return my_SoupLoggerPrinter_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupLoggerPrinter_fct_##A == 0) { my_SoupLoggerPrinter_fct_##A = (uintptr_t)fct; return my_SoupLoggerPrinter_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupLoggerPrinter callback\n");
    return NULL;
}

// SoupLoggerFilter / SoupAuthDomainFilter: gboolean (*)(void*, SoupMessage/SoupServerMessage*, gpointer)
#define GO(A)                                                                       \
static uintptr_t my_SoupMsgFilter_fct_##A = 0;                                      \
static int my_SoupMsgFilter_##A(void* obj, void* msg, void* data)                   \
{                                                                                   \
    return (int)RunFunctionFmt(my_SoupMsgFilter_fct_##A, "ppp", obj, msg, data);    \
}
SUPER()
#undef GO
static void* findSoupMsgFilterFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupMsgFilter_fct_##A == (uintptr_t)fct) return my_SoupMsgFilter_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupMsgFilter_fct_##A == 0) { my_SoupMsgFilter_fct_##A = (uintptr_t)fct; return my_SoupMsgFilter_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupMsgFilter callback\n");
    return NULL;
}

// SoupAuthDomainGenericAuthCallback: gboolean (*)(SoupAuthDomain*, SoupServerMessage*, const char*, gpointer)
#define GO(A)                                                                                       \
static uintptr_t my_SoupAuthDomainGeneric_fct_##A = 0;                                              \
static int my_SoupAuthDomainGeneric_##A(void* domain, void* msg, void* user, void* data)            \
{                                                                                                   \
    return (int)RunFunctionFmt(my_SoupAuthDomainGeneric_fct_##A, "pppp", domain, msg, user, data);  \
}
SUPER()
#undef GO
static void* findSoupAuthDomainGenericFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupAuthDomainGeneric_fct_##A == (uintptr_t)fct) return my_SoupAuthDomainGeneric_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupAuthDomainGeneric_fct_##A == 0) { my_SoupAuthDomainGeneric_fct_##A = (uintptr_t)fct; return my_SoupAuthDomainGeneric_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupAuthDomainGenericAuthCallback callback\n");
    return NULL;
}

// SoupAuthDomainBasicAuthCallback: gboolean (*)(SoupAuthDomain*, SoupServerMessage*, const char*, const char*, gpointer)
#define GO(A)                                                                                           \
static uintptr_t my_SoupAuthDomainBasic_fct_##A = 0;                                                    \
static int my_SoupAuthDomainBasic_##A(void* domain, void* msg, void* user, void* pass, void* data)      \
{                                                                                                       \
    return (int)RunFunctionFmt(my_SoupAuthDomainBasic_fct_##A, "ppppp", domain, msg, user, pass, data); \
}
SUPER()
#undef GO
static void* findSoupAuthDomainBasicFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupAuthDomainBasic_fct_##A == (uintptr_t)fct) return my_SoupAuthDomainBasic_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupAuthDomainBasic_fct_##A == 0) { my_SoupAuthDomainBasic_fct_##A = (uintptr_t)fct; return my_SoupAuthDomainBasic_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupAuthDomainBasicAuthCallback callback\n");
    return NULL;
}

// SoupAuthDomainDigestAuthCallback: char* (*)(SoupAuthDomain*, SoupServerMessage*, const char*, gpointer)
#define GO(A)                                                                                       \
static uintptr_t my_SoupAuthDomainDigest_fct_##A = 0;                                               \
static void* my_SoupAuthDomainDigest_##A(void* domain, void* msg, void* user, void* data)           \
{                                                                                                   \
    return (void*)RunFunctionFmt(my_SoupAuthDomainDigest_fct_##A, "pppp", domain, msg, user, data); \
}
SUPER()
#undef GO
static void* findSoupAuthDomainDigestFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupAuthDomainDigest_fct_##A == (uintptr_t)fct) return my_SoupAuthDomainDigest_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupAuthDomainDigest_fct_##A == 0) { my_SoupAuthDomainDigest_fct_##A = (uintptr_t)fct; return my_SoupAuthDomainDigest_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupAuthDomainDigestAuthCallback callback\n");
    return NULL;
}

// SoupServerCallback / SoupServerWebsocketCallback: void (*)(SoupServer*, SoupServerMessage*, const char*, void*, gpointer)
#define GO(A)                                                                                       \
static uintptr_t my_SoupServerCallback_fct_##A = 0;                                                 \
static void my_SoupServerCallback_##A(void* server, void* msg, void* path, void* arg4, void* data)  \
{                                                                                                   \
    RunFunctionFmt(my_SoupServerCallback_fct_##A, "ppppp", server, msg, path, arg4, data);          \
}
SUPER()
#undef GO
static void* findSoupServerCallbackFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_SoupServerCallback_fct_##A == (uintptr_t)fct) return my_SoupServerCallback_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_SoupServerCallback_fct_##A == 0) { my_SoupServerCallback_fct_##A = (uintptr_t)fct; return my_SoupServerCallback_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for libsoup3 SoupServerCallback callback\n");
    return NULL;
}

#undef SUPER

EXPORT void my_soup_auth_domain_set_filter(x64emu_t* emu, void* domain, void* filter, void* data, void* dnotify)
{
    (void)emu;
    my->soup_auth_domain_set_filter(domain, findSoupMsgFilterFct(filter), data, findGDestroyNotifyFct(dnotify));
}

EXPORT void my_soup_auth_domain_set_generic_auth_callback(x64emu_t* emu, void* domain, void* cb, void* data, void* dnotify)
{
    (void)emu;
    my->soup_auth_domain_set_generic_auth_callback(domain, findSoupAuthDomainGenericFct(cb), data, findGDestroyNotifyFct(dnotify));
}

EXPORT void my_soup_auth_domain_basic_set_auth_callback(x64emu_t* emu, void* domain, void* cb, void* data, void* dnotify)
{
    (void)emu;
    my->soup_auth_domain_basic_set_auth_callback(domain, findSoupAuthDomainBasicFct(cb), data, findGDestroyNotifyFct(dnotify));
}

EXPORT void my_soup_auth_domain_digest_set_auth_callback(x64emu_t* emu, void* domain, void* cb, void* data, void* dnotify)
{
    (void)emu;
    my->soup_auth_domain_digest_set_auth_callback(domain, findSoupAuthDomainDigestFct(cb), data, findGDestroyNotifyFct(dnotify));
}

EXPORT void my_soup_logger_set_printer(x64emu_t* emu, void* logger, void* printer, void* data, void* destroy)
{
    (void)emu;
    my->soup_logger_set_printer(logger, findSoupLoggerPrinterFct(printer), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_soup_logger_set_request_filter(x64emu_t* emu, void* logger, void* filter, void* data, void* destroy)
{
    (void)emu;
    my->soup_logger_set_request_filter(logger, findSoupMsgFilterFct(filter), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_soup_logger_set_response_filter(x64emu_t* emu, void* logger, void* filter, void* data, void* destroy)
{
    (void)emu;
    my->soup_logger_set_response_filter(logger, findSoupMsgFilterFct(filter), data, findGDestroyNotifyFct(destroy));
}

EXPORT uint32_t my_soup_message_add_header_handler(x64emu_t* emu, void* msg, void* signal, void* header, void* cb, void* data)
{
    (void)emu;
    return my->soup_message_add_header_handler(msg, signal, header, findGCallbackFct(cb), data);
}

EXPORT uint32_t my_soup_message_add_status_code_handler(x64emu_t* emu, void* msg, void* signal, uint32_t code, void* cb, void* data)
{
    (void)emu;
    return my->soup_message_add_status_code_handler(msg, signal, code, findGCallbackFct(cb), data);
}

EXPORT void my_soup_message_headers_foreach(x64emu_t* emu, void* hdrs, void* func, void* data)
{
    (void)emu;
    my->soup_message_headers_foreach(hdrs, findSoupMessageHeadersForeachFuncFct(func), data);
}

EXPORT void my_soup_multipart_input_stream_next_part_async(x64emu_t* emu, void* stream, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_multipart_input_stream_next_part_async(stream, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_soup_server_add_early_handler(x64emu_t* emu, void* server, void* path, void* cb, void* data, void* destroy)
{
    (void)emu;
    my->soup_server_add_early_handler(server, path, findSoupServerCallbackFct(cb), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_soup_server_add_handler(x64emu_t* emu, void* server, void* path, void* cb, void* data, void* destroy)
{
    (void)emu;
    my->soup_server_add_handler(server, path, findSoupServerCallbackFct(cb), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_soup_server_add_websocket_handler(x64emu_t* emu, void* server, void* path, void* origin, void* protos, void* cb, void* data, void* destroy)
{
    (void)emu;
    my->soup_server_add_websocket_handler(server, path, origin, protos, findSoupServerCallbackFct(cb), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_soup_session_preconnect_async(x64emu_t* emu, void* session, void* msg, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_session_preconnect_async(session, msg, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_soup_session_send_and_read_async(x64emu_t* emu, void* session, void* msg, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_session_send_and_read_async(session, msg, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_soup_session_send_and_splice_async(x64emu_t* emu, void* session, void* msg, void* out, int flags, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_session_send_and_splice_async(session, msg, out, flags, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_soup_session_send_async(x64emu_t* emu, void* session, void* msg, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_session_send_async(session, msg, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_soup_session_websocket_connect_async(x64emu_t* emu, void* session, void* msg, void* origin, void* protos, int prio, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->soup_session_websocket_connect_async(session, msg, origin, protos, prio, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void* my_soup_form_encode_valist(x64emu_t* emu, void* first, x64_va_list_t V)
{
    #ifdef CONVERT_VALIST
    CONVERT_VALIST(V);
    #else
    CREATE_VALIST_FROM_VALIST(V, emu->scratch);
    #endif
    return my->soup_form_encode_valist(first, VARARGS);
}

EXPORT void* my_soup_form_encode(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->soup_form_encode(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my->soup_form_encode_valist(first, VARARGS);
}

EXPORT void* my_soup_session_new_with_options(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->soup_session_new_with_options(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->soup_session_get_type(), first, VARARGS);
}

EXPORT void* my_soup_server_new(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->soup_server_new(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->soup_server_get_type(), first, VARARGS);
}

EXPORT void* my_soup_auth_domain_basic_new(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->soup_auth_domain_basic_new(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->soup_auth_domain_basic_get_type(), first, VARARGS);
}

EXPORT void* my_soup_auth_domain_digest_new(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->soup_auth_domain_digest_new(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->soup_auth_domain_digest_get_type(), first, VARARGS);
}

EXPORT void* my_soup_uri_copy(x64emu_t* emu, void* uri, int first, uintptr_t* b)
{
    if(!first)
        return my->soup_uri_copy(uri, first);
    uintptr_t args[20] = {0};
    int idx = 0;
    args[idx++] = getVArgs(emu, 2, b, 0);
    for (int i = 1; idx < 19;) {
        uintptr_t comp = getVArgs(emu, 2, b, i++);
        args[idx++] = comp;
        if(!comp) break;
        args[idx++] = getVArgs(emu, 2, b, i++);
    }
    return my->soup_uri_copy(uri, first,
        args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8], args[9],
        args[10], args[11], args[12], args[13], args[14], args[15], args[16], args[17], args[18], args[19]);
}

#define CUSTOM_INIT \
    my_g_object_new_valist_ptr = (pFLpA_t)dlsym(lib->w.lib, "g_object_new_valist");

#define NEEDED_LIBS "libgobject-2.0.so.0", "libgio-2.0.so.0", "libglib-2.0.so.0"

#include "wrappedlib_init.h"
