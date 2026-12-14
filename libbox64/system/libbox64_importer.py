# SPDX-License-Identifier: MIT
"""Import hook for x86_64 CPython extension modules.

CPython refuses a module built for another machine, so the x86_64 suffix is recognized here, loaded through libbox64 and its ``PyInit_<name>`` is called.
Install once before importing::

    import libbox64_importer
    libbox64_importer.install()
    import my_extension
"""

import ctypes
import importlib.abc
import importlib.machinery
import importlib.util
import os
import sys

import libbox64

# .cpython-314-x86_64-linux-gnu.so, derived from the running interpreter's own suffix
_HOST_SUFFIX = importlib.machinery.EXTENSION_SUFFIXES[0]
_parts = _HOST_SUFFIX.split("-")
X86_64_SUFFIX = "-".join(_parts[:2] + ["x86_64"] + _parts[3:])

__all__ = ["install", "uninstall", "X86_64_SUFFIX", "Loader", "Finder"]

def _take_pyobject(addr):
    """Turn a new C reference into a Python reference."""
    obj = ctypes.cast(ctypes.c_void_p(addr), ctypes.py_object).value
    decref = ctypes.pythonapi.Py_DecRef
    decref.restype = None
    decref.argtypes = [ctypes.c_void_p]
    decref(addr)
    return obj


def _type_name(addr):
    """Read tp_name of the object at addr without taking a reference to it."""
    try:
        ob_type = ctypes.c_void_p.from_address(addr + ctypes.sizeof(ctypes.c_void_p)).value
        if not ob_type:
            return None
        name = ctypes.c_char_p.from_address(ob_type + 24).value
        return name.decode() if name else None
    except (ValueError, OSError):
        return None


# PEP 489: PyInit_ returns a module definition.
# Importlib calls exec_module after publishing the newly created module in sys.modules.
def _module_from_def(ptr, spec):
    api = ctypes.pythonapi.PyModule_FromDefAndSpec2
    api.restype = ctypes.c_void_p
    api.argtypes = [ctypes.c_void_p, ctypes.py_object, ctypes.c_int]
    libbox64._runtime.lib.libbox64_patch_module_def(ctypes.c_void_p(ptr))
    addr = api(ptr, spec, 1013)
    if not addr:
        raise ImportError("%s: PyModule_FromDefAndSpec2 failed" % spec.name)
    return _take_pyobject(addr)


class Loader:
    def __init__(self, path):
        self.path = path
        self.library = None
        self.module_def = None

    def create_module(self, spec):
        name = spec.name.rpartition(".")[2]
        init_name = "PyInit_" + name
        # RTLD_LOCAL: an extension module is not in the global symbol scope
        self.library = libbox64.load_library(
            self.path, libbox64.RTLD_NOW | libbox64.RTLD_LOCAL)
        init = self.library[init_name]
        module_ptr = init.call("p")
        if not module_ptr:
            raise ImportError("%s: %s() returned NULL" % (self.path, init_name))
        if _type_name(module_ptr) != "moduledef":
            return _take_pyobject(module_ptr)
        self.module_def = module_ptr
        return _module_from_def(module_ptr, spec)

    def exec_module(self, module):
        if self.module_def is None:
            return
        api = ctypes.pythonapi.PyModule_ExecDef
        api.restype = ctypes.c_int
        api.argtypes = [ctypes.py_object, ctypes.c_void_p]
        if api(module, self.module_def) < 0:
            raise ImportError("%s: PyModule_ExecDef failed" % module.__name__)
        self.module_def = None


class Finder(importlib.abc.MetaPathFinder):
    def find_spec(self, fullname, path=None, target=None):
        tail = fullname.rpartition(".")[2]
        for entry in (path if path is not None else sys.path):
            if not isinstance(entry, str):
                continue
            stem = os.path.join(entry, tail)
            if os.path.isfile(stem + _HOST_SUFFIX):
                return None
            candidate = stem + X86_64_SUFFIX
            if not os.path.isfile(candidate):
                candidate = stem + ".abi3.so"
                if not os.path.isfile(candidate):
                    candidate = stem + ".so"
                try:
                    with open(candidate, "rb") as extension:
                        header = extension.read(20)
                except OSError:
                    continue
                if not (header[:6] == b"\x7fELF\x02\x01" and header[18:20] == b"\x3e\x00"):
                    return None
            return importlib.util.spec_from_file_location(
                fullname, candidate, loader=Loader(candidate))
        return None


_finder = None


def install(prepend=True):
    """Install the finder in sys.meta_path. Safe to call more than once."""
    global _finder
    if _finder is not None:
        return _finder
    _finder = Finder()
    if prepend:
        sys.meta_path.insert(0, _finder)
    else:
        sys.meta_path.append(_finder)
    return _finder


def uninstall():
    global _finder
    if _finder is not None:
        try:
            sys.meta_path.remove(_finder)
        except ValueError:
            pass
        _finder = None
