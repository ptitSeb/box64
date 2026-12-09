// SPDX-License-Identifier: MIT
// Hand-written wrappers for entry points the generator cannot express, i.e. struct-by-value (Py_complex) and va_list.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "debug.h"
#include "wrapper.h"
#include "bridge.h"
#include "librarian/library_private.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "box64context.h"
#include "elfloader.h"
#include "myalign.h"
#include "callback.h"

// Populated by wrappedlibpython.c's CUSTOM_INIT.
extern void* libpy_handle;

static void* lpx(const char* name)
{
    void* f = libpy_handle ? dlsym(libpy_handle, name) : NULL;
    if (!f)
        f = GetNativeSymbolUnversioned(NULL, name);
    return f;
}

// Py_complex is { double real, imag }, box64's letters cannot describe its ABI.
typedef struct {
    double real, imag;
} py_complex_t;

// Real part is the return value; imag goes into xmm1.
EXPORT double my_PyComplex_AsCComplex(x64emu_t* emu, void* op)
{
    static py_complex_t (*real)(void*) = NULL;
    if (!real) real = (py_complex_t (*)(void*))lpx("PyComplex_AsCComplex");
    py_complex_t v = real(op);
    getXMM(emu, 1)->d[0] = v.imag;
    return v.real;
}

EXPORT void* my_PyComplex_FromCComplex(x64emu_t* emu, double re, double im)
{
    (void)emu;
    static void* (*real)(py_complex_t) = NULL;
    if (!real) real = (void* (*)(py_complex_t))lpx("PyComplex_FromCComplex");
    py_complex_t v = { re, im };
    return real(v);
}

// The guest va_list describes the x86_64 register save area, translate it for the host.
EXPORT void* my_PyUnicode_FromFormatV(x64emu_t* emu, void* format, x64_va_list_t va)
{
    static void* (*real)(const char*, va_list) = NULL;
    if (!real) real = (void* (*)(const char*, va_list))lpx("PyUnicode_FromFormatV");
#ifdef CONVERT_VALIST
    CONVERT_VALIST(va);
#else
    myStackAlignValist(emu, (const char*)format, emu->scratch, va);
    PREPARE_VALIST;
#endif
    return real((const char*)format, VARARGS);
}

EXPORT int my_PyArg_VaParseTupleAndKeywords(x64emu_t* emu, void* args, void* kwargs, void* format, void* kwlist, x64_va_list_t va)
{
    static int (*real)(void*, void*, const char*, char**, va_list) = NULL;
    if (!real) real = (int (*)(void*, void*, const char*, char**, va_list))lpx("PyArg_VaParseTupleAndKeywords");
#ifdef CONVERT_VALIST
    CONVERT_VALIST(va);
#else
    myStackAlignValist(emu, (const char*)format, emu->scratch, va);
    PREPARE_VALIST;
#endif
    return real(args, kwargs, (const char*)format, (char**)kwlist, VARARGS);
}
