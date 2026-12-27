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

const char* javascriptcoregtk41Name = "libjavascriptcoregtk-4.1.so.0";
#define ALTNAME "libjavascriptcoregtk-4.1.so"

#define LIBNAME javascriptcoregtk41

typedef void* (*pFppL_t)(void*, void*, size_t);
typedef void* (*pFp_t)(void*);
typedef void* (*pFpp_t)(void*, void*);
typedef void  (*vFpp_t)(void*, void*);
typedef void* (*pFppup_t)(void*, void*, uint32_t, void*);
typedef void* (*pFpup_t)(void*, uint32_t, void*);

#define ADDED_FUNCTIONS()                       \
    GO(jsc_value_new_array_from_garray, pFpp_t) \
    GO(jsc_value_object_invoke_methodv, pFppup_t) \
    GO(jsc_value_function_callv, pFpup_t)       \
    GO(jsc_value_constructor_callv, pFpup_t)    \
    GO(jsc_context_throw_exception, vFpp_t)

#include "wrappedjavascriptcoregtk41types.h"

#include "wrappercallback.h"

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
    printf_log(LOG_NONE, "Warning, no more slot for javascriptcoregtk41 GDestroyNotify callback\n");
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
    printf_log(LOG_NONE, "Warning, no more slot for javascriptcoregtk41 GCallback callback\n");
    return NULL;
}

// JSCOptionsFunc: gboolean (*)(const char*, JSCOptionType, const char*, gpointer)
#define GO(A)                                                                               \
static uintptr_t my_JSCOptionsFunc_fct_##A = 0;                                             \
static int my_JSCOptionsFunc_##A(void* opt, int type, void* desc, void* data)               \
{                                                                                           \
    return (int)RunFunctionFmt(my_JSCOptionsFunc_fct_##A, "pipp", opt, type, desc, data);   \
}
SUPER()
#undef GO
static void* findJSCOptionsFuncFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCOptionsFunc_fct_##A == (uintptr_t)fct) return my_JSCOptionsFunc_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCOptionsFunc_fct_##A == 0) { my_JSCOptionsFunc_fct_##A = (uintptr_t)fct; return my_JSCOptionsFunc_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for javascriptcoregtk41 JSCOptionsFunc callback\n");
    return NULL;
}

// JSCExceptionHandler / JSCExecutor: void (*)(void*, void*, void*)
#define GO(A)                                                                       \
static uintptr_t my_JSC3PtrCb_fct_##A = 0;                                          \
static void my_JSC3PtrCb_##A(void* a, void* b, void* c)                             \
{                                                                                   \
    RunFunctionFmt(my_JSC3PtrCb_fct_##A, "ppp", a, b, c);                           \
}
SUPER()
#undef GO
static void* findJSC3PtrCbFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSC3PtrCb_fct_##A == (uintptr_t)fct) return my_JSC3PtrCb_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSC3PtrCb_fct_##A == 0) { my_JSC3PtrCb_fct_##A = (uintptr_t)fct; return my_JSC3PtrCb_##A; }
    SUPER()
    #undef GO
    printf_log(LOG_NONE, "Warning, no more slot for javascriptcoregtk41 3-ptr callback\n");
    return NULL;
}

// JSCClassVTable callbacks
#define GO(A)                                                                           \
static uintptr_t my_JSCGetProp_fct_##A = 0;                                             \
static void* my_JSCGetProp_##A(void* cls, void* ctx, void* inst, void* name)            \
{                                                                                       \
    return (void*)RunFunctionFmt(my_JSCGetProp_fct_##A, "pppp", cls, ctx, inst, name);  \
}
SUPER()
#undef GO
static void* findJSCGetPropFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCGetProp_fct_##A == (uintptr_t)fct) return my_JSCGetProp_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCGetProp_fct_##A == 0) { my_JSCGetProp_fct_##A = (uintptr_t)fct; return my_JSCGetProp_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                                   \
static uintptr_t my_JSCSetProp_fct_##A = 0;                                                     \
static int my_JSCSetProp_##A(void* cls, void* ctx, void* inst, void* name, void* val)           \
{                                                                                               \
    return (int)RunFunctionFmt(my_JSCSetProp_fct_##A, "ppppp", cls, ctx, inst, name, val);      \
}
SUPER()
#undef GO
static void* findJSCSetPropFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCSetProp_fct_##A == (uintptr_t)fct) return my_JSCSetProp_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCSetProp_fct_##A == 0) { my_JSCSetProp_fct_##A = (uintptr_t)fct; return my_JSCSetProp_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                           \
static uintptr_t my_JSCBoolProp_fct_##A = 0;                                            \
static int my_JSCBoolProp_##A(void* cls, void* ctx, void* inst, void* name)             \
{                                                                                       \
    return (int)RunFunctionFmt(my_JSCBoolProp_fct_##A, "pppp", cls, ctx, inst, name);   \
}
SUPER()
#undef GO
static void* findJSCBoolPropFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCBoolProp_fct_##A == (uintptr_t)fct) return my_JSCBoolProp_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCBoolProp_fct_##A == 0) { my_JSCBoolProp_fct_##A = (uintptr_t)fct; return my_JSCBoolProp_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                           \
static uintptr_t my_JSCEnumProps_fct_##A = 0;                                           \
static void* my_JSCEnumProps_##A(void* cls, void* ctx, void* inst)                      \
{                                                                                       \
    return (void*)RunFunctionFmt(my_JSCEnumProps_fct_##A, "ppp", cls, ctx, inst);       \
}
SUPER()
#undef GO
static void* findJSCEnumPropsFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCEnumProps_fct_##A == (uintptr_t)fct) return my_JSCEnumProps_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCEnumProps_fct_##A == 0) { my_JSCEnumProps_fct_##A = (uintptr_t)fct; return my_JSCEnumProps_##A; }
    SUPER()
    #undef GO
    return NULL;
}

// JSTypedArrayBytesDeallocator: void (*)(void* bytes, void* ctx)
#define GO(A)                                                               \
static uintptr_t my_JSBytesDealloc_fct_##A = 0;                             \
static void my_JSBytesDealloc_##A(void* bytes, void* ctx)                   \
{                                                                           \
    RunFunctionFmt(my_JSBytesDealloc_fct_##A, "pp", bytes, ctx);            \
}
SUPER()
#undef GO
static void* findJSBytesDeallocFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSBytesDealloc_fct_##A == (uintptr_t)fct) return my_JSBytesDealloc_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSBytesDealloc_fct_##A == 0) { my_JSBytesDealloc_fct_##A = (uintptr_t)fct; return my_JSBytesDealloc_##A; }
    SUPER()
    #undef GO
    return NULL;
}

// JSObjectCallAsFunctionCallback / JSObjectCallAsConstructorCallback:
// JSValueRef (*)(JSContextRef, JSObjectRef, [JSObjectRef,] size_t, const JSValueRef[], JSValueRef*)
#define GO(A)                                                                                               \
static uintptr_t my_JSCallAsFunc_fct_##A = 0;                                                               \
static void* my_JSCallAsFunc_##A(void* ctx, void* fn, void* thisObj, size_t argc, void* argv, void* exc)    \
{                                                                                                           \
    return (void*)RunFunctionFmt(my_JSCallAsFunc_fct_##A, "pppLpp", ctx, fn, thisObj, argc, argv, exc);     \
}
SUPER()
#undef GO
static void* findJSCallAsFuncFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCallAsFunc_fct_##A == (uintptr_t)fct) return my_JSCallAsFunc_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCallAsFunc_fct_##A == 0) { my_JSCallAsFunc_fct_##A = (uintptr_t)fct; return my_JSCallAsFunc_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                                       \
static uintptr_t my_JSCallAsCtor_fct_##A = 0;                                                       \
static void* my_JSCallAsCtor_##A(void* ctx, void* ctor, size_t argc, void* argv, void* exc)         \
{                                                                                                   \
    return (void*)RunFunctionFmt(my_JSCallAsCtor_fct_##A, "ppLpp", ctx, ctor, argc, argv, exc);     \
}
SUPER()
#undef GO
static void* findJSCallAsCtorFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSCallAsCtor_fct_##A == (uintptr_t)fct) return my_JSCallAsCtor_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSCallAsCtor_fct_##A == 0) { my_JSCallAsCtor_fct_##A = (uintptr_t)fct; return my_JSCallAsCtor_##A; }
    SUPER()
    #undef GO
    return NULL;
}

// JSObjectRef callbacks for JSClassDefinition
#define GO(A)                                                               \
static uintptr_t my_JSInit_fct_##A = 0;                                     \
static void my_JSInit_##A(void* ctx, void* obj)                             \
{                                                                           \
    RunFunctionFmt(my_JSInit_fct_##A, "pp", ctx, obj);                      \
}
SUPER()
#undef GO
static void* findJSInitFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSInit_fct_##A == (uintptr_t)fct) return my_JSInit_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSInit_fct_##A == 0) { my_JSInit_fct_##A = (uintptr_t)fct; return my_JSInit_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                   \
static uintptr_t my_JSFinalize_fct_##A = 0;                     \
static void my_JSFinalize_##A(void* obj)                        \
{                                                               \
    RunFunctionFmt(my_JSFinalize_fct_##A, "p", obj);            \
}
SUPER()
#undef GO
static void* findJSFinalizeFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSFinalize_fct_##A == (uintptr_t)fct) return my_JSFinalize_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSFinalize_fct_##A == 0) { my_JSFinalize_fct_##A = (uintptr_t)fct; return my_JSFinalize_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                   \
static uintptr_t my_JS3PtrInt_fct_##A = 0;                                      \
static int my_JS3PtrInt_##A(void* ctx, void* obj, void* name)                   \
{                                                                               \
    return (int)RunFunctionFmt(my_JS3PtrInt_fct_##A, "ppp", ctx, obj, name);    \
}
SUPER()
#undef GO
static void* findJS3PtrIntFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JS3PtrInt_fct_##A == (uintptr_t)fct) return my_JS3PtrInt_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JS3PtrInt_fct_##A == 0) { my_JS3PtrInt_fct_##A = (uintptr_t)fct; return my_JS3PtrInt_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                           \
static uintptr_t my_JSGetProp_fct_##A = 0;                                              \
static void* my_JSGetProp_##A(void* ctx, void* obj, void* name, void* exc)              \
{                                                                                       \
    return (void*)RunFunctionFmt(my_JSGetProp_fct_##A, "pppp", ctx, obj, name, exc);    \
}
SUPER()
#undef GO
static void* findJSGetPropFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSGetProp_fct_##A == (uintptr_t)fct) return my_JSGetProp_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSGetProp_fct_##A == 0) { my_JSGetProp_fct_##A = (uintptr_t)fct; return my_JSGetProp_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                           \
static uintptr_t my_JSSetProp_fct_##A = 0;                                              \
static int my_JSSetProp_##A(void* ctx, void* obj, void* name, void* val, void* exc)     \
{                                                                                       \
    return (int)RunFunctionFmt(my_JSSetProp_fct_##A, "ppppp", ctx, obj, name, val, exc); \
}
SUPER()
#undef GO
static void* findJSSetPropFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSSetProp_fct_##A == (uintptr_t)fct) return my_JSSetProp_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSSetProp_fct_##A == 0) { my_JSSetProp_fct_##A = (uintptr_t)fct; return my_JSSetProp_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                       \
static uintptr_t my_JS4PtrInt_fct_##A = 0;                                          \
static int my_JS4PtrInt_##A(void* ctx, void* a, void* b, void* exc)                 \
{                                                                                   \
    return (int)RunFunctionFmt(my_JS4PtrInt_fct_##A, "pppp", ctx, a, b, exc);       \
}
SUPER()
#undef GO
static void* findJS4PtrIntFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JS4PtrInt_fct_##A == (uintptr_t)fct) return my_JS4PtrInt_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JS4PtrInt_fct_##A == 0) { my_JS4PtrInt_fct_##A = (uintptr_t)fct; return my_JS4PtrInt_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                           \
static uintptr_t my_JS3PtrVoid_fct_##A = 0;                             \
static void my_JS3PtrVoid_##A(void* ctx, void* obj, void* acc)          \
{                                                                       \
    RunFunctionFmt(my_JS3PtrVoid_fct_##A, "ppp", ctx, obj, acc);        \
}
SUPER()
#undef GO
static void* findJS3PtrVoidFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JS3PtrVoid_fct_##A == (uintptr_t)fct) return my_JS3PtrVoid_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JS3PtrVoid_fct_##A == 0) { my_JS3PtrVoid_fct_##A = (uintptr_t)fct; return my_JS3PtrVoid_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#define GO(A)                                                                           \
static uintptr_t my_JSConvToType_fct_##A = 0;                                           \
static void* my_JSConvToType_##A(void* ctx, void* obj, int type, void* exc)             \
{                                                                                       \
    return (void*)RunFunctionFmt(my_JSConvToType_fct_##A, "ppip", ctx, obj, type, exc); \
}
SUPER()
#undef GO
static void* findJSConvToTypeFct(void* fct)
{
    if(!fct) return fct;
    if(GetNativeFnc((uintptr_t)fct)) return GetNativeFnc((uintptr_t)fct);
    #define GO(A) if(my_JSConvToType_fct_##A == (uintptr_t)fct) return my_JSConvToType_##A;
    SUPER()
    #undef GO
    #define GO(A) if(my_JSConvToType_fct_##A == 0) { my_JSConvToType_fct_##A = (uintptr_t)fct; return my_JSConvToType_##A; }
    SUPER()
    #undef GO
    return NULL;
}

#undef SUPER

typedef struct my_JSCClassVTable_s {
    void* get_property;
    void* set_property;
    void* has_property;
    void* delete_property;
    void* enumerate_properties;
    void* _reserved[4];
} my_JSCClassVTable_t;

typedef struct my_JSStaticValue_s {
    const char* name;
    void* getProperty;
    void* setProperty;
    unsigned attributes;
} my_JSStaticValue_t;

typedef struct my_JSStaticFunction_s {
    const char* name;
    void* callAsFunction;
    unsigned attributes;
} my_JSStaticFunction_t;

typedef struct my_JSClassDefinition_s {
    int version;
    unsigned attributes;
    const char* className;
    void* parentClass;
    const my_JSStaticValue_t* staticValues;
    const my_JSStaticFunction_t* staticFunctions;
    void* initialize;
    void* finalize;
    void* hasProperty;
    void* getProperty;
    void* setProperty;
    void* deleteProperty;
    void* getPropertyNames;
    void* callAsFunction;
    void* callAsConstructor;
    void* hasInstance;
    void* convertToType;
} my_JSClassDefinition_t;

EXPORT void my_jsc_options_foreach(x64emu_t* emu, void* func, void* data)
{
    (void)emu;
    my->jsc_options_foreach(findJSCOptionsFuncFct(func), data);
}

EXPORT void my_jsc_context_push_exception_handler(x64emu_t* emu, void* ctx, void* handler, void* data, void* destroy)
{
    (void)emu;
    my->jsc_context_push_exception_handler(ctx, findJSC3PtrCbFct(handler), data, findGDestroyNotifyFct(destroy));
}

EXPORT void* my_jsc_context_register_class(x64emu_t* emu, void* ctx, void* name, void* parent, my_JSCClassVTable_t* vtable, void* destroy)
{
    (void)emu;
    if(!vtable)
        return my->jsc_context_register_class(ctx, name, parent, NULL, findGDestroyNotifyFct(destroy));
    my_JSCClassVTable_t vt = *vtable;
    vt.get_property = findJSCGetPropFct(vt.get_property);
    vt.set_property = findJSCSetPropFct(vt.set_property);
    vt.has_property = findJSCBoolPropFct(vt.has_property);
    vt.delete_property = findJSCBoolPropFct(vt.delete_property);
    vt.enumerate_properties = findJSCEnumPropsFct(vt.enumerate_properties);
    return my->jsc_context_register_class(ctx, name, parent, &vt, findGDestroyNotifyFct(destroy));
}

EXPORT void* my_jsc_value_new_array_buffer(x64emu_t* emu, void* ctx, void* data, size_t size, void* destroy, void* user_data)
{
    (void)emu;
    return my->jsc_value_new_array_buffer(ctx, data, size, findGDestroyNotifyFct(destroy), user_data);
}

EXPORT void* my_jsc_value_new_promise(x64emu_t* emu, void* ctx, void* executor, void* data)
{
    (void)emu;
    return my->jsc_value_new_promise(ctx, findJSC3PtrCbFct(executor), data);
}

EXPORT void my_jsc_value_object_define_property_accessor(x64emu_t* emu, void* val, void* name, int flags, size_t type, void* getter, void* setter, void* data, void* destroy)
{
    (void)emu;
    my->jsc_value_object_define_property_accessor(val, name, flags, type, findGCallbackFct(getter), findGCallbackFct(setter), data, findGDestroyNotifyFct(destroy));
}

EXPORT void my_jsc_class_add_property(x64emu_t* emu, void* cls, void* name, size_t type, void* getter, void* setter, void* data, void* destroy)
{
    (void)emu;
    my->jsc_class_add_property(cls, name, type, findGCallbackFct(getter), findGCallbackFct(setter), data, findGDestroyNotifyFct(destroy));
}

EXPORT void* my_jsc_class_add_constructor_variadic(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type)
{
    (void)emu;
    return my->jsc_class_add_constructor_variadic(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type);
}

EXPORT void* my_jsc_class_add_constructorv(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, void* params)
{
    (void)emu;
    return my->jsc_class_add_constructorv(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, params);
}

EXPORT void* my_jsc_class_add_constructor(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, uintptr_t* b)
{
    size_t* types = n_params ? (size_t*)alloca(n_params * sizeof(size_t)) : NULL;
    for(uint32_t i = 0; i < n_params; ++i)
        types[i] = (size_t)getVArgs(emu, 7, b, i);
    return my->jsc_class_add_constructorv(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, types);
}

EXPORT void my_jsc_class_add_method_variadic(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type)
{
    (void)emu;
    my->jsc_class_add_method_variadic(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type);
}

EXPORT void my_jsc_class_add_methodv(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, void* params)
{
    (void)emu;
    my->jsc_class_add_methodv(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, params);
}

EXPORT void my_jsc_class_add_method(x64emu_t* emu, void* cls, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, uintptr_t* b)
{
    size_t* types = n_params ? (size_t*)alloca(n_params * sizeof(size_t)) : NULL;
    for(uint32_t i = 0; i < n_params; ++i)
        types[i] = (size_t)getVArgs(emu, 7, b, i);
    my->jsc_class_add_methodv(cls, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, types);
}

EXPORT void* my_jsc_value_new_function_variadic(x64emu_t* emu, void* ctx, void* name, void* cb, void* data, void* destroy, size_t ret_type)
{
    (void)emu;
    return my->jsc_value_new_function_variadic(ctx, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type);
}

EXPORT void* my_jsc_value_new_functionv(x64emu_t* emu, void* ctx, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, void* params)
{
    (void)emu;
    return my->jsc_value_new_functionv(ctx, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, params);
}

EXPORT void* my_jsc_value_new_function(x64emu_t* emu, void* ctx, void* name, void* cb, void* data, void* destroy, size_t ret_type, uint32_t n_params, uintptr_t* b)
{
    size_t* types = n_params ? (size_t*)alloca(n_params * sizeof(size_t)) : NULL;
    for(uint32_t i = 0; i < n_params; ++i)
        types[i] = (size_t)getVArgs(emu, 7, b, i);
    return my->jsc_value_new_functionv(ctx, name, findGCallbackFct(cb), data, findGDestroyNotifyFct(destroy), ret_type, n_params, types);
}

EXPORT void* my_jsc_exception_new_vprintf(x64emu_t* emu, void* ctx, void* fmt, x64_va_list_t V)
{
    #ifdef CONVERT_VALIST
    CONVERT_VALIST(V);
    #else
    CREATE_VALIST_FROM_VALIST(V, emu->scratch);
    #endif
    return my->jsc_exception_new_vprintf(ctx, fmt, VARARGS);
}

EXPORT void* my_jsc_exception_new_printf(x64emu_t* emu, void* ctx, void* fmt, uintptr_t* b)
{
    myStackAlign(emu, (const char*)fmt, b, emu->scratch, R_EAX, 2);
    PREPARE_VALIST;
    return my->jsc_exception_new_vprintf(ctx, fmt, VARARGS);
}

EXPORT void* my_jsc_exception_new_with_name_vprintf(x64emu_t* emu, void* ctx, void* name, void* fmt, x64_va_list_t V)
{
    #ifdef CONVERT_VALIST
    CONVERT_VALIST(V);
    #else
    CREATE_VALIST_FROM_VALIST(V, emu->scratch);
    #endif
    return my->jsc_exception_new_with_name_vprintf(ctx, name, fmt, VARARGS);
}

EXPORT void* my_jsc_exception_new_with_name_printf(x64emu_t* emu, void* ctx, void* name, void* fmt, uintptr_t* b)
{
    myStackAlign(emu, (const char*)fmt, b, emu->scratch, R_EAX, 3);
    PREPARE_VALIST;
    return my->jsc_exception_new_with_name_vprintf(ctx, name, fmt, VARARGS);
}

EXPORT void my_jsc_context_throw_printf(x64emu_t* emu, void* ctx, void* fmt, uintptr_t* b)
{
    myStackAlign(emu, (const char*)fmt, b, emu->scratch, R_EAX, 2);
    PREPARE_VALIST;
    void* exc = my->jsc_exception_new_vprintf(ctx, fmt, VARARGS);
    my->jsc_context_throw_exception(ctx, exc);
}

EXPORT void my_jsc_context_throw_with_name_printf(x64emu_t* emu, void* ctx, void* name, void* fmt, uintptr_t* b)
{
    myStackAlign(emu, (const char*)fmt, b, emu->scratch, R_EAX, 3);
    PREPARE_VALIST;
    void* exc = my->jsc_exception_new_with_name_vprintf(ctx, name, fmt, VARARGS);
    my->jsc_context_throw_exception(ctx, exc);
}

// jsc_value_new_array / function_call / constructor_call / object_invoke_method:
// First vararg is GType, terminated by G_TYPE_NONE (0).
EXPORT void* my_jsc_value_new_array(x64emu_t* emu, void* ctx, size_t first_type, uintptr_t* b)
{
    if(!first_type)
        return my->jsc_value_new_array(ctx, first_type);
    uintptr_t args[32] = {0};
    int idx = 0;
    size_t t = first_type;
    for(int i = 0; t && idx < 31;) {
        args[idx++] = getVArgs(emu, 2, b, i++);
        t = (size_t)getVArgs(emu, 2, b, i++);
        args[idx++] = t;
    }
    return my->jsc_value_new_array(ctx, first_type,
        args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7],
        args[8], args[9], args[10], args[11], args[12], args[13], args[14], args[15],
        args[16], args[17], args[18], args[19], args[20], args[21], args[22], args[23],
        args[24], args[25], args[26], args[27], args[28], args[29], args[30], args[31]);
}

EXPORT void* my_jsc_value_function_call(x64emu_t* emu, void* val, size_t first_type, uintptr_t* b)
{
    if(!first_type)
        return my->jsc_value_function_callv(val, 0, NULL);
    uintptr_t args[32] = {0};
    int idx = 0;
    size_t t = first_type;
    for(int i = 0; t && idx < 31;) {
        args[idx++] = getVArgs(emu, 2, b, i++);
        t = (size_t)getVArgs(emu, 2, b, i++);
        args[idx++] = t;
    }
    return my->jsc_value_function_call(val, first_type,
        args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7],
        args[8], args[9], args[10], args[11], args[12], args[13], args[14], args[15],
        args[16], args[17], args[18], args[19], args[20], args[21], args[22], args[23],
        args[24], args[25], args[26], args[27], args[28], args[29], args[30], args[31]);
}

EXPORT void* my_jsc_value_constructor_call(x64emu_t* emu, void* val, size_t first_type, uintptr_t* b)
{
    if(!first_type)
        return my->jsc_value_constructor_callv(val, 0, NULL);
    uintptr_t args[32] = {0};
    int idx = 0;
    size_t t = first_type;
    for(int i = 0; t && idx < 31;) {
        args[idx++] = getVArgs(emu, 2, b, i++);
        t = (size_t)getVArgs(emu, 2, b, i++);
        args[idx++] = t;
    }
    return my->jsc_value_constructor_call(val, first_type,
        args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7],
        args[8], args[9], args[10], args[11], args[12], args[13], args[14], args[15],
        args[16], args[17], args[18], args[19], args[20], args[21], args[22], args[23],
        args[24], args[25], args[26], args[27], args[28], args[29], args[30], args[31]);
}

EXPORT void* my_jsc_value_object_invoke_method(x64emu_t* emu, void* val, void* name, size_t first_type, uintptr_t* b)
{
    if(!first_type)
        return my->jsc_value_object_invoke_methodv(val, name, 0, NULL);
    uintptr_t args[32] = {0};
    int idx = 0;
    size_t t = first_type;
    for(int i = 0; t && idx < 31;) {
        args[idx++] = getVArgs(emu, 3, b, i++);
        t = (size_t)getVArgs(emu, 3, b, i++);
        args[idx++] = t;
    }
    return my->jsc_value_object_invoke_method(val, name, first_type,
        args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7],
        args[8], args[9], args[10], args[11], args[12], args[13], args[14], args[15],
        args[16], args[17], args[18], args[19], args[20], args[21], args[22], args[23],
        args[24], args[25], args[26], args[27], args[28], args[29], args[30], args[31]);
}

EXPORT void* my_JSClassCreate(x64emu_t* emu, my_JSClassDefinition_t* def)
{
    (void)emu;
    if(!def)
        return my->JSClassCreate(NULL);
    my_JSClassDefinition_t d = *def;
    my_JSStaticValue_t* vals = NULL;
    my_JSStaticFunction_t* funcs = NULL;
    if(def->staticValues) {
        size_t n = 0;
        while(def->staticValues[n].name) ++n;
        vals = (my_JSStaticValue_t*)box_calloc(n + 1, sizeof(my_JSStaticValue_t));
        for(size_t i = 0; i < n; ++i) {
            vals[i] = def->staticValues[i];
            vals[i].getProperty = findJSGetPropFct(vals[i].getProperty);
            vals[i].setProperty = findJSSetPropFct(vals[i].setProperty);
        }
        d.staticValues = vals;
    }
    if(def->staticFunctions) {
        size_t n = 0;
        while(def->staticFunctions[n].name) ++n;
        funcs = (my_JSStaticFunction_t*)box_calloc(n + 1, sizeof(my_JSStaticFunction_t));
        for(size_t i = 0; i < n; ++i) {
            funcs[i] = def->staticFunctions[i];
            funcs[i].callAsFunction = findJSCallAsFuncFct(funcs[i].callAsFunction);
        }
        d.staticFunctions = funcs;
    }
    d.initialize = findJSInitFct(d.initialize);
    d.finalize = findJSFinalizeFct(d.finalize);
    d.hasProperty = findJS3PtrIntFct(d.hasProperty);
    d.getProperty = findJSGetPropFct(d.getProperty);
    d.setProperty = findJSSetPropFct(d.setProperty);
    d.deleteProperty = findJS4PtrIntFct(d.deleteProperty);
    d.getPropertyNames = findJS3PtrVoidFct(d.getPropertyNames);
    d.callAsFunction = findJSCallAsFuncFct(d.callAsFunction);
    d.callAsConstructor = findJSCallAsCtorFct(d.callAsConstructor);
    d.hasInstance = findJS4PtrIntFct(d.hasInstance);
    d.convertToType = findJSConvToTypeFct(d.convertToType);
    void* ret = my->JSClassCreate(&d);
    if(vals) box_free(vals);
    if(funcs) box_free(funcs);
    return ret;
}

EXPORT void* my_JSObjectMakeFunctionWithCallback(x64emu_t* emu, void* ctx, void* name, void* cb)
{
    (void)emu;
    return my->JSObjectMakeFunctionWithCallback(ctx, name, findJSCallAsFuncFct(cb));
}

EXPORT void* my_JSObjectMakeConstructor(x64emu_t* emu, void* ctx, void* jsClass, void* cb)
{
    (void)emu;
    return my->JSObjectMakeConstructor(ctx, jsClass, findJSCallAsCtorFct(cb));
}

EXPORT void* my_JSObjectMakeArrayBufferWithBytesNoCopy(x64emu_t* emu, void* ctx, void* bytes, size_t byteLength, void* dealloc, void* deallocCtx, void* exc)
{
    (void)emu;
    return my->JSObjectMakeArrayBufferWithBytesNoCopy(ctx, bytes, byteLength, findJSBytesDeallocFct(dealloc), deallocCtx, exc);
}

EXPORT void* my_JSObjectMakeTypedArrayWithBytesNoCopy(x64emu_t* emu, void* ctx, int arrayType, void* bytes, size_t byteLength, void* dealloc, void* deallocCtx, void* exc)
{
    (void)emu;
    return my->JSObjectMakeTypedArrayWithBytesNoCopy(ctx, arrayType, bytes, byteLength, findJSBytesDeallocFct(dealloc), deallocCtx, exc);
}

#define NEEDED_LIBS "libgobject-2.0.so.0", "libglib-2.0.so.0"

#include "wrappedlib_init.h"
