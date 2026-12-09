# SPDX-License-Identifier: MIT
"""Route ctypes loads of x86_64 libraries through libbox64.

PyTorch loads dependencies with ``ctypes.CDLL``, which CPython refuses for a foreign machine type.
``install()`` replaces ``CDLL``/``PyDLL`` with a version that sends x86_64 ELF objects to libbox64 and falls back to the original otherwise.
"""

import ctypes
import os
import struct

import libbox64

__all__ = ["install", "uninstall", "GuestCDLL", "is_x86_64_elf"]

_EM_X86_64 = 62

_orig_CDLL = ctypes.CDLL
_orig_PyDLL = ctypes.PyDLL
_orig_cdll = ctypes.cdll
_orig_pydll = ctypes.pydll
_installed = False


def is_x86_64_elf(path):
    if not isinstance(path, (str, bytes, os.PathLike)):
        return False
    try:
        with open(os.fspath(path), "rb") as f:
            hdr = f.read(20)
    except OSError:
        return False
    if len(hdr) < 20 or hdr[:4] != b"\x7fELF":
        return False
    byteorder = "little" if hdr[5] == 1 else "big"
    machine = struct.unpack_from("<H" if byteorder == "little" else ">H", hdr, 18)[0]
    return machine == _EM_X86_64


class GuestCDLL:
    def __init__(self, path, mode=0, handle=None, **kwargs):
        self._name = os.fspath(path) if path else None
        self._handle = handle
        self._lib = None
        # ctypes uses RTLD_NOW (2) for CDLL and RTLD_LOCAL unless RTLD_GLOBAL is asked
        flags = (mode & 0x100) | 0x2
        self._lib = libbox64.load_library(self._name, flags)

    @property
    def name(self):
        return self._name

    def __getattr__(self, name):
        if name.startswith("_"):
            raise AttributeError(name)
        return self._lib[name]

    def __getitem__(self, name):
        return self._lib[name]

    def close(self):
        if self._lib is not None:
            self._lib.close()
            self._lib = None

    def __repr__(self):
        return "<GuestCDLL %r>" % (self._name,)


def _patched_cdll(name=None, mode=0, handle=None, use_errno=False, use_last_error=False,
                  winmode=None):
    if name is not None and is_x86_64_elf(name):
        return GuestCDLL(name, mode)
    return _orig_CDLL(name, mode, handle, use_errno, use_last_error, winmode)


def _patched_pydll(name=None, mode=0, handle=None, use_errno=False, use_last_error=False,
                   winmode=None):
    if name is not None and is_x86_64_elf(name):
        return GuestCDLL(name, mode)
    return _orig_PyDLL(name, mode, handle, use_errno, use_last_error, winmode)


def install():
    """Make ``ctypes.CDLL`` and ``ctypes.PyDLL`` x86_64-aware. Idempotent."""
    global _installed
    if _installed:
        return
    ctypes.CDLL = _patched_cdll
    ctypes.PyDLL = _patched_pydll
    ctypes.cdll = ctypes.LibraryLoader(_patched_cdll)
    ctypes.pydll = ctypes.LibraryLoader(_patched_pydll)
    _installed = True


def uninstall():
    global _installed
    if not _installed:
        return
    ctypes.CDLL = _orig_CDLL
    ctypes.PyDLL = _orig_PyDLL
    ctypes.cdll = _orig_cdll
    ctypes.pydll = _orig_pydll
    _installed = False
