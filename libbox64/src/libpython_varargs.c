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

// Read x86-64 pointer arguments directly, including the stack arguments.
static uintptr_t py_gp_arg(x64emu_t* emu, size_t index)
{
    static const int regs[] = { _DI, _SI, _DX, _CX, _R8, _R9 };
    if (index < 6)
        return emu->regs[regs[index]].q[0];
    const uint64_t* stack = (const uint64_t*)(R_RSP + 8);
    return stack[index - 6];
}

#ifdef PREFER_CONVERT_VAARG
#define PY_VARARGS(nfixed, format)                                 \
    _Alignas(16) uint64_t save[X64_VA_MAX_XMM / sizeof(uint64_t)]; \
    CREATE_VALIST_FROM_VAARG((void*)(R_RSP + 8), save, (nfixed))
#else
static void py_save_gp_args(x64emu_t* emu, size_t nfixed, size_t count, uint64_t* save)
{
    uintptr_t guest_stack = R_RSP + 8;
    uintptr_t stack_base = (uintptr_t)emu->init_stack;
    uintptr_t stack_end = stack_base + emu->size_stack;
    size_t stack_bytes = 0;
    if (guest_stack >= stack_base && guest_stack < stack_end)
        stack_bytes = stack_end - guest_stack;
    if (stack_bytes > count * sizeof(uint64_t))
        stack_bytes = count * sizeof(uint64_t);
    for (size_t i = nfixed; i < 6; ++i)
        save[i - nfixed] = py_gp_arg(emu, i);
    memcpy(save + 6 - nfixed, (const void*)guest_stack, stack_bytes);
}

#define PY_VARARGS(nfixed, format)                  \
    const char* py_fmt = (format);                  \
    size_t py_count = py_fmt ? strlen(py_fmt) : 0;  \
    uint64_t save[6 + py_count];                    \
    py_save_gp_args(emu, (nfixed), py_count, save); \
    CREATE_SYSV_VALIST(((nfixed) == 6 ? (void*)(R_RSP + 8) : (void*)save))
#endif

EXPORT int my_PyArg_ParseTuple(x64emu_t* emu, void* args, void* format)
{
    static int (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (int (*)(void*, const char*, va_list))lpx("PyArg_VaParse");
    PY_VARARGS(2, (const char*)format);
    return real(args, (const char*)format, sysv_varargs);
}

EXPORT int my_PyArg_ParseTupleAndKeywords(x64emu_t* emu, void* args, void* kwargs, void* format, void* kwlist)
{
    static int (*real)(void*, void*, const char*, char**, va_list) = NULL;
    if (!real) real = (int (*)(void*, void*, const char*, char**, va_list))lpx("PyArg_VaParseTupleAndKeywords");
    PY_VARARGS(4, (const char*)format);
    return real(args, kwargs, (const char*)format, (char**)kwlist, sysv_varargs);
}

// Python 3.13+ uses Py_ssize_t for all format lengths.
EXPORT int my__PyArg_ParseTuple_SizeT(x64emu_t* emu, void* args, const char* format)
{
    static int (*real)(void*, const char*, va_list) = NULL;
    if (!real) {
        real = lpx("_PyArg_VaParse_SizeT");
        if (!real) real = lpx("PyArg_VaParse");
    }
    PY_VARARGS(2, format);
    return real(args, format, sysv_varargs);
}

EXPORT int my__PyArg_ParseTupleAndKeywords_SizeT(x64emu_t* emu, void* args, void* kwargs, const char* format, char** kwlist)
{
    static int (*real)(void*, void*, const char*, char**, va_list) = NULL;
    if (!real) {
        real = lpx("_PyArg_VaParseTupleAndKeywords_SizeT");
        if (!real) real = lpx("PyArg_VaParseTupleAndKeywords");
    }
    PY_VARARGS(4, format);
    return real(args, kwargs, format, kwlist, sysv_varargs);
}

EXPORT int my_PyArg_Parse(x64emu_t* emu, void* args, void* format)
{
    static int (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (int (*)(void*, const char*, va_list))lpx("PyArg_VaParse");
    PY_VARARGS(2, (const char*)format);
    return real(args, (const char*)format, sysv_varargs);
}

EXPORT int my_PyArg_UnpackTuple(x64emu_t* emu, void* args, void* name, intptr_t min, intptr_t max)
{
    static intptr_t (*tuple_size)(void*) = NULL;
    static void* (*tuple_get)(void*, intptr_t) = NULL;
    if (!tuple_size) {
        tuple_size = lpx("PyTuple_Size");
        tuple_get = lpx("PyTuple_GetItem");
    }
    intptr_t count = tuple_size(args);
    if (count < 0)
        return 0;
    if (count < min || count > max) {
        int (*unpack)(void*, const char*, intptr_t, intptr_t, ...) = lpx("PyArg_UnpackTuple");
        return unpack(args, name, min, max);
    }
    for (intptr_t i = 0; i < count; ++i)
        *(void**)py_gp_arg(emu, 4 + i) = tuple_get(args, i);
    return 1;
}

static void* py_tuple_from_args(x64emu_t* emu, size_t start, intptr_t count)
{
    static void* (*tuple_new)(intptr_t) = NULL;
    static int (*tuple_set)(void*, intptr_t, void*) = NULL;
    static void (*inc_ref)(void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if (!tuple_new) {
        tuple_new = lpx("PyTuple_New");
        tuple_set = lpx("PyTuple_SetItem");
        inc_ref = lpx("Py_IncRef");
        dec_ref = lpx("Py_DecRef");
    }
    void* tuple = tuple_new(count);
    if (!tuple)
        return NULL;
    for (intptr_t i = 0; i < count; ++i) {
        void* item = (void*)py_gp_arg(emu, start + i);
        inc_ref(item);
        if (tuple_set(tuple, i, item) < 0) {
            dec_ref(tuple);
            return NULL;
        }
    }
    return tuple;
}

EXPORT void* my_PyTuple_Pack(x64emu_t* emu, intptr_t n)
{
    return py_tuple_from_args(emu, 1, n);
}

#ifdef PREFER_CONVERT_VAARG
#define PY_BUILD_VARARGS(nfixed, format) PY_VARARGS(nfixed, format)
#else
static void py_build_value_args(x64emu_t* emu, size_t gp, const char* format, uint64_t* out)
{
    const uint64_t* stack = (const uint64_t*)(R_RSP + 8);
    unsigned fp = 0;
    for (const char* p = format; p && *p; ++p) {
        switch (*p) {
            case '(':
            case ')':
            case '[':
            case ']':
            case '{':
            case '}':
            case ' ':
            case '\t':
            case '\n':
            case ',':
            case ':':
                break;
            case 'd':
            case 'f':
                *out++ = fp < 8 ? getXMM(emu, fp++)->q[0] : *stack++;
                break;
            default:
                *out++ = gp < 6 ? py_gp_arg(emu, gp++) : *stack++;
                break;
        }
    }
}

#define PY_BUILD_VARARGS(nfixed, format)                  \
    uint64_t values[(format) ? strlen(format) + 1 : 1];   \
    py_build_value_args(emu, (nfixed), (format), values); \
    CREATE_SYSV_VALIST(values)
#endif

EXPORT void* my_Py_BuildValue(x64emu_t* emu, void* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("Py_VaBuildValue");
    PY_BUILD_VARARGS(1, format);
    return real((const char*)format, sysv_varargs);
}

EXPORT void* my__Py_BuildValue_SizeT(x64emu_t* emu, const char* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) {
        real = lpx("_Py_VaBuildValue_SizeT");
        if (!real) real = lpx("Py_VaBuildValue");
    }
    PY_BUILD_VARARGS(1, format);
    return real(format, sysv_varargs);
}

EXPORT void* my__PyObject_CallFunction_SizeT(x64emu_t* emu, void* callable, const char* format)
{
    void* (*call)(void*, void*) = lpx("PyObject_CallObject");
    if (!format || !*format)
        return call(callable, NULL);
    void* (*build)(const char*, va_list) = lpx("_Py_VaBuildValue_SizeT");
    int (*isinstance)(void*, void*) = lpx("PyObject_IsInstance");
    void* (*pack)(intptr_t, ...) = lpx("PyTuple_Pack");
    void (*decref)(void*) = lpx("Py_DecRef");
    if (!build) build = lpx("Py_VaBuildValue");
    PY_BUILD_VARARGS(2, format);
    void* args = build(format, sysv_varargs);
    if (!args)
        return NULL;
    int is_tuple = isinstance(args, lpx("PyTuple_Type"));
    if (is_tuple < 0) {
        decref(args);
        return NULL;
    }
    if (!is_tuple) {
        void* tuple = pack(1, args);
        decref(args);
        if (!tuple)
            return NULL;
        args = tuple;
    }
    void* result = call(callable, args);
    decref(args);
    return result;
}

EXPORT void* my_PyErr_Format(x64emu_t* emu, void* exception, void* format)
{
    // PyErr_Format is variadic; call the va_list form instead.
    static void* (*real)(void*, const char*, va_list) = NULL;
    if (!real) real = (void* (*)(void*, const char*, va_list))lpx("PyErr_FormatV");
    PY_VARARGS(2, (const char*)format);
    return real(exception, (const char*)format, sysv_varargs);
}

EXPORT void* my_PyBytes_FromFormat(x64emu_t* emu, void* format)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("PyBytes_FromFormatV");
    PY_VARARGS(1, (const char*)format);
    return real((const char*)format, sysv_varargs);
}

static void* py_call_objargs(x64emu_t* emu, void* target, size_t start)
{
    static void (*dec_ref)(void*) = NULL;
    static void* (*call)(void*, void*, void*) = NULL;
    if (!call) {
        dec_ref = lpx("Py_DecRef");
        call = lpx("PyObject_Call");
    }
    size_t count = 0;
    while (py_gp_arg(emu, start + count))
        ++count;
    void* tuple = py_tuple_from_args(emu, start, count);
    if (!tuple)
        return NULL;
    void* ret = call(target, tuple, NULL);
    dec_ref(tuple);
    return ret;
}

EXPORT void* my_PyObject_CallFunctionObjArgs(x64emu_t* emu, void* callable)
{
    return py_call_objargs(emu, callable, 1);
}

EXPORT void* my_PyObject_CallMethodObjArgs(x64emu_t* emu, void* obj, void* name)
{
    static void* (*get_attr)(void*, void*) = NULL;
    static void (*dec_ref)(void*) = NULL;
    if (!get_attr) {
        get_attr = lpx("PyObject_GetAttr");
        dec_ref = lpx("Py_DecRef");
    }
    void* meth = get_attr(obj, name);
    if (!meth)
        return NULL;
    void* ret = py_call_objargs(emu, meth, 2);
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
    if (!format || !*format)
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
    PY_BUILD_VARARGS(2, format);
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
    PY_BUILD_VARARGS(3, format);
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

static void* py_unicode_from_format(const char* format, va_list args)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real)
        real = lpx("PyUnicode_FromFormatV");
    return real(format, args);
}

static void py_decref(void* object)
{
    static void (*real)(void*) = NULL;
    if (!real)
        real = lpx("Py_DecRef");
    real(object);
}

EXPORT int my_PyErr_WarnFormat(x64emu_t* emu, void* category, intptr_t stacklevel, void* format)
{
    static int (*real)(void*, intptr_t, const char*, ...) = NULL;
    if (!real)
        real = lpx("PyErr_WarnFormat");
    PY_VARARGS(3, (const char*)format);
    void* message = py_unicode_from_format(format, sysv_varargs);
    if (!message)
        return -1;
    int ret = real(category, stacklevel, "%U", message);
    py_decref(message);
    return ret;
}

EXPORT int my_PyErr_ResourceWarning(x64emu_t* emu, void* source, intptr_t stacklevel, void* format)
{
    static int (*real)(void*, intptr_t, const char*, ...) = NULL;
    if (!real)
        real = lpx("PyErr_ResourceWarning");
    PY_VARARGS(3, (const char*)format);
    void* message = py_unicode_from_format(format, sysv_varargs);
    if (!message)
        return -1;
    int ret = real(source, stacklevel, "%U", message);
    py_decref(message);
    return ret;
}

#ifdef PREFER_CONVERT_VAARG
#define PY_PRINTF_VARARGS(nfixed, format) PY_VARARGS(nfixed, format)
#else
#define PY_PRINTF_VARARGS(nfixed, format)                                             \
    _Alignas(16) uint64_t printf_args[2 * (strlen(format) + 1)];                      \
    myStackAlign(emu, (format), (uint64_t*)(R_RSP + 8), printf_args, R_AL, (nfixed)); \
    CREATE_SYSV_VALIST(printf_args)
#endif

EXPORT int my_PyOS_snprintf(x64emu_t* emu, void* str, uintptr_t size, void* format)
{
    static int (*real)(char*, size_t, const char*, va_list) = NULL;
    if (!real) real = (int (*)(char*, size_t, const char*, va_list))lpx("PyOS_vsnprintf");
    PY_PRINTF_VARARGS(3, (const char*)format);
    return real((char*)str, (size_t)size, (const char*)format, sysv_varargs);
}

static void* py_format_preserving_exception(const char* format, va_list args)
{
    static void (*fetch)(void**, void**, void**) = NULL;
    static void (*restore)(void*, void*, void*) = NULL;
    if (!fetch) {
        fetch = lpx("PyErr_Fetch");
        restore = lpx("PyErr_Restore");
    }
    void *type, *value, *traceback;
    fetch(&type, &value, &traceback);
    void* message = py_unicode_from_format(format, args);
    restore(type, value, traceback);
    return message;
}

EXPORT void my_PyErr_FormatUnraisable(x64emu_t* emu, void* format)
{
    static void (*real)(const char*, ...) = NULL;
    if (!real)
        real = lpx("PyErr_FormatUnraisable");
    PY_VARARGS(1, (const char*)format);
    void* message = format ? py_format_preserving_exception(format, sysv_varargs) : NULL;
    if (message) {
        real("%U", message);
        py_decref(message);
    } else {
        real(NULL);
    }
}

static void py_sys_write(const char* name, const char* format, va_list args)
{
    static int (*format_output)(char*, size_t, const char*, va_list) = NULL;
    void (*write)(const char*, ...) = lpx(name);
    if (!format_output)
        format_output = lpx("PyOS_vsnprintf");
    char text[1001] = {0};
    int size = format_output(text, sizeof(text), format, args);
    write("%s", text);
    if (size < 0 || (size_t)size >= sizeof(text))
        write("%s", "... truncated");
}

EXPORT void my_PySys_WriteStdout(x64emu_t* emu, void* format)
{
    PY_PRINTF_VARARGS(1, (const char*)format);
    py_sys_write("PySys_WriteStdout", format, sysv_varargs);
}

EXPORT void my_PySys_WriteStderr(x64emu_t* emu, void* format)
{
    PY_PRINTF_VARARGS(1, (const char*)format);
    py_sys_write("PySys_WriteStderr", format, sysv_varargs);
}

static void py_sys_format(const char* name, const char* format, va_list args)
{
    void (*write)(const char*, ...) = lpx(name);
    void* text = py_format_preserving_exception(format, args);
    if (text) {
        write("%U", text);
        py_decref(text);
    }
}

EXPORT void my_PySys_FormatStdout(x64emu_t* emu, void* format)
{
    PY_VARARGS(1, (const char*)format);
    py_sys_format("PySys_FormatStdout", format, sysv_varargs);
}

EXPORT void my_PySys_FormatStderr(x64emu_t* emu, void* format)
{
    PY_VARARGS(1, (const char*)format);
    py_sys_format("PySys_FormatStderr", format, sysv_varargs);
}

EXPORT int my_PyErr_WarnExplicitFormat(x64emu_t* emu, void* category, void* filename, int lineno, void* module, void* registry, void* format)
{
    static int (*real)(void*, const char*, int, const char*, void*, const char*, ...) = NULL;
    if (!real)
        real = lpx("PyErr_WarnExplicitFormat");
    PY_VARARGS(6, (const char*)format);
    void* message = py_unicode_from_format(format, sysv_varargs);
    if (!message)
        return -1;
    int ret = real(category, filename, lineno, module, registry, "%U", message);
    py_decref(message);
    return ret;
}

EXPORT void* my_PyUnicode_FromFormat(x64emu_t* emu, void* format)
{
    PY_VARARGS(1, (const char*)format);
    return py_unicode_from_format(format, sysv_varargs);
}
