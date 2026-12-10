// SPDX-License-Identifier: MIT
// Variadic CPython C API entry points.
//
// PyArg_ParseTuple(args, fmt, ...) starts its variadic part in a register, so box64's 'V' letter is not enough, capture the argument registers and stack, convert to a native va_list and call the real function.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <dlfcn.h>

#include "debug.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "box64context.h"
#include "elfloader.h"
#include "myalign.h"
#include "bridge.h"

extern void* libpy_handle;

// Resolve the real native function, reject box64 bridges so a wrapper cannot call itself.
static void* lpx(const char* name)
{
    void* f = libpy_handle ? dlsym(libpy_handle, name) : NULL;
    if (!f)
        f = GetNativeSymbolUnversioned(NULL, name);
    // a bridge here would make the wrapper call itself
    if (f && isBridgeAddress((uintptr_t)f))
        f = NULL;
    return f;
}

// Build a va_list from the argument registers, plus the guest stack when the call has more than six arguments.
// Copy only the mapped stack bytes so an overread cannot fault.
#define CREATE_VALIST_FROM_VAARGS(EMU, N)                  \
    uintptr_t py_st = (uintptr_t)(R_RSP + 8);              \
    uintptr_t py_base = (uintptr_t)(EMU)->init_stack;      \
    size_t py_left = (size_t)0;                            \
    if (py_base && (EMU)->size_stack && py_st >= py_base   \
        && py_st < py_base + (EMU)->size_stack)            \
        py_left = (py_base + (EMU)->size_stack) - py_st;   \
    if (py_left > 20 * 8) py_left = 20 * 8;                \
    va_list sysv_varargs;                                  \
    if ((N) > 6) {                                         \
        sysv_varargs = (va_list)(void*)py_st;              \
    } else {                                               \
        uintptr_t* p = (uintptr_t*)(EMU)->scratch;         \
        p[0] = R_RDI;                                      \
        p[1] = R_RSI;                                      \
        p[2] = R_RDX;                                      \
        p[3] = R_RCX;                                      \
        p[4] = R_R8;                                       \
        p[5] = R_R9;                                       \
        if (py_left) memcpy(&p[6], (void*)py_st, py_left); \
        sysv_varargs = (va_list) & p[N];                   \
    }

#define PY_VARARGS(nfixed) CREATE_VALIST_FROM_VAARGS(emu, (nfixed))

EXPORT int my_PyArg_ParseTuple(x64emu_t* emu, void* args, void* format)
{
    static int (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (int (*)(void*, const char*, va_list))lpx("PyArg_VaParse");
    PY_VARARGS(2);
    return real(args, (const char*)format, sysv_varargs);
}

EXPORT int my_PyArg_ParseTupleAndKeywords(x64emu_t* emu, void* args, void* kwargs, void* format, void* kwlist)
{
    static int (*real)(void*, void*, const char*, char**, va_list) = NULL;
    if (!real) real = (int (*)(void*, void*, const char*, char**, va_list))lpx("PyArg_VaParseTupleAndKeywords");
    PY_VARARGS(4);
    return real(args, kwargs, (const char*)format, (char**)kwlist, sysv_varargs);
}

EXPORT int my_PyArg_Parse(x64emu_t* emu, void* args, void* format)
{
    static int (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (int (*)(void*, const char*, va_list))lpx("PyArg_VaParse");
    PY_VARARGS(2);
    return real(args, (const char*)format, sysv_varargs);
}

// No va_list form: forward up to 8 destinations explicitly (2 in registers, the rest on the stack).
EXPORT int my_PyArg_UnpackTuple(x64emu_t* emu, void* args, void* name, intptr_t min, intptr_t max)
{
    static int (*real)(void*, const char*, intptr_t, intptr_t, ...) = NULL;
    if (!real) real = (int (*)(void*, const char*, intptr_t, intptr_t, ...))lpx("PyArg_UnpackTuple");
    const int nreg = 2;
    void* d[8] = { (void*)R_R8, (void*)R_R9, 0, 0, 0, 0, 0, 0 };
    int n = (max <= 0) ? 0 : (int)max;
    if (n > 8) n = 8;
    if (n > nreg) {
        uintptr_t* st = (uintptr_t*)(R_RSP + 8);
        for (int i = nreg; i < n; ++i)
            d[i] = (void*)st[i - nreg];
    }
    switch (n) {
        case 0: return real(args, (const char*)name, min, max);
        case 1: return real(args, (const char*)name, min, max, d[0]);
        case 2: return real(args, (const char*)name, min, max, d[0], d[1]);
        case 3: return real(args, (const char*)name, min, max, d[0], d[1], d[2]);
        case 4: return real(args, (const char*)name, min, max, d[0], d[1], d[2], d[3]);
        case 5: return real(args, (const char*)name, min, max, d[0], d[1], d[2], d[3], d[4]);
        case 6: return real(args, (const char*)name, min, max, d[0], d[1], d[2], d[3], d[4], d[5]);
        default: return real(args, (const char*)name, min, max, d[0], d[1], d[2], d[3], d[4], d[5], d[6], d[7]);
    }
}

// Six objects in registers, the rest on the stack, pass the first six explicitly so a generic va_list does not start at the stack.
EXPORT void* my_PyTuple_Pack(x64emu_t* emu, intptr_t n, void* a, void* b, void* c,
    void* d, void* e, void* f)
{
    static void* (*real)(intptr_t, ...) = NULL;
    if (!real) real = (void* (*)(intptr_t, ...))lpx("PyTuple_Pack");
    switch (n) {
        case 0: return real(n);
        case 1: return real(n, a);
        case 2: return real(n, a, b);
        case 3: return real(n, a, b, c);
        case 4: return real(n, a, b, c, d);
        case 5: return real(n, a, b, c, d, e);
        case 6: return real(n, a, b, c, d, e, f);
        default: {
            PY_VARARGS(1);
            return real(n, sysv_varargs);
        }
    }
}

EXPORT void* my_Py_BuildValue(x64emu_t* emu, void* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("Py_VaBuildValue");
    PY_VARARGS(1);
    return real((const char*)format, sysv_varargs);
}

EXPORT void* my_PyErr_Format(x64emu_t* emu, void* exception, void* format)
{
    // PyErr_Format is variadic; call the va_list form instead.
    static void* (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (void* (*)(void*, const char*, va_list))lpx("PyErr_FormatV");
    PY_VARARGS(2);
    return real(exception, (const char*)format, sysv_varargs);
}

EXPORT void* my_PyBytes_FromFormat(x64emu_t* emu, void* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("PyBytes_FromFormatV");
    PY_VARARGS(1);
    return real((const char*)format, sysv_varargs);
}

static void* py_call_objargs(void* target, va_list va)
{
    static void* (*tuple_new)(intptr_t) = NULL;
    static int (*tuple_set)(void*, intptr_t, void*) = NULL;
    static void (*inc_ref)(void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    static void* (*call)(void*, void*, void*) = NULL;
    if(!tuple_new) {
        tuple_new = (void* (*)(intptr_t))lpx("PyTuple_New");
        tuple_set = (int (*)(void*, intptr_t, void*))lpx("PyTuple_SetItem");
        inc_ref = (void (*)(void*))lpx("Py_IncRef");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
        call = (void* (*)(void*, void*, void*))lpx("PyObject_Call");
    }
    if(!target || !tuple_new || !tuple_set || !inc_ref || !dec_ref || !call)
        return NULL;
    void* args[16];
    int n = 0;
    void* a;
    while(n < 16 && (a = va_arg(va, void*)) != NULL)
        args[n++] = a;
    void* tuple = tuple_new(n);
    if(!tuple)
        return NULL;
    for(int i = 0; i < n; ++i) {
        inc_ref(args[i]);
        if(tuple_set(tuple, i, args[i]) < 0) {
            dec_ref(args[i]);
            dec_ref(tuple);
            return NULL;
        }
    }
    void* ret = call(target, tuple, NULL);
    dec_ref(tuple);
    return ret;
}

EXPORT void* my_PyObject_CallFunctionObjArgs(x64emu_t* emu, void* callable)
{
    (void)emu;
    PY_VARARGS(1);
    return py_call_objargs(callable, sysv_varargs);
}

EXPORT void* my_PyObject_CallMethodObjArgs(x64emu_t* emu, void* obj, void* name)
{
    (void)emu;
    static void* (*get_attr)(void*, void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!get_attr) {
        get_attr = (void* (*)(void*, void*))lpx("PyObject_GetAttr");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!obj || !name || !get_attr || !dec_ref)
        return NULL;
    PY_VARARGS(2);
    void* meth = get_attr(obj, name);
    if(!meth)
        return NULL;
    void* ret = py_call_objargs(meth, sysv_varargs);
    dec_ref(meth);
    return ret;
}

static void* py_args_from_va(const char* format, va_list va)
{
    static void* (*build)(const char*, va_list) = NULL;
    static void* (*tuple_new)(intptr_t) = NULL;
    static void* (*tuple_pack)(intptr_t, ...) = NULL;
    static void* tuple_type = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!build) {
        build = (void* (*)(const char*, va_list))lpx("Py_VaBuildValue");
        tuple_new = (void* (*)(intptr_t))lpx("PyTuple_New");
        tuple_pack = (void* (*)(intptr_t, ...))lpx("PyTuple_Pack");
        tuple_type = lpx("PyTuple_Type");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!tuple_new || !tuple_pack || !tuple_type || !dec_ref)
        return NULL;
    if(!format)
        return tuple_new(0);
    void* args = build(format, va);
    if(!args)
        return NULL;
    if(*(void**)((char*)args + 8) != tuple_type) {
        void* t = tuple_pack(1, args);
        dec_ref(args);
        args = t;
    }
    return args;
}

EXPORT void* my_PyObject_CallFunction(x64emu_t* emu, void* callable, void* format)
{
    (void)emu;
    static void* (*call)(void*, void*, void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!call) {
        call = (void* (*)(void*, void*, void*))lpx("PyObject_Call");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!callable || !call || !dec_ref)
        return NULL;
    PY_VARARGS(2);
    void* args = py_args_from_va((const char*)format, sysv_varargs);
    if(!args)
        return NULL;
    void* ret = call(callable, args, NULL);
    dec_ref(args);
    return ret;
}

EXPORT void* my_PyObject_CallMethod(x64emu_t* emu, void* obj, void* name, void* format)
{
    (void)emu;
    static void* (*get_attr)(void*, const char*) = NULL;
    static void* (*call)(void*, void*, void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!get_attr) {
        get_attr = (void* (*)(void*, const char*))lpx("PyObject_GetAttrString");
        call = (void* (*)(void*, void*, void*))lpx("PyObject_Call");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!obj || !name || !get_attr || !call || !dec_ref)
        return NULL;
    PY_VARARGS(3);
    void* meth = get_attr(obj, (const char*)name);
    if(!meth)
        return NULL;
    void* args = py_args_from_va((const char*)format, sysv_varargs);
    if(!args) {
        dec_ref(meth);
        return NULL;
    }
    void* ret = call(meth, args, NULL);
    dec_ref(meth);
    dec_ref(args);
    return ret;
}

EXPORT int my_PyErr_WarnFormat(x64emu_t* emu, void* category, intptr_t stacklevel, void* format)
{
    (void)emu;
    static void* (*format_unicode)(const char*, va_list) = NULL;
    static const char* (*as_utf8)(void*) = NULL;
    static int (*warn_ex)(void*, const char*, intptr_t) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!format_unicode) {
        format_unicode = (void* (*)(const char*, va_list))lpx("PyUnicode_FromFormatV");
        as_utf8 = (const char* (*)(void*))lpx("PyUnicode_AsUTF8");
        warn_ex = (int (*)(void*, const char*, intptr_t))lpx("PyErr_WarnEx");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!format_unicode || !as_utf8 || !warn_ex || !dec_ref)
        return -1;
    PY_VARARGS(3);
    void* msg = format_unicode((const char*)format, sysv_varargs);
    if(!msg)
        return -1;
    const char* text = as_utf8(msg);
    int ret = text ? warn_ex(category, text, stacklevel) : -1;
    dec_ref(msg);
    return ret;
}

EXPORT int my_PyErr_ResourceWarning(x64emu_t* emu, void* source, intptr_t stacklevel, void* format)
{
    (void)emu;
    (void)source;
    static void* (*format_unicode)(const char*, va_list) = NULL;
    static const char* (*as_utf8)(void*) = NULL;
    static int (*warn_ex)(void*, const char*, intptr_t) = NULL;
    static void* exc_resource = NULL;
    static void (*dec_ref)(void*) = NULL;
    if(!format_unicode) {
        format_unicode = (void* (*)(const char*, va_list))lpx("PyUnicode_FromFormatV");
        as_utf8 = (const char* (*)(void*))lpx("PyUnicode_AsUTF8");
        warn_ex = (int (*)(void*, const char*, intptr_t))lpx("PyErr_WarnEx");
        exc_resource = lpx("PyExc_ResourceWarning");
        dec_ref = (void (*)(void*))lpx("Py_DecRef");
    }
    if(!format_unicode || !as_utf8 || !warn_ex || !exc_resource || !dec_ref)
        return -1;
    PY_VARARGS(3);
    void* msg = format_unicode((const char*)format, sysv_varargs);
    if(!msg)
        return -1;
    const char* text = as_utf8(msg);
    int ret = text ? warn_ex(*(void**)exc_resource, text, stacklevel) : -1;
    dec_ref(msg);
    return ret;
}

EXPORT int my_PyOS_snprintf(x64emu_t* emu, void* str, uintptr_t size, void* format)
{
    static int (*real)(char*, size_t, const char*, va_list) = NULL;
    if (!real) real = (int (*)(char*, size_t, const char*, va_list))lpx("PyOS_vsnprintf");
    PY_VARARGS(3);
    return real((char*)str, (size_t)size, (const char*)format, sysv_varargs);
}

EXPORT void my_PyErr_FormatUnraisable(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, va_list) = NULL;
    if (!real) real = (void (*)(const char*, va_list))lpx("PyErr_FormatUnraisable");
    PY_VARARGS(1);
    real((const char*)format, sysv_varargs);
}

EXPORT void my_PySys_WriteStdout(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, va_list) = NULL;
    if (!real) real = (void (*)(const char*, va_list))lpx("PySys_WriteStdout");
    PY_VARARGS(1);
    real((const char*)format, sysv_varargs);
}
EXPORT void my_PySys_WriteStderr(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, va_list) = NULL;
    if (!real) real = (void (*)(const char*, va_list))lpx("PySys_WriteStderr");
    PY_VARARGS(1);
    real((const char*)format, sysv_varargs);
}
EXPORT void my_PySys_FormatStdout(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, va_list) = NULL;
    if (!real) real = (void (*)(const char*, va_list))lpx("PySys_FormatStdout");
    PY_VARARGS(1);
    real((const char*)format, sysv_varargs);
}
EXPORT void my_PySys_FormatStderr(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, va_list) = NULL;
    if (!real) real = (void (*)(const char*, va_list))lpx("PySys_FormatStderr");
    PY_VARARGS(1);
    real((const char*)format, sysv_varargs);
}

EXPORT int my_PyErr_WarnExplicitFormat(x64emu_t* emu, void* category, void* filename, int lineno, void* module, void* registry, void* format)
{
    static int (*real)(void*, const char*, int, void*, void*, const char*, va_list) = NULL;
    if (!real) real = (int (*)(void*, const char*, int, void*, void*, const char*, va_list))lpx("PyErr_WarnExplicitFormat");
    PY_VARARGS(6);
    return real(category, (const char*)filename, lineno, module, registry, (const char*)format, sysv_varargs);
}

EXPORT void* my_PyUnicode_FromFormat(x64emu_t* emu, void* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("PyUnicode_FromFormatV");
    PY_VARARGS(1);
    return real((const char*)format, sysv_varargs);
}
