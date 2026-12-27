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

const char* webkit2gtk41Name = "libwebkit2gtk-4.1.so.0";
#define ALTNAME "libwebkit2gtk-4.1.so"

#define LIBNAME webkit2gtk41

typedef size_t (*LFv_t)(void);
typedef void* (*pFLpA_t)(size_t, void*, va_list);

static pFLpA_t my_g_object_new_valist_ptr = NULL;

#define ADDED_FUNCTIONS()                           \
    GO(webkit_settings_get_type, LFv_t)             \
    GO(webkit_website_data_manager_get_type, LFv_t) \
    GO(webkit_website_policies_get_type, LFv_t)

#include "wrappedwebkit2gtk41types.h"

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
    printf_log(LOG_NONE, "Warning, no more slot for webkit2gtk41 GDestroyNotify callback\n");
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
    printf_log(LOG_NONE, "Warning, no more slot for webkit2gtk41 GCallback callback\n");
    return NULL;
}

// WebKitURISchemeRequestCallback: void (*)(WebKitURISchemeRequest* request, gpointer user_data)
#define GO(A)                                                                       \
static uintptr_t my_WebKitURISchemeRequestCallback_fct_##A = 0;                     \
static void my_WebKitURISchemeRequestCallback_##A(void* req, void* data)            \
{                                                                                   \
    RunFunctionFmt(my_WebKitURISchemeRequestCallback_fct_##A, "pp", req, data);     \
}
SUPER()
#undef GO
static void* findWebKitURISchemeRequestCallbackFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_WebKitURISchemeRequestCallback_fct_##A == (uintptr_t)fct) return my_WebKitURISchemeRequestCallback_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_WebKitURISchemeRequestCallback_fct_##A == 0) { my_WebKitURISchemeRequestCallback_fct_##A = (uintptr_t)fct; return my_WebKitURISchemeRequestCallback_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for webkit2gtk41 URISchemeRequestCallback callback\n");
    return NULL;
}

#undef SUPER

EXPORT void my_webkit_web_context_register_uri_scheme(x64emu_t* emu, void* ctx, void* scheme, void* cb, void* data, void* destroy)
{
    (void)emu;
    my->webkit_web_context_register_uri_scheme(ctx, scheme, findWebKitURISchemeRequestCallbackFct(cb), data, findGDestroyNotifyFct(destroy));
}

EXPORT int my_webkit_dom_event_target_add_event_listener(x64emu_t* emu, void* target, void* name, void* handler, int bubble, void* data)
{
    (void)emu;
    return my->webkit_dom_event_target_add_event_listener(target, name, findGCallbackFct(handler), bubble, data);
}

EXPORT int my_webkit_dom_event_target_remove_event_listener(x64emu_t* emu, void* target, void* name, void* handler, int bubble)
{
    (void)emu;
    return my->webkit_dom_event_target_remove_event_listener(target, name, findGCallbackFct(handler), bubble);
}

EXPORT void my_webkit_dom_dom_token_list_add(x64emu_t* emu, void* list, void* first, uintptr_t* b)
{
    if(!first) {
        my->webkit_dom_dom_token_list_add(list, first);
        return;
    }
    uintptr_t args[8] = {0};
    for(int i = 0; i < 8; ++i) {
        args[i] = getVArgs(emu, 2, b, i);
        if(!args[i]) break;
    }
    my->webkit_dom_dom_token_list_add(list, first, args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7]);
}

EXPORT void my_webkit_dom_dom_token_list_remove(x64emu_t* emu, void* list, void* first, uintptr_t* b)
{
    if(!first) {
        my->webkit_dom_dom_token_list_remove(list, first);
        return;
    }
    uintptr_t args[8] = {0};
    for(int i = 0; i < 8; ++i) {
        args[i] = getVArgs(emu, 2, b, i);
        if(!args[i]) break;
    }
    my->webkit_dom_dom_token_list_remove(list, first, args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7]);
}

EXPORT void* my_webkit_settings_new_with_settings(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->webkit_settings_new_with_settings(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->webkit_settings_get_type(), first, VARARGS);
}

EXPORT void* my_webkit_website_data_manager_new(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->webkit_website_data_manager_new(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->webkit_website_data_manager_get_type(), first, VARARGS);
}

EXPORT void* my_webkit_website_policies_new_with_policies(x64emu_t* emu, void* first, uintptr_t* b)
{
    if(!first)
        return my->webkit_website_policies_new_with_policies(first);
    CREATE_VALIST_FROM_VAARG(b, emu->scratch, 1);
    return my_g_object_new_valist_ptr(my->webkit_website_policies_get_type(), first, VARARGS);
}

// GAsyncReadyCallback forwarders
EXPORT void my_webkit_cookie_manager_add_cookie(x64emu_t* emu, void* cm, void* cookie, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_add_cookie(cm, cookie, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_delete_cookie(x64emu_t* emu, void* cm, void* cookie, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_delete_cookie(cm, cookie, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_get_accept_policy(x64emu_t* emu, void* cm, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_get_accept_policy(cm, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_get_all_cookies(x64emu_t* emu, void* cm, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_get_all_cookies(cm, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_get_cookies(x64emu_t* emu, void* cm, void* uri, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_get_cookies(cm, uri, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_get_domains_with_cookies(x64emu_t* emu, void* cm, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_get_domains_with_cookies(cm, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_cookie_manager_replace_cookies(x64emu_t* emu, void* cm, void* cookies, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_cookie_manager_replace_cookies(cm, cookies, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_favicon_database_get_favicon(x64emu_t* emu, void* db, void* uri, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_favicon_database_get_favicon(db, uri, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_user_content_filter_store_fetch_identifiers(x64emu_t* emu, void* store, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_user_content_filter_store_fetch_identifiers(store, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_user_content_filter_store_load(x64emu_t* emu, void* store, void* id, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_user_content_filter_store_load(store, id, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_user_content_filter_store_remove(x64emu_t* emu, void* store, void* id, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_user_content_filter_store_remove(store, id, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_user_content_filter_store_save(x64emu_t* emu, void* store, void* id, void* src, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_user_content_filter_store_save(store, id, src, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_user_content_filter_store_save_from_file(x64emu_t* emu, void* store, void* id, void* file, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_user_content_filter_store_save_from_file(store, id, file, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_context_get_plugins(x64emu_t* emu, void* ctx, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_context_get_plugins(ctx, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_extension_send_message_to_context(x64emu_t* emu, void* ext, void* msg, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_extension_send_message_to_context(ext, msg, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_page_send_message_to_view(x64emu_t* emu, void* page, void* msg, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_page_send_message_to_view(page, msg, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_resource_get_data(x64emu_t* emu, void* res, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_resource_get_data(res, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_call_async_javascript_function(x64emu_t* emu, void* view, void* body, intptr_t len, void* args, void* world, void* uri, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_call_async_javascript_function(view, body, len, args, world, uri, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_can_execute_editing_command(x64emu_t* emu, void* view, void* cmd, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_can_execute_editing_command(view, cmd, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_evaluate_javascript(x64emu_t* emu, void* view, void* script, intptr_t len, void* world, void* uri, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_evaluate_javascript(view, script, len, world, uri, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_get_snapshot(x64emu_t* emu, void* view, int region, int opts, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_get_snapshot(view, region, opts, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_run_async_javascript_function_in_world(x64emu_t* emu, void* view, void* body, void* args, void* world, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_run_async_javascript_function_in_world(view, body, args, world, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_run_javascript(x64emu_t* emu, void* view, void* script, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_run_javascript(view, script, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_run_javascript_from_gresource(x64emu_t* emu, void* view, void* res, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_run_javascript_from_gresource(view, res, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_run_javascript_in_world(x64emu_t* emu, void* view, void* script, void* world, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_run_javascript_in_world(view, script, world, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_save(x64emu_t* emu, void* view, int mode, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_save(view, mode, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_save_to_file(x64emu_t* emu, void* view, void* file, int mode, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_save_to_file(view, file, mode, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_web_view_send_message_to_page(x64emu_t* emu, void* view, void* msg, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_web_view_send_message_to_page(view, msg, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_website_data_manager_clear(x64emu_t* emu, void* mgr, int types, int64_t timespan, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_website_data_manager_clear(mgr, types, timespan, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_website_data_manager_fetch(x64emu_t* emu, void* mgr, int types, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_website_data_manager_fetch(mgr, types, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_website_data_manager_get_itp_summary(x64emu_t* emu, void* mgr, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_website_data_manager_get_itp_summary(mgr, cancel, findGAsyncReadyCallbackFct(cb), data);
}

EXPORT void my_webkit_website_data_manager_remove(x64emu_t* emu, void* mgr, int types, void* data_list, void* cancel, void* cb, void* data)
{
    (void)emu;
    my->webkit_website_data_manager_remove(mgr, types, data_list, cancel, findGAsyncReadyCallbackFct(cb), data);
}

#define CUSTOM_INIT \
    my_g_object_new_valist_ptr = (pFLpA_t)dlsym(lib->w.lib, "g_object_new_valist");

#define NEEDED_LIBS "libgtk-3.so.0", "libgio-2.0.so.0", "libgobject-2.0.so.0", "libsoup-3.0.so.0", "libjavascriptcoregtk-4.1.so.0"

#include "wrappedlib_init.h"
