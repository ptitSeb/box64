# SPDX-License-Identifier: MIT
"""FFI bridge to libbox64.

Load and call x86_64 shared libraries from a native Python, in-process::

    import libbox64
    libbox64.init()
    lib = libbox64.load_library("/path/to/x86_64/libsomething.so")
    print(lib["add"].call("iii", 2, 3))       # int add(int, int)

A signature is the return type letter followed by one letter per argument, using box64's RunFunctionFmt letters (i/u, I/U, l/L, p, w/W, c/C, f, d; v for void).
"""

import ctypes
import os
import struct

RTLD_LAZY = 1
RTLD_NOW = 2
RTLD_GLOBAL = 0x100
RTLD_LOCAL = 0

__all__ = [
    "Box64Error", "init", "fini", "is_init", "add_library_path",
    "load_library", "GuestLibrary", "GuestFunction",
    "RTLD_LAZY", "RTLD_NOW", "RTLD_GLOBAL", "RTLD_LOCAL",
]


class Box64Error(RuntimeError):
    pass


class _Runtime:
    __slots__ = ("lib",)

    def __init__(self, path):
        # PyDLL holds the GIL across the call; guest code re-enters the CPython C API and needs a valid thread state.
        # CDLL releases it and those calls crash.
        try:
            self.lib = ctypes.PyDLL(path)
        except OSError as e:
            raise Box64Error(
                "cannot load %r (%s); pass its path to init() or set $LIBBOX64_LIB"
                % (path, e)) from None
        L = self.lib
        L.libbox64_init.restype = ctypes.c_int
        L.libbox64_init.argtypes = []
        L.libbox64_fini.restype = None
        L.libbox64_fini.argtypes = []
        L.libbox64_is_init.restype = ctypes.c_int
        L.libbox64_is_init.argtypes = []
        L.libbox64_add_library_path.restype = ctypes.c_int
        L.libbox64_add_library_path.argtypes = [ctypes.c_char_p]
        L.libbox64_dlopen.restype = ctypes.c_void_p
        L.libbox64_dlopen.argtypes = [ctypes.c_char_p, ctypes.c_int]
        L.libbox64_dlclose.restype = ctypes.c_int
        L.libbox64_dlclose.argtypes = [ctypes.c_void_p]
        L.libbox64_dlsym.restype = ctypes.c_void_p
        L.libbox64_dlsym.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        L.libbox64_error.restype = ctypes.c_char_p
        L.libbox64_error.argtypes = []
        L.libbox64_call.restype = ctypes.c_int
        L.libbox64_call.argtypes = [
            ctypes.c_void_p, ctypes.c_char_p,
            ctypes.POINTER(ctypes.c_uint64),
            ctypes.POINTER(ctypes.c_uint64),
            ctypes.POINTER(ctypes.c_double),
        ]

    def error(self):
        msg = self.lib.libbox64_error()
        return msg.decode("utf-8", "replace") if msg else "unknown error"


_runtime = None
_hooks_installed = False


def _find_library(path=None):
    if path:
        return path
    env = os.environ.get("LIBBOX64_LIB")
    if env:
        return env
    for candidate in (
        os.path.join(os.getcwd(), "libbox64.so"),
        "/usr/local/lib/libbox64.so",
        "/usr/local/lib64/libbox64.so",
        "/usr/lib/libbox64.so",
        "/usr/lib64/libbox64.so",
    ):
        if os.path.exists(candidate):
            return candidate
    # Fall back to the loader (ldconfig, LD_LIBRARY_PATH, ...).
    return "libbox64.so"


def _install_import_hooks():
    global _hooks_installed
    import libbox64_importer
    import libbox64_ctypes
    libbox64_importer.install()
    libbox64_ctypes.install()
    _hooks_installed = True


def _remove_import_hooks():
    global _hooks_installed
    if not _hooks_installed:
        return
    import libbox64_importer
    import libbox64_ctypes
    libbox64_importer.uninstall()
    libbox64_ctypes.uninstall()
    _hooks_installed = False


def init(path=None, install_hooks=True):
    """Load libbox64.so, initialize the runtime and install the import hooks.

    *path* is the library path, or from $LIBBOX64_LIB.
    Pass ``install_hooks=False`` to skip the hooks.
    Calling this more than once is harmless.
    """
    global _runtime
    if _runtime is not None:
        if install_hooks and not _hooks_installed:
            _install_import_hooks()
        return _runtime
    _runtime = _Runtime(_find_library(path))
    if _runtime.lib.libbox64_init() != 0:
        err = _runtime.error()
        _runtime = None
        raise Box64Error(err)
    if install_hooks:
        _install_import_hooks()
    return _runtime


def fini():
    global _runtime
    if _runtime is not None:
        _remove_import_hooks()
        _runtime.lib.libbox64_fini()
        _runtime = None


def is_init():
    return _runtime is not None


def add_library_path(path):
    rt = _runtime or init()
    if rt.lib.libbox64_add_library_path(os.fsencode(path)) != 0:
        raise Box64Error(rt.error())


class GuestFunction:
    __slots__ = ("address", "name", "_library")

    def __init__(self, address, name=None, *, library=None):
        self.address = address
        self.name = name
        self._library = library

    def __repr__(self):
        return "<GuestFunction %s @0x%x>" % (self.name or "?", self.address)

    def call(self, signature, *args):
        """Call with a signature like "iip" for ``int f(int, void*)``."""
        if self._library is not None and self._library.handle is None:
            raise Box64Error("library is closed: %r" % (self._library.path,))
        rt = _runtime or init()
        if len(args) != len(signature) - 1:
            raise TypeError(
                "%s: signature %r expects %d arguments, got %d"
                % (self.name or "guest function", signature,
                   len(signature) - 1, len(args)))
        keepalive = []
        values = (_make_args(signature[1:], args, keepalive))
        n = len(values)
        arr = (ctypes.c_uint64 * n)(*values) if n else (ctypes.c_uint64 * 1)()
        ret = ctypes.c_uint64(0)
        dret = ctypes.c_double(0.0)
        rc = rt.lib.libbox64_call(
            ctypes.c_void_p(self.address),
            signature.encode("ascii"),
            arr, ctypes.byref(ret), ctypes.byref(dret))
        if rc != 0:
            raise Box64Error(rt.error())
        rtype = signature[0]
        if rtype in ("f", "d"):
            return dret.value
        if rtype == "v":
            return None
        v = ret.value
        # box64 returns the full RAX; truncate/sign-extend like the C ABI does.
        if rtype == "i":
            v &= 0xFFFFFFFF
            return v - 0x100000000 if v & 0x80000000 else v
        if rtype == "w":
            v &= 0xFFFF
            return v - 0x10000 if v & 0x8000 else v
        if rtype == "c":
            v &= 0xFF
            return v - 0x100 if v & 0x80 else v
        if rtype == "u":
            return v & 0xFFFFFFFF
        if rtype == "W":
            return v & 0xFFFF
        if rtype == "C":
            return v & 0xFF
        if rtype in ("I", "l"):
            return v - 0x10000000000000000 if v & 0x8000000000000000 else v
        return v

    def __call__(self, *args):
        """Convenience call: all arguments are pointers/uint64, result is uint64."""
        return self.call("p" + "p" * len(args), *args)


class GuestLibrary:
    __slots__ = ("path", "handle")

    def __init__(self, path, flags=RTLD_NOW | RTLD_GLOBAL):
        rt = _runtime or init()
        handle = rt.lib.libbox64_dlopen(os.fsencode(path), flags)
        if not handle:
            raise Box64Error("cannot load %r: %s" % (path, rt.error()))
        self.path = path
        self.handle = handle

    def symbol(self, name):
        if self.handle is None:
            raise Box64Error("library is closed: %r" % (self.path,))
        rt = _runtime or init()
        addr = rt.lib.libbox64_dlsym(self.handle, name.encode("ascii"))
        if not addr:
            raise Box64Error("cannot find %r in %r: %s"
                             % (name, self.path, rt.error()))
        return GuestFunction(addr, name, library=self)

    def __getitem__(self, name):
        return self.symbol(name)

    def close(self):
        if self.handle:
            rt = _runtime or init()
            if rt.lib.libbox64_dlclose(self.handle) != 0:
                raise Box64Error(rt.error())
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()
        return False

    def __repr__(self):
        return "<GuestLibrary %r>" % (self.path,)


def load_library(path, flags=RTLD_NOW | RTLD_GLOBAL):
    return GuestLibrary(path, flags)


def _pointer_value(value):
    if value is None:
        return 0
    if isinstance(value, ctypes.c_void_p):
        return value.value or 0
    if isinstance(value, ctypes.c_char_p):
        return ctypes.cast(value, ctypes.c_void_p).value or 0
    if isinstance(value, ctypes._SimpleCData):
        return int(value.value) & 0xFFFFFFFFFFFFFFFF
    if isinstance(value, ctypes._Pointer):
        return ctypes.cast(value, ctypes.c_void_p).value or 0
    if isinstance(value, (bytes, bytearray, str)):
        return None
    return int(value) & 0xFFFFFFFFFFFFFFFF


def _make_args(signature, args, keepalive):
    values = []
    for letter, value in zip(signature, args):
        if letter in ("f", "d"):
            d = struct.unpack("<Q", struct.pack("<d", float(value)))[0]
            values.append(d & 0xFFFFFFFFFFFFFFFF)
        elif letter in ("p", "P"):
            if isinstance(value, (bytes, bytearray)):
                buf = ctypes.create_string_buffer(bytes(value))
                keepalive.append(buf)
                values.append(ctypes.cast(buf, ctypes.c_void_p).value or 0)
            elif isinstance(value, str):
                buf = ctypes.create_string_buffer(value.encode())
                keepalive.append(buf)
                values.append(ctypes.cast(buf, ctypes.c_void_p).value or 0)
            elif isinstance(value, ctypes.c_char_p) and value.value is not None:
                buf = ctypes.create_string_buffer(value.value)
                keepalive.append(buf)
                values.append(ctypes.cast(buf, ctypes.c_void_p).value or 0)
            else:
                values.append(_pointer_value(value))
        else:
            values.append(int(value) & 0xFFFFFFFFFFFFFFFF)
    return values
