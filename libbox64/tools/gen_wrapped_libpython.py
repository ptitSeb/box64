#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generate a Box64 wrapped library for the CPython C API.

PyAPI_FUNC/PyAPI_DATA declarations from the Python headers become a wrapped library that resolves Py* symbols from the running interpreter.
Structs by value, unnamed arguments and macros are skipped and reported; variadic calls get the 'V' letter.

Usage:
    gen_wrapped_libpython.py --python-include /usr/include/python3.12 \
                             --output-prefix src/wrapped/wrappedlibpython
"""

import argparse
import os
import re
import sys

SCALARS = {
    "void": "v",
    "char": "c",
    "signed char": "c",
    "unsigned char": "C",
    "short": "w",
    "unsigned short": "W",
    "int": "i",
    "unsigned int": "u",
    "unsigned": "u",
    "long": "l",
    "unsigned long": "L",
    "long long": "I",
    "unsigned long long": "U",
    "size_t": "L",
    "ssize_t": "l",
    "Py_ssize_t": "l",
    "time_t": "l",
    "off_t": "l",
    "uint32_t": "u",
    "uint64_t": "U",
    "int32_t": "i",
    "int64_t": "I",
    "float": "f",
    "double": "d",
    # enums are passed as int
    "PyGILState_STATE": "i",
    "PyThreadState": "p",
    "PyObject": "p",
}

INT_TYPEDEFS = {
    "Py_ssize_t": "l",
    "Py_hash_t": "l",
    "Py_uhash_t": "L",
    "Py_UCS4": "u",
    "Py_UCS2": "W",
    "Py_UCS1": "C",
    "PyTime_t": "I",
    "PyTime_round_t": "i",
    "PY_INT64_T": "I",
    "PY_UINT64_T": "U",
    "uint8_t": "C",
    "int8_t": "c",
    "uint16_t": "W",
    "int16_t": "w",
    "uint32_t": "u",
    "int32_t": "i",
    "uintptr_t": "L",
    "intptr_t": "l",
    "clockid_t": "i",
    "pthread_key_t": "u",
    "pthread_t": "L",
}

# Types passed by value that are NOT scalars: their ABI differs, skip these calls.
STRUCT_BY_VALUE = {
    "Py_complex", "PyStatus", "Py_buffer", "PyMemAllocatorEx", "_PyTime_round_t",
}


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", " ", text)
    return text


def strip_attributes(text):
    # function attributes such as Py_NO_RETURN / __attribute__ (PyAPI_FUNC/PyAPI_DATA are the declaration anchors and must be kept until parsed)
    text = re.sub(r"__attribute__\s*\(\(.*?\)\)", " ", text, flags=re.S)
    text = re.sub(r"Py_DEPRECATED\b\s*\([^)]*\)", " ", text)
    # Py_GCC_ATTRIBUTE((format(printf, 3, 4))) and friends sit between the argument list and the semicolon
    text = re.sub(r"Py_GCC_ATTRIBUTE\s*\(\([^;]*?\)\)", " ", text)
    text = re.sub(r"\bPy_NO_RETURN\b", " ", text)
    return text


def normalize_spaces(text):
    return re.sub(r"\s+", " ", text).strip()


def split_arguments(argstr):
    """Split a C argument list on commas, not inside nested parens."""
    args, depth, cur = [], 0, ""
    for ch in argstr:
        if ch == "(":
            depth += 1
            cur += ch
        elif ch == ")":
            depth -= 1
            cur += ch
        elif ch == "," and depth == 0:
            args.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        args.append(cur)
    return args


def type_letter(ctype):
    """Map a C parameter type to a Box64 wrapper letter, or None if not supported."""
    t = normalize_spaces(ctype)
    # a parameter name may follow the type; strip a trailing identifier when the remaining prefix is a type we know
    if "*" in t:
        return "p"
    t = re.sub(r"\bconst\b", "", t).strip()
    t = re.sub(r"\bvolatile\b", "", t).strip()
    t = normalize_spaces(t)
    for n in range(len(t.split(" ")), 0, -1):
        candidate = normalize_spaces(" ".join(t.split(" ")[:n]))
        if candidate in SCALARS:
            return SCALARS[candidate]
        if candidate in INT_TYPEDEFS:
            return INT_TYPEDEFS[candidate]
        if candidate in STRUCT_BY_VALUE:
            return None
    # Callback typedefs (Py_tracefunc, visitproc, ...) are function pointers, and so are the opaque handle typedefs (Py_tss_t, PyThread_type_lock, ...).
    # A bare identifier we do not know as a scalar is treated as one.
    if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_ ]*", t) and t not in STRUCT_BY_VALUE:
        return "p"
    return None


def _balanced(text, start):
    """Return the index of the ')' matching the '(' at text[start], or -1."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == '(':
            depth += 1
        elif text[i] == ')':
            depth -= 1
            if depth == 0:
                return i
    return -1


def parse_declarations(text):
    """Yield (ret, name, args) for every PyAPI_FUNC declaration in text."""
    out = []
    pos = 0
    while True:
        k = text.find("PyAPI_FUNC", pos)
        if k < 0:
            break
        lp = text.find("(", k)
        if lp < 0:
            break
        rp = _balanced(text, lp)
        if rp < 0:
            break
        ret = text[lp+1:rp]
        pos = rp + 1
        # name, then the argument list
        nstart = pos
        while nstart < len(text) and not (text[nstart].isalpha() or text[nstart] == "_"):
            nstart += 1
        nend = nstart
        while nend < len(text) and (text[nend].isalnum() or text[nend] == "_"):
            nend += 1
        name = text[nstart:nend]
        alp = text.find("(", nend)
        if not name or alp < 0:
            continue
        arp = _balanced(text, alp)
        if arp < 0:
            break
        out.append((normalize_spaces(ret), name, text[alp+1:arp]))
        pos = arp + 1
    return out


def parse_data_declarations(text):
    """Yield (ctype, name) from PyAPI_DATA declarations."""
    out = []
    pat = re.compile(r"PyAPI_DATA\s*\(((?:[^()]|\([^()]*\))*)\)\s*"
                     r"([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]*\])?\s*;", re.S)
    for m in pat.finditer(text):
        out.append((normalize_spaces(m.group(1)), m.group(2)))
    return out


DATA_SIZES = {
    "PyObject": 16,
    "PyVarObject": 24,
    "PyTypeObject": 0,      # arbitrary big: the guest must never copy it
    "PyLongObject": 32,
    "PyBytesObject": 32,
    "PyUnicodeObject": 0,
    "PyTupleObject": 0,
    "PyListObject": 0,
    "PyDictObject": 0,
    "PyModuleDef": 0,
    "_PyRuntimeState": 0,
    "int": 4,
    "long": 8,
    "unsigned long": 8,
    "char": 1,
    "double": 8,
    "const char": 8,
    "Py_ssize_t": 8,
}

# the default guest-visible size for a data symbol we do not know the layout of: large enough for the small immutable objects (None/True/False, small ints), while the guest only ever takes its address, never copies it
DATA_DEFAULT_SIZE = 512

# Symbols with a hand-written my_ wrapper so guest type/method tables can be patched.
OVERRIDES = {
    "_PyThreadState_UncheckedGet":   "pFEv",
    "PyType_Ready": "iFEp",
    "PyModule_AddType": "iFEpp",
    "PyModule_AddFunctions": "iFEpp",
    "PyCapsule_New": "pFEppp",
    "PyUnstable_Eval_RequestCodeExtraIndex": "lFEp",
    "PyModule_Create2": "pFEpi",
    "PyType_FromSpec": "pFEp",
    "PyType_FromSpecWithBases": "pFEpp",
    "PyType_FromModuleAndSpec": "pFEppp",
    "PyType_FromMetaclass": "pFEpppp",
    # pybind11 passes a heap PyMethodDef per bound function to PyCMethod_New.
    "PyCMethod_New": "pFEpppp",
    # hand-written struct-by-value and va_list wrappers; this is the guest-visible call
    "PyComplex_AsCComplex": "dFEp",         # real part; the imag part is fetched too
    "PyComplex_FromCComplex": "pFEdd",       # takes the pair in xmm0/xmm1
    "PyUnicode_FromFormatV": "pFEpp",       # (format, va_list)
    "PyArg_VaParseTupleAndKeywords": "iFEppppp",
    # capsules publish native function pointers that need bridging when imported
    "PyCapsule_Import": "pFEpi",
    "PyCapsule_GetPointer": "pFEpp",
}

# Extra signatures used by the capsule bridges, under names no guest asks for.
EXTRA_WRAPPERS = {
    "__box64_datetime_iiiip": "pFiiiip",                 # Delta_FromDelta
    "__box64_datetime_iiiiiiipp": "pFiiiiiiipp",         # DateTime_FromDateAndTime
    "__box64_datetime_iiiiiiipip": "pFiiiiiiipip",       # DateTime_FromDateAndTimeAndFold
}

# Variadic entry points whose variadic part starts in a register; they use the my_ wrappers in libbox64/src/libpython_varargs.c.
# Signature: <return>FE<fixed args>.
VARARGS = {
    "PyArg_ParseTuple":             "iFEpp",
    "_PyArg_ParseTuple_SizeT":      "iFEpp",
    "_PyArg_ParseTupleAndKeywords_SizeT": "iFEpppp",
    "PyArg_ParseTupleAndKeywords":  "iFEpppp",
    "PyArg_Parse":                  "iFEpp",
    "PyArg_UnpackTuple":            "iFEppLL",
    "PyTuple_Pack":                 "pFEl",
    "Py_BuildValue":                "pFEp",
    "_Py_BuildValue_SizeT":          "pFEp",
    "PyErr_Format":                 "pFEpp",
    "PyBytes_FromFormat":           "pFEp",
    "PyObject_CallFunction":        "pFEpp",
    "PyObject_CallFunctionObjArgs": "pFEp",
    "PyObject_CallMethodObjArgs":   "pFEpp",
    "PyObject_CallMethod":          "pFEppp",
    "PyErr_WarnFormat":             "iFEplp",
    "PyErr_ResourceWarning":        "iFEplp",
    "PyOS_snprintf":                "iFEpLp",
    "PyErr_FormatUnraisable":       "vFEp",
    "PySys_WriteStdout":            "vFEp",
    "PySys_WriteStderr":            "vFEp",
    "PySys_FormatStdout":           "vFEp",
    "PySys_FormatStderr":           "vFEp",
    "PyErr_WarnExplicitFormat":     "iFEppippp",
    "PyUnicode_FromFormat":         "pFEp",
    "_PyObject_CallFunction_SizeT": "pFEpp",
}

LIBPYTHON_SONAMES = [
    "libpython3.so",
    "libpython3.14.so", "libpython3.13.so", "libpython3.12.so", "libpython3.11.so",
    "libpython3.10.so", "libpython3.9.so", "libpython3.8.so", "libpython3.7.so",
]


def build_signature(ret, argstr):
    """Return (letter_signature, variadic) or (None, None) if unsupported."""
    ret = ret.strip()
    rletter = "p" if "*" in ret else SCALARS.get(ret)
    if rletter is None:
        rletter = type_letter(ret)
    if rletter is None:
        # enum/opaque return types are still a machine word in the ABI, but guessing would be unsound for struct returns; skip and report
        return None, None

    args = split_arguments(argstr)
    letters = []
    variadic = False
    for a in args:
        a = normalize_spaces(a)
        if a in ("", "void"):
            continue
        # va_list is a struct describing the guest's argument area; a native callee cannot consume it, and the V/va_list wrappers only exist for the ones box64 implements by hand.
        if re.search(r"\bva_list\b", a):
            return None, None
        if a == "...":
            variadic = True
            continue
        letter = type_letter(a)
        if letter is None:
            return None, None
        if letter == "v":
            return None, None
        letters.append(letter)

    if variadic and "V" not in letters:
        # the 'V' letter tells the wrapper to pass the remaining stack arguments
        letters.append("V")
    if not letters:
        letters.append("v")
    # the private-header format is <return>F<args>, the F being the System V convention
    return rletter + "F" + "".join(letters), variadic


HEADER = """// SPDX-License-Identifier: MIT
// Generated by libbox64/tools/gen_wrapped_libpython.py -- do not edit.
#if !(defined(GO) && defined(GOM) && defined(GO2) && defined(DATA))
#error meh!
#endif

"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--python-include", required=True)
    ap.add_argument("--output-prefix", required=True)
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()

    inc = args.python_include
    headers = []
    for root, dirs, files in os.walk(inc):
        for f in files:
            if f.endswith(".h"):
                headers.append(os.path.join(root, f))
    headers.sort()

    entries = {}
    data_entries = {}
    type_entries = []
    skipped = []

    # The NumPy capsule generator writes the signatures its bridges need; declare them here so rebuild_wrappers.py emits the wrapper functions.
    numpy_header = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "..", "src", "libpython_numpy_api.h")
    if os.path.exists(numpy_header):
        with open(numpy_header, "r", encoding="utf-8", errors="replace") as fh:
            for sig in sorted(set(re.findall(r'"([a-zA-Z]+F[a-zA-Z]*)"', fh.read()))):
                EXTRA_WRAPPERS["__box64_numpy_" + sig] = sig
    for h in headers:
        try:
            with open(h, "r", encoding="utf-8", errors="replace") as fh:
                text = strip_comments(fh.read())
        except OSError:
            continue
        text = strip_attributes(text)
        for ret, name, argstr in parse_declarations(text):
            # pythread.h re-declares the platform pthread entry points; they belong to the libpthread wrapper and would otherwise be declared twice.
            if name.startswith("pthread_"):
                continue
            sig, variadic = build_signature(ret, argstr)
            if sig is None:
                skipped.append((name, ret, argstr))
                continue
            entries[name] = sig
        for ctype, name in parse_data_declarations(text):
            base = re.sub(r"\bconst\b", "", ctype).strip()
            data_entries[name] = DATA_SIZES.get(normalize_spaces(base), DATA_DEFAULT_SIZE)
            if normalize_spaces(base) == "PyTypeObject":
                type_entries.append(name)

    if not entries:
        sys.stderr.write("error: no PyAPI_FUNC declaration found in %s\n" % inc)
        return 1

    out_prefix = args.output_prefix
    os.makedirs(os.path.dirname(os.path.abspath(out_prefix)) or ".", exist_ok=True)

    libnames = "".join('GO("%s", libpython)\n' % n for n in LIBPYTHON_SONAMES)
    with open(out_prefix + "_list.inc", "w") as f:
        f.write(libnames)

    with open(out_prefix + "_private.h", "w") as f:
        f.write(HEADER)
        # hand-written wrappers exist even for declarations the generator skipped
        for name in sorted(set(entries) | set(OVERRIDES) | set(VARARGS)):
            if name in OVERRIDES:
                f.write("GOM(%s, %s)\n" % (name, OVERRIDES[name]))
            elif name in VARARGS:
                f.write("GOM(%s, %s)\n" % (name, VARARGS[name]))
            else:
                f.write("GO(%s, %s)\n" % (name, entries[name]))
        for name in sorted(data_entries):
            f.write("DATA(%s, %d)\n" % (name, data_entries[name]))
        for name in sorted(EXTRA_WRAPPERS):
            f.write("GO(%s, %s)\n" % (name, EXTRA_WRAPPERS[name]))
        f.write("\n")

    names = ", ".join('"%s"' % n for n in sorted(entries))
    with open(out_prefix + ".c", "w") as f:
        f.write("""// SPDX-License-Identifier: MIT
// Generated by libbox64/tools/gen_wrapped_libpython.py -- do not edit.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#include "wrappedlibs.h"

#include "debug.h"
#include "wrapper.h"
#include "bridge.h"
#include "librarian/library_private.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "box64context.h"
#include "elfloader.h"

const char* libpythonName = "libpython3.so";
#define LIBNAME libpython

// Host handle, exported for the hand-written wrappers in libbox64/src/libpython_*.c.
__attribute__((visibility("default"))) void* libpy_handle = NULL;
#define CUSTOM_INIT libpy_handle = lib->w.lib;

// Use the running interpreter; never dlopen a second libpython.
// dlopen(NULL) misses an RTLD_LOCAL interpreter, so fall back to a handle-less lookup.
#ifndef STATICBUILD
static void* libpython_host_handle(void)
{
    static void* handle = NULL;
    static int tried = 0;
    if(!tried) {
        tried = 1;
        handle = dlopen(NULL, RTLD_LAZY|RTLD_GLOBAL|RTLD_NOLOAD);
        if(handle && !dlsym(handle, "Py_IsInitialized"))
            handle = NULL;
    }
    return handle;
}

#define PRE_INIT                                              \
    if(1) {                                                   \
        lib->w.lib = libpython_host_handle();                 \
        if(lib->w.lib)                                        \
            lib->path = box_strdup("(host interpreter)");     \
        else {                                                \
            void* h = dlopen(libpythonName, RTLD_LAZY|RTLD_GLOBAL); \
            if(h) {                                           \
                lib->w.lib = h;                               \
                lib->path = box_strdup(libpythonName);        \
            }                                                 \
        }                                                     \
    } else
#else
#define PRE_INIT
#endif

// Weak: an extension only needs the subset of the API it actually calls.
#include "wrappedlib_init.h"

// Type/method patching.

void py_patch_type(void* type);
void py_patch_one_method(void* method);
void py_patch_methods(void* methods);
void* py_guest_callback(void* fnc, int int_return);
void py_type_make_writable(void* type);
void py_type_fix_offsets(void* type);
void py_type_prepare_vectorcall(void* type);
void py_patch_module_def(void* def);
void py_bridge_capsule(const char* name, void* api);

#include <dlfcn.h>

// Resolve the real entry point through the host handle.
static void* libpy_real(const char* name)
{
    void* f = libpy_handle ? dlsym(libpy_handle, name) : NULL;
    if(!f)
        f = GetNativeSymbolUnversioned(NULL, name);
    return f;
}

EXPORT void* my__PyThreadState_UncheckedGet(x64emu_t* emu)
{
    (void)emu;
    static void* (*real)(void) = NULL;
    if(!real) {
        real = libpy_real("_PyThreadState_UncheckedGet");
        if(!real) real = libpy_real("PyThreadState_GetUnchecked");
    }
    return real();
}

EXPORT int my_PyType_Ready(x64emu_t* emu, void* type)
{
    (void)emu;
    static int (*real)(void*) = NULL;
    if(!real) real = (int (*)(void*))libpy_real("PyType_Ready");
    // Slots are classified individually: guest pointers are trampolined, native ones left alone.
    // Static types sit in GNU_RELRO, so make them writable first.
    py_type_make_writable(type);
    // Rebase tp_base and friends before PyType_Ready walks them.
    py_type_fix_offsets(type);
    py_type_prepare_vectorcall(type);
    // Ready first; patching before would hide the guest pointers from PyType_Ready.
    int ret = real(type);
    py_patch_type(type);
    return ret;
}

EXPORT int my_PyModule_AddType(x64emu_t* emu, void* module, void* type)
{
    (void)emu;
    static int (*real)(void*, void*) = NULL;
    if(!real) real = (int (*)(void*, void*))libpy_real("PyModule_AddType");
    py_type_make_writable(type);
    py_type_fix_offsets(type);
    int ret = real(module, type);
    if(type)
        py_patch_type(type);
    return ret;
}

EXPORT void* my_PyCapsule_New(x64emu_t* emu, void* pointer, const char* name, void* destructor)
{
    (void)emu;
    static void* (*real)(void*, const char*, void*) = NULL;
    if(!real) real = (void* (*)(void*, const char*, void*))libpy_real("PyCapsule_New");
    if(destructor)
        destructor = py_guest_callback(destructor, 0);
    return real(pointer, name, destructor);
}

EXPORT long my_PyUnstable_Eval_RequestCodeExtraIndex(x64emu_t* emu, void* free_extra)
{
    (void)emu;
    static long (*real)(void*) = NULL;
    if(!real) real = (long (*)(void*))libpy_real("PyUnstable_Eval_RequestCodeExtraIndex");
    return real(py_guest_callback(free_extra, 0));
}

EXPORT int my_PyModule_AddFunctions(x64emu_t* emu, void* module, void* methods)
{
    (void)emu;
    static int (*real)(void*, void*) = NULL;
    if(!real) real = (int (*)(void*, void*))libpy_real("PyModule_AddFunctions");
    if(methods)
        py_patch_methods(methods);
    return real(module, methods);
}

EXPORT void* my_PyType_FromSpec(x64emu_t* emu, void* spec)
{
    (void)emu;
    static void* (*real)(void*) = NULL;
    if(!real) real = (void* (*)(void*))libpy_real("PyType_FromSpec");
    void* t = real(spec);
    if(t)
        py_patch_type(t);   // the spec path builds the type itself; patch the result
    return t;
}

EXPORT void* my_PyType_FromSpecWithBases(x64emu_t* emu, void* spec, void* bases)
{
    (void)emu;
    static void* (*real)(void*, void*) = NULL;
    if(!real) real = (void* (*)(void*, void*))libpy_real("PyType_FromSpecWithBases");
    void* t = real(spec, bases);
    if(t)
        py_patch_type(t);
    return t;
}

// pybind11 and Cython create types through these too; patch them the same way.
EXPORT void* my_PyType_FromModuleAndSpec(x64emu_t* emu, void* module, void* spec, void* bases)
{
    (void)emu;
    static void* (*real)(void*, void*, void*) = NULL;
    if(!real) real = (void* (*)(void*, void*, void*))libpy_real("PyType_FromModuleAndSpec");
    void* t = real(module, spec, bases);
    if(t) {
        py_type_fix_offsets(t);
        py_patch_type(t);
    }
    return t;
}

EXPORT void* my_PyType_FromMetaclass(x64emu_t* emu, void* metaclass, void* module, void* spec, void* bases)
{
    (void)emu;
    static void* (*real)(void*, void*, void*, void*) = NULL;
    if(!real) real = (void* (*)(void*, void*, void*, void*))libpy_real("PyType_FromMetaclass");
    void* t = real(metaclass, module, spec, bases);
    if(t) {
        py_type_fix_offsets(t);
        py_patch_type(t);
    }
    return t;
}

// Patch a heap PyMethodDef before the interpreter takes ownership of it.
EXPORT void* my_PyCMethod_New(x64emu_t* emu, void* def, void* self, void* module, void* defining_class)
{
    (void)emu;
    static void* (*real)(void*, void*, void*, void*) = NULL;
    if(!real) real = (void* (*)(void*, void*, void*, void*))libpy_real("PyCMethod_New");
    if(def)
        py_patch_one_method(def);
    return real(def, self, module, defining_class);
}

// Patch the module's method table before creation.
EXPORT void* my_PyModule_Create2(x64emu_t* emu, void* def, int apiver)
{
    (void)emu;
    static void* (*real)(void*, int) = NULL;
    if(!real) real = (void* (*)(void*, int))libpy_real("PyModule_Create2");
    if(def)
        py_patch_module_def(def);
    return real(def, apiver);
}

// Bridge the native function pointers in an imported C-API capsule.
EXPORT void* my_PyCapsule_Import(x64emu_t* emu, const char* name, int no_block)
{
    (void)emu;
    static void* (*real)(const char*, int) = NULL;
    if(!real) real = (void* (*)(const char*, int))libpy_real("PyCapsule_Import");
    void* api = real(name, no_block);
    if(api)
        py_bridge_capsule(name, api);
    return api;
}

// NumPy's capsule is unnamed; py_bridge_capsule identifies it by its owner.
EXPORT void* my_PyCapsule_GetPointer(x64emu_t* emu, void* capsule, const char* name)
{
    (void)emu;
    static void* (*real)(void*, const char*) = NULL;
    static const char* (*get_name)(void*) = NULL;
    if(!real) real = (void* (*)(void*, const char*))libpy_real("PyCapsule_GetPointer");
    if(!get_name) get_name = (const char* (*)(void*))libpy_real("PyCapsule_GetName");
    void* api = real(capsule, name);
    if(api) {
        const char* stored = get_name ? get_name(capsule) : NULL;
        py_bridge_capsule(name ? name : stored, api);
    }
    return api;
}
""")
        # Native types the guest can name directly.
        f.write("\nconst char* libpython_type_data_names[] = {\n")
        for name in sorted(type_entries):
            f.write('    "%s",\n' % name)
        f.write("    NULL\n};\n")

    if not args.quiet:
        sys.stderr.write("generated %d symbols (%d declarations skipped) in %s.c/_private.h\n"
                         % (len(entries), len(skipped), out_prefix))
        for name, ret, argstr in skipped[:10]:
            sys.stderr.write("  skipped: %s %s(%s)\n" % (ret, name, normalize_spaces(argstr)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
