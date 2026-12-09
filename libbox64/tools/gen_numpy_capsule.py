#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generate the bridge table for NumPy's C-API capsule.

NumPy publishes its C API as an array of function pointers; the installed headers declare each entry's prototype and index, and the table lets libbox64 register a bridge with the right wrapper.
Shapes box64 cannot marshal are skipped.

Usage:
    gen_numpy_capsule.py --numpy-include <numpy/_core/include/numpy> \\
                         --output libbox64/src/libpython_numpy_api.h
"""

import argparse
import os
import re
import sys

POINTER = "p"

SCALARS = {
    "int": "i",
    "unsigned": "u",
    "unsigned int": "u",
    "signed int": "i",
    "char": "c",
    "unsigned char": "C",
    "signed char": "c",
    "short": "w",
    "unsigned short": "W",
    "long": "l",
    "unsigned long": "L",
    "long long": "I",
    "unsigned long long": "U",
    "size_t": "L",
    "Py_ssize_t": "l",
    "npy_intp": "l",
    "npy_uintp": "L",
    "npy_int32": "i",
    "npy_uint32": "u",
    "npy_int64": "I",
    "npy_uint64": "U",
    "npy_bool": "C",
    "npy_datetime": "I",     # a typedef for a 64bit int
    "NPY_ORDER": "i",        # an enum
    "NPY_CASTING": "i",
    "NPY_SCALARKIND": "i",
    "NPY_CLIPMODE": "i",
    "NPY_SORTKIND": "i",
    "NPY_SELECTKIND": "i",
    "NPY_DATETIMEUNIT": "i",
    "NPY_SEARCHSIDE": "i",
    "NPY_ARRAYMETHOD_FLAGS": "i",
    "float": "f",
    "double": "d",
}

# A macro line pair: the body is (*(RET (*)(ARGS)) PyArray_API[N]) -- the table name differs between the two headers, and there are two spellings for the dtype sub-table.
ENTRY_RE = re.compile(
    r"#define\s+(?P<name>\w+)\s*\\\n"
    r"\s*\(\*\(\s*(?P<ret>.+?)\s*\(\*\)\s*\((?P<args>.*?)\)\s*\)\s*\\\n"
    r"\s*(?P<table>Py\w*_API)(?:\s*\+\s*(?P<base>\d+))?\[(?P<index>\d+)\]\)",
    re.S)

def normalize(t):
    """Collapse whitespace, drop const/restrict/__attribute__, drop parameter names."""
    t = re.sub(r"__attribute__\s*\(\(.*?\)\)", " ", t)
    t = re.sub(r"\b(const|restrict|volatile|register|NPY_UNUSED\s*\(\w+\))\b", " ", t)
    t = add_parameter_name_space(t)
    return " ".join(t.split())


def add_parameter_name_space(t):
    """'PyObject *obj' -> 'PyObject *', 'int n' -> 'int'."""
    t = t.strip()
    # an array parameter is a pointer
    if t.endswith("[]"):
        t = t[:-2] + "*"
    # drop a trailing identifier that is a parameter name (not part of the type)
    m = re.match(r"^(.*?[\s*])([A-Za-z_]\w*)$", t)
    if m and not m.group(1).strip().endswith("::"):
        head = m.group(1).strip()
        # only when the head still looks like a type: it must name a known type or end in a pointer, otherwise the "name" is part of the type (e.g. 'unsigned long')
        if head.endswith("*") or head.split()[-1] in KNOWN_TYPES or head in KNOWN_TYPES:
            return head
    return t


# Types that are a complete type name on their own, used to decide whether a trailing word is a parameter name.
KNOWN_TYPES = set(SCALARS) | {
    "void", "PyObject", "PyArrayObject", "PyArray_Descr", "PyArray_Dims", "PyArray_Chunk",
    "PyArray_ArrFuncs", "PyArray_DescrProto", "PyArray_DTypeMeta", "PyArrayDTypeMeta_Spec",
    "PyArrayMethod_Spec", "PyArrayMethod_TranslateGivenDescriptors",
    "PyArrayMethod_TranslateLoopDescriptors", "PyArray_VectorUnaryFunc",
    "PyArray_StringDTypeObject", "PyArrayMultiIterObject", "PyArrayIterObject",
    "PyUFuncObject", "PyUFuncGenericFunction", "NpyIter", "NpyIter_IterNextFunc",
    "NpyIter_GetMultiIndexFunc", "PyTypeObject", "FILE", "npy_string_allocator",
    "npy_packed_static_string", "npy_static_string", "npy_datetimestruct",
    "PyArray_DatetimeMetaData", "npy_stride_sort_item", "char",
}


def type_letter(t, table):
    """The wrapper letter for one argument type, or None when it cannot be marshalled."""
    t = normalize(t)
    if not t:
        return None
    if t == "...":
        return None                     # variadic: the wrapper cannot forward these
    if "*" in t:
        return POINTER                 # every pointer is passed the same way
    if t in table:
        return table[t]
    return None


def build_signature(ret, args, table):
    r = normalize(ret)
    if "*" in r:
        rletter = POINTER
    else:
        rletter = table.get(r)
    if rletter is None:
        return None
    letters = []
    args = args.strip()
    if args and normalize(args) != "void":
        # split on top-level commas (there are no nested parens in these prototypes)
        for a in args.split(","):
            l = type_letter(a, SCALARS)
            if l is None:
                return None
            letters.append(l)
    # The wrapper table spells a no-argument prototype with the 'v' placeholder.
    return rletter + "F" + ("".join(letters) if letters else "v")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--numpy-include", required=True)
    ap.add_argument("--output", required=True)
    args = ap.parse_args()

    tables = [
        ("__multiarray_api.h", "PyArray_API", "numpy_array_api_entries", "PyArray_API"),
        ("__ufunc_api.h", "PyUFunc_API", "numpy_ufunc_api_entries", "PyUFunc_API"),
    ]

    entries = {}        # table -> [(index, name, signature)]
    skipped = []
    all_sigs = set()
    for fname, table, cname, capsule in tables:
        path = os.path.join(args.numpy_include, fname)
        if not os.path.exists(path):
            sys.stderr.write("error: %s not found\n" % path)
            return 1
        src = open(path, encoding="utf-8", errors="replace").read()
        out = []
        for m in ENTRY_RE.finditer(src):
            if m.group("table") != table:
                continue
            idx = int(m.group("index")) + int(m.group("base") or 0)
            sig = build_signature(m.group("ret"), m.group("args"), SCALARS)
            if sig is None:
                skipped.append((table, idx, m.group("name")))
                continue
            out.append((idx, m.group("name"), sig))
            all_sigs.add(sig)
        out.sort()
        entries[table] = out

    if not all_sigs:
        sys.stderr.write("error: no capsule entry found\n")
        return 1

    os.makedirs(os.path.dirname(os.path.abspath(args.output)) or ".", exist_ok=True)
    with open(args.output, "w") as f:
        f.write("// SPDX-License-Identifier: MIT\n")
        f.write("// Generated by libbox64/tools/gen_numpy_capsule.py -- do not edit.\n")
        f.write("// One entry per NumPy C-API table slot: index, name, wrapper signature.\n")
        f.write("#ifndef __LIBPYTHON_NUMPY_API_H_\n#define __LIBPYTHON_NUMPY_API_H_\n\n")
        f.write("typedef struct numpy_api_entry_s {\n")
        f.write("    int         index;\n")
        f.write("    const char* name;\n")
        f.write("    const char* sig;\n")
        f.write("} numpy_api_entry_t;\n\n")
        for table, cname, capsule in [(t[1], t[2], t[3]) for t in tables]:
            f.write("// %s (capsule %s)\n" % (table, capsule))
            f.write("static const numpy_api_entry_t %s[] = {\n" % cname)
            for idx, name, sig in entries[table]:
                f.write('    { %d, "%s", "%s" },\n' % (idx, name, sig))
            f.write("};\n\n")
        # Wrapper function per signature, so libpython_slots.c can resolve one by name.
        # The names are the wrapper identifiers from the generated wrapper table (wrapper.h must already be included).
        f.write("typedef struct numpy_wrapper_entry_s {\n")
        f.write("    const char* sig;\n")
        f.write("    wrapper_t   w;\n")
        f.write("} numpy_wrapper_entry_t;\n\n")
        f.write("static const numpy_wrapper_entry_t numpy_wrappers[] = {\n")
        for sig in sorted(all_sigs):
            f.write('    { "%s", %s },\n' % (sig, sig))
        f.write("};\n\n")
        f.write("#endif\n")

    if skipped:
        sys.stderr.write("skipped %d entries (signature not marshallable):\n" % len(skipped))
        for table, idx, name in skipped[:15]:
            sys.stderr.write("  %s[%d] %s\n" % (table, idx, name))
    sys.stderr.write("generated %d multiarray + %d ufunc entries (%d signatures) in %s\n"
                     % (len(entries["PyArray_API"]), len(entries["PyUFunc_API"]),
                        len(all_sigs), args.output))
    return 0


if __name__ == "__main__":
    sys.exit(main())
