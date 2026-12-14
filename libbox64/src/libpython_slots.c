// SPDX-License-Identifier: MIT
// Native -> guest trampolines for the CPython C API.
//
// Extension modules put x86_64 pointers in type slots, method tables and getsets.
// This file replaces them with runtime-generated stubs of the right signature, deduplicated per (signature, guest address).

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <dlfcn.h>
#include <sys/mman.h>

#include "debug.h"
#include "box64context.h"
#include "elfloader.h"
#include "elfs/elfloader_private.h"
#include "x64emu.h"
#include "callback.h"
#include "custommem.h"
#include "hostmaps.h"
#include "alternate.h"
#include "bridge.h"
#include "wrapper.h"
// Generated NumPy C-API bridge table.
#include "libpython_numpy_api.h"

// Minimal mirrors of the CPython structs we walk, field order matches CPython 3.9+ on 64-bit up to tp_vectorcall.

typedef struct py_object_s {
    intptr_t ob_refcnt;
    void* ob_type;
} py_object_t;

// PyTypeObject starts with a PyVarObject (PyObject + ob_size), not a PyObject.
typedef struct py_var_object_s {
    py_object_t ob_base;
    intptr_t ob_size;
} py_var_object_t;

typedef struct py_methoddef_s {
    const char* ml_name;
    void* ml_meth;
    int ml_flags;
    const char* ml_doc;
} py_methoddef_t;

typedef struct py_getsetdef_s {
    const char* name;
    void* get;
    void* set;
    const char* doc;
    void* closure;
} py_getsetdef_t;

typedef struct py_number_methods_s {
    void* nb_add;
    void* nb_subtract;
    void* nb_multiply;
    void* nb_remainder;
    void* nb_divmod;
    void* nb_power;
    void* nb_negative;
    void* nb_positive;
    void* nb_absolute;
    void* nb_bool;
    void* nb_invert;
    void* nb_lshift;
    void* nb_rshift;
    void* nb_and;
    void* nb_xor;
    void* nb_or;
    void* nb_int;
    void* nb_float;
    void* nb_inplace_add;
    void* nb_inplace_subtract;
    void* nb_inplace_multiply;
    void* nb_inplace_remainder;
    void* nb_inplace_power;
    void* nb_inplace_lshift;
    void* nb_inplace_rshift;
    void* nb_inplace_and;
    void* nb_inplace_xor;
    void* nb_inplace_or;
    void* nb_floor_divide;
    void* nb_true_divide;
    void* nb_inplace_floor_divide;
    void* nb_inplace_true_divide;
    void* nb_index;
    void* nb_matrix_multiply;
    void* nb_inplace_matrix_multiply;
} py_number_methods_t;

typedef struct py_sequence_methods_s {
    void* sq_length;
    void* sq_concat;
    void* sq_repeat;
    void* sq_item;
    void* was_sq_slice;
    void* sq_ass_item;
    void* was_sq_ass_slice;
    void* sq_contains;
    void* sq_inplace_concat;
    void* sq_inplace_repeat;
} py_sequence_methods_t;

typedef struct py_mapping_methods_s {
    void* mp_length;
    void* mp_subscript;
    void* mp_ass_subscript;
} py_mapping_methods_t;

typedef struct py_buffer_procs_s {
    void* bf_getbuffer;
    void* bf_releasebuffer;
} py_buffer_procs_t;

typedef struct py_type_object_s py_type_object_t;
struct py_type_object_s {
    py_var_object_t ob_base;
    const char* tp_name;
    intptr_t tp_basicsize, tp_itemsize;
    void* tp_dealloc;
    intptr_t tp_vectorcall_offset;
    void* tp_getattr;
    void* tp_setattr;
    void* tp_as_async;
    void* tp_repr;
    py_number_methods_t* tp_as_number;
    py_sequence_methods_t* tp_as_sequence;
    py_mapping_methods_t* tp_as_mapping;
    void* tp_hash;
    void* tp_call;
    void* tp_str;
    void* tp_getattro;
    void* tp_setattro;
    py_buffer_procs_t* tp_as_buffer;
    unsigned long tp_flags;
    const char* tp_doc;
    void* tp_traverse;
    void* tp_clear;
    void* tp_richcompare;
    intptr_t tp_weaklistoffset;
    void* tp_iter;
    void* tp_iternext;
    py_methoddef_t* tp_methods;
    void* tp_members;
    py_getsetdef_t* tp_getset;
    py_type_object_t* tp_base;
    py_object_t* tp_dict;
    void* tp_descr_get;
    void* tp_descr_set;
    intptr_t tp_dictoffset;
    void* tp_init;
    void* tp_alloc;
    void* tp_new;
    void* tp_free;
    void* tp_is_gc;
    py_object_t* tp_bases;
    py_object_t* tp_mro;
    py_object_t* tp_cache;
    void* tp_subclasses;
    py_object_t* tp_weaklist;
    void* tp_del;
    unsigned int tp_version_tag;
    void* tp_finalize;
    void* tp_vectorcall;
};

// PyWrapperDescrObject: PyType_Ready copies the slot value into d_wrapped, and Python subclasses inherit slots from that copy, so it needs patching too.
typedef struct py_descr_object_s {
    py_object_t ob_base;
    py_type_object_t* d_type;
    py_object_t* d_name;
    py_object_t* d_qualname;
} py_descr_object_t;

typedef struct py_wrapper_descr_s {
    py_descr_object_t d_common;
    void* d_base;
    void* d_wrapped;
} py_wrapper_descr_t;

// PyModuleDef offsets, checked by _Static_assert below.
typedef struct py_moduledef_slot_s {
    int slot; // Py_mod_* id
    void* value;
} py_moduledef_slot_t;

typedef struct py_module_def_s {
    char header[64];
    py_methoddef_t* m_methods;
    py_moduledef_slot_t* m_slots;
    void* m_traverse;
    void* m_clear;
    void* m_free;
} py_module_def_t;

#define PY_METH_KEYWORDS 0x0002
#define PY_METH_FASTCALL 0x0080

typedef enum {
    SIG_VFp = 0, // destructor / freefunc:      void    f(PyObject*)
    SIG_VFpp,    // releasebufferproc:         void    f(PyObject*, Py_buffer*)
    SIG_PFp,     // unaryfunc:                  PyObject* f(PyObject*)
    SIG_PFpp,    // binaryfunc / objobjargproc: PyObject* f(PyObject*, PyObject*)
    SIG_PFppp,   // ternaryfunc:                PyObject* f(PyObject*, PyObject*, PyObject*)
    SIG_IFp,     // inquiry:                    int     f(PyObject*)
    SIG_IFpp,    // objobjproc:                 int     f(PyObject*, PyObject*)
    SIG_IFppp,   // objobjargproc-ish:          int     f(PyObject*, PyObject*, PyObject*)
    SIG_IFppi,   // getbufferproc:             int     f(PyObject*, Py_buffer*, int)
    SIG_LFp,     // lenfunc:                    Py_ssize_t f(PyObject*)
    SIG_PFpl,    // ssizeobjargproc:            PyObject* f(PyObject*, Py_ssize_t)
    SIG_IFplp,   // ssizeobjargproc (set):      int     f(PyObject*, Py_ssize_t, PyObject*)
    SIG_PFppi,   // richcmpfunc / fastcall:     PyObject* f(PyObject*, PyObject*, intptr_t)
    SIG_PFppLp,  // vectorcall:                 PyObject* f(PyObject*, PyObject* const*, size_t, PyObject*)
    SIG_IFppv,   // traverseproc:               int  f(PyObject*, visitproc, void*)
    SIG_COUNT
} pysig_t;

// The interpreter's `visit` callback is native but called from guest code; bridge it.
static void py_visit_bridge(void* visit)
{
    uintptr_t v = (uintptr_t)visit;
    if (!v || FindElfAddress(my_context, v) || isBridgeAddress(v) || hasAlternate((void*)v))
        return;
    uintptr_t br = AddCheckBridge(my_context->system, iFpp, (void*)v, 0, "libpython-visit");
    if (br)
        addAlternate((void*)v, (void*)br);
}

#define PY_TPFLAGS_HEAPTYPE        (1UL << 9)
#define PY_TPFLAGS_HAVE_VECTORCALL (1UL << 11)
#define PY_TPFLAGS_TYPE_SUBCLASS   (1UL << 31)

// A metaclass __init__ can install slots after type creation (torch's _TensorMeta sets tp_dealloc).
// Re-check the class when its tp_init stub returns; only guest slots are walked.
static void patch_type(py_type_object_t* t);

static void py_recheck_type(py_object_t* maybe_type)
{
    if (!maybe_type)
        return;
    py_type_object_t* t = (py_type_object_t*)maybe_type;
    py_type_object_t* meta = (py_type_object_t*)t->ob_base.ob_base.ob_type;
    if (!meta || !(meta->tp_flags & PY_TPFLAGS_TYPE_SUBCLASS))
        return; // not a class object
    if (!(t->tp_flags & PY_TPFLAGS_HEAPTYPE))
        return; // a static type is patched where it is readied
    void* probe[] = { t->tp_dealloc, t->tp_new, t->tp_init, t->tp_call, t->tp_repr };
    int guest = 0;
    for (unsigned i = 0; i < sizeof(probe) / sizeof(probe[0]); ++i)
        if (probe[i] && FindElfAddress(my_context, (uintptr_t)probe[i])) {
            guest = 1;
            break;
        }
    if (guest)
        patch_type(t);
}

#if !defined(ARM64) && !defined(RV64) && !defined(LA64)
#error "libbox64 dynamic trampolines are not implemented for this host"
#endif

extern const uintptr_t py_tramp_templates[16];

static void py_dispatch_vp(py_object_t* a, uintptr_t fn)
{
    RunFunctionFmt(fn, "p", a);
}

static void py_dispatch_vpp(py_object_t* a, void* b, uintptr_t fn)
{
    RunFunctionFmt(fn, "pp", a, b);
}

static py_object_t* py_dispatch_pp(py_object_t* a, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "p", a);
}

static py_object_t* py_dispatch_ppp(py_object_t* a, py_object_t* b, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "pp", a, b);
}

static py_object_t* py_dispatch_pppp(py_object_t* a, py_object_t* b, py_object_t* c, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "ppp", a, b, c);
}

static int py_dispatch_ip(py_object_t* a, uintptr_t fn)
{
    return (int)RunFunctionFmt(fn, "p", a);
}

static int py_dispatch_ipp(py_object_t* a, py_object_t* b, uintptr_t fn)
{
    return (int)RunFunctionFmt(fn, "pp", a, b);
}

static int py_dispatch_ippp(py_object_t* a, py_object_t* b, py_object_t* c, uintptr_t fn)
{
    int r = (int)RunFunctionFmt(fn, "ppp", a, b, c);
    if (r >= 0)
        py_recheck_type(a);
    return r;
}

static int py_dispatch_ippi(py_object_t* a, void* b, int flags, uintptr_t fn)
{
    return (int)RunFunctionFmt(fn, "ppi", a, b, flags);
}

static intptr_t py_dispatch_lp(py_object_t* a, uintptr_t fn)
{
    return (intptr_t)RunFunctionFmt(fn, "p", a);
}

static py_object_t* py_dispatch_ppl(py_object_t* a, intptr_t b, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "pl", a, b);
}

static int py_dispatch_iplp(py_object_t* a, intptr_t b, py_object_t* c, uintptr_t fn)
{
    return (int)RunFunctionFmt(fn, "plp", a, b, c);
}

static py_object_t* py_dispatch_pppi(py_object_t* a, py_object_t* b, py_object_t* c, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "ppp", a, b, c);
}

static py_object_t* py_dispatch_vc(py_object_t* a, py_object_t** b, uintptr_t c, py_object_t* d, uintptr_t fn)
{
    return (py_object_t*)RunFunctionFmt(fn, "ppLp", a, b, c, d);
}

static int py_dispatch_ipvp(py_object_t* a, py_object_t* b, py_object_t* c, uintptr_t fn)
{
    py_visit_bridge(b);
    return (int)RunFunctionFmt(fn, "ppp", a, b, c);
}

static const struct {
    int nargs;
    void* fn;
} py_dispatch[SIG_COUNT] = {
    [SIG_VFp] = { 1, py_dispatch_vp },
    [SIG_VFpp] = { 2, py_dispatch_vpp },
    [SIG_PFp] = { 1, py_dispatch_pp },
    [SIG_PFpp] = { 2, py_dispatch_ppp },
    [SIG_PFppp] = { 3, py_dispatch_pppp },
    [SIG_IFp] = { 1, py_dispatch_ip },
    [SIG_IFpp] = { 2, py_dispatch_ipp },
    [SIG_IFppp] = { 3, py_dispatch_ippp },
    [SIG_IFppi] = { 3, py_dispatch_ippi },
    [SIG_LFp] = { 1, py_dispatch_lp },
    [SIG_PFpl] = { 2, py_dispatch_ppl },
    [SIG_IFplp] = { 3, py_dispatch_iplp },
    [SIG_PFppi] = { 3, py_dispatch_pppi },
    [SIG_PFppLp] = { 4, py_dispatch_vc },
    [SIG_IFppv] = { 3, py_dispatch_ipvp },
};

typedef struct {
    const char* start;
    const char* end;
    size_t guest_off;
    size_t dispatch_off;
} py_stub_template_t;

static void py_stub_template(int nargs, py_stub_template_t* t)
{
    if (nargs < 1 || nargs > 4)
        nargs = 4;
    const uintptr_t* e = &py_tramp_templates[(nargs - 1) * 4];
    t->start = (const char*)e[0];
    t->end = t->start + e[1];
    t->guest_off = e[2];
    t->dispatch_off = e[3];
}

typedef struct py_stub_pool_s {
    unsigned char* base;
    size_t size;
    size_t used;
    struct py_stub_pool_s* next;
} py_stub_pool_t;

typedef struct {
    uintptr_t guest;
    void* stub;
} py_tramp_entry_t;

static py_stub_pool_t* py_pools;
static py_tramp_entry_t* py_entries[SIG_COUNT];
static int py_entry_count[SIG_COUNT];
static int py_entry_cap[SIG_COUNT];

static void* py_stub_alloc(size_t size)
{
    size = (size + 15) & ~(size_t)15;
    for (py_stub_pool_t* p = py_pools; p; p = p->next)
        if (p->size - p->used >= size) {
            void* ret = p->base + p->used;
            p->used += size;
            return ret;
        }
    size_t chunk = 64 * 1024;
    if (chunk < size)
        chunk = size;
    void* mem = mmap(NULL, chunk, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return NULL;
    py_stub_pool_t* p = malloc(sizeof(*p));
    if (!p) {
        munmap(mem, chunk);
        return NULL;
    }
    p->base = mem;
    p->size = chunk;
    p->used = size;
    p->next = py_pools;
    py_pools = p;
    return mem;
}

static py_tramp_entry_t* py_entry_add(pysig_t sig, uintptr_t guest, void* stub)
{
    int n = py_entry_count[sig];
    if (n == py_entry_cap[sig]) {
        int cap = py_entry_cap[sig] ? py_entry_cap[sig] * 2 : 64;
        py_tramp_entry_t* e = realloc(py_entries[sig], (size_t)cap * sizeof(*e));
        if (!e)
            return NULL;
        py_entries[sig] = e;
        py_entry_cap[sig] = cap;
    }
    py_entries[sig][n].guest = guest;
    py_entries[sig][n].stub = stub;
    py_entry_count[sig] = n + 1;
    return &py_entries[sig][n];
}

static py_tramp_entry_t* py_entry_for_stub(void* stub)
{
    for (int sig = 0; sig < SIG_COUNT; ++sig)
        for (int i = 0; i < py_entry_count[sig]; ++i)
            if (py_entries[sig][i].stub == stub)
                return &py_entries[sig][i];
    return NULL;
}

static void* py_tramp_for_guest(uintptr_t guest)
{
    for (int sig = 0; sig < SIG_COUNT; ++sig)
        for (int i = 0; i < py_entry_count[sig]; ++i)
            if (py_entries[sig][i].guest == guest)
                return py_entries[sig][i].stub;
    return NULL;
}

static int py_is_tramp(void* p)
{
    uintptr_t a = (uintptr_t)p;
    for (py_stub_pool_t* pool = py_pools; pool; pool = pool->next)
        if (a >= (uintptr_t)pool->base && a < (uintptr_t)pool->base + pool->used)
            return 1;
    return 0;
}

void py_tramp_fini(void)
{
    for (int sig = 0; sig < SIG_COUNT; ++sig) {
        free(py_entries[sig]);
        py_entries[sig] = NULL;
        py_entry_count[sig] = 0;
        py_entry_cap[sig] = 0;
    }
    while (py_pools) {
        py_stub_pool_t* next = py_pools->next;
        munmap(py_pools->base, py_pools->size);
        free(py_pools);
        py_pools = next;
    }
}

static wrapper_t py_wrapper_for(pysig_t sig)
{
    switch (sig) {
        case SIG_VFp: return vFp;
        case SIG_VFpp: return vFpp;
        case SIG_PFp: return pFp;
        case SIG_PFpp: return pFpp;
        case SIG_PFppp: return pFppp;
        case SIG_IFp: return iFp;
        case SIG_IFpp: return iFpp;
        case SIG_IFppp: return iFppp;
        case SIG_IFppi: return iFppi;
        case SIG_LFp: return lFp;
        case SIG_PFpl: return pFpl;
        case SIG_IFplp: return iFplp;
        case SIG_PFppi: return pFppi;
        case SIG_PFppLp: return pFppLp;
        case SIG_IFppv: return iFpp;
        default: return NULL;
    }
}

// Return the native stub for (sig, guest), allocating one on first use.
static void* py_tramp(pysig_t sig, uintptr_t guest)
{
    if (!guest)
        return NULL;
    for (int i = 0; i < py_entry_count[sig]; ++i)
        if (py_entries[sig][i].guest == guest)
            return py_entries[sig][i].stub;

    py_stub_template_t t;
    py_stub_template(py_dispatch[sig].nargs, &t);
    size_t size = (size_t)(t.end - t.start);
    void* stub = py_stub_alloc(size);
    if (!stub) {
        printf_log(LOG_NONE, "libbox64: cannot allocate a trampoline for %p\n", (void*)guest);
        return NULL;
    }
    memcpy(stub, t.start, size);
    memcpy((char*)stub + t.guest_off, &guest, sizeof(guest));
    uintptr_t dispatch = (uintptr_t)py_dispatch[sig].fn;
    memcpy((char*)stub + t.dispatch_off, &dispatch, sizeof(dispatch));
    __builtin___clear_cache((char*)stub, (char*)stub + size);

    if (!py_entry_add(sig, guest, stub))
        printf_log(LOG_NONE, "libbox64: cannot record a trampoline for %p\n", (void*)guest);

    // guest code can call the stub too, so give it a bridge
    wrapper_t w = py_wrapper_for(sig);
    if (w) {
        uintptr_t br = AddCheckBridge(my_context->system, w, stub, 0, "libpython-tramp");
        if (br)
            addCheckAlternate(stub, (void*)br);
    }
    return stub;
}

// Slots point at guest code (CPython needs a trampoline) or native code (guest calls need a bridge).
//
// Is off inside an executable section? PT_LOAD is too coarse; use the section headers.
static int py_elf_exec_offset(elfheader_t* owner, uintptr_t off)
{
    if (!owner || !owner->SHEntries._64 || !owner->numSHEntries)
        return 0;
    for (size_t i = 0; i < owner->numSHEntries; ++i) {
        const Elf64_Shdr* sh = &owner->SHEntries._64[i];
        if (!(sh->sh_flags & SHF_EXECINSTR) || !sh->sh_size)
            continue;
        if (off >= sh->sh_addr && off < sh->sh_addr + sh->sh_size)
            return 1;
    }
    return 0;
}

static uintptr_t py_resolve_slot(elfheader_t* owner, uintptr_t p)
{
    if (!owner || !p || p >= (uintptr_t)owner->raw_size)
        return 0;
    // already a live host address
    if (memExist(p))
        return 0;
    // a slot holds code: never rebase a string/table offset
    if (!py_elf_exec_offset(owner, p))
        return 0;
    uintptr_t addr = p + (uintptr_t)owner->delta;
    // the based address must still land in the same ELF
    if (FindElfAddress(my_context, addr) != owner)
        return 0;
    return addr;
}

// A heap type can hold an offset into another library; try every ELF and accept only a unique hit.
static uintptr_t py_resolve_any_elf(uintptr_t p)
{
    if (!p)
        return 0;
    uintptr_t found = 0;
    int hits = 0;
    for (int i = 0; i < my_context->elfsize; ++i) {
        elfheader_t* h = my_context->elfs[i];
        uintptr_t addr = py_resolve_slot(h, p);
        if (!addr)
            continue;
        if (++hits > 1)
            return 0; // ambiguous, refuse to guess
        found = addr;
    }
    return found;
}

// The type being patched, its native base (if any) and the owning ELF.
static py_type_object_t* current_type = NULL;
static py_type_object_t* current_native_base = NULL;
static elfheader_t* default_owner = NULL;

static int py_elf_data_offset(elfheader_t* owner, uintptr_t off)
{
    if (!owner || !owner->SHEntries._64 || !owner->numSHEntries)
        return 0;
    for (size_t i = 0; i < owner->numSHEntries; ++i) {
        const Elf64_Shdr* sh = &owner->SHEntries._64[i];
        if (!sh->sh_size || !(sh->sh_flags & SHF_ALLOC) || (sh->sh_flags & SHF_EXECINSTR))
            continue;
        if (off >= sh->sh_addr && off < sh->sh_addr + sh->sh_size)
            return 1;
    }
    return 0;
}

// Rebase a bare offset into owner; native and already-relocated pointers pass through.
static uintptr_t py_base_any(elfheader_t* owner, uintptr_t p)
{
    if (!owner || !p)
        return p;
    if (FindElfAddress(my_context, p) || memExist(p))
        return p;
    if (!py_elf_data_offset(owner, p))
        return p;
    uintptr_t addr = p + (uintptr_t)owner->delta;
    if (FindElfAddress(my_context, addr) != owner)
        return p;
    return addr;
}

// Host code (not in any guest ELF) whose page the kernel maps executable.
// getProtection() reports PROT_EXEC for guest pages too, so it cannot answer this alone.
static int py_is_host_code(uintptr_t p)
{
    if (!p || FindElfAddress(my_context, p) || isBridgeAddress(p))
        return 0;
    if (getProtection(p) & PROT_EXEC)
        return 1;
    return hostPageIsExec(p & ~(uintptr_t)(box64_pagesize - 1));
}

static void py_make_writable(void* p)
{
    if(!p || !box64_pagesize)
        return;
    uintptr_t page = (uintptr_t)p & ~(uintptr_t)(box64_pagesize - 1);
    if(!(getProtection(page) & PROT_WRITE)) {
        mprotect((void*)page, box64_pagesize, PROT_READ | PROT_WRITE);
        updateProtection(page, box64_pagesize, PROT_READ | PROT_WRITE);
    }
}

static void patch_slot(void** slot, pysig_t sig)
{
    if (!slot || !*slot)
        return;
    if (py_is_tramp(*slot))
        return;
    uintptr_t p = (uintptr_t)*slot;
    if (isBridgeAddress(p)) {
        void* native = GetNativeFnc(p);
        if (native && py_is_host_code((uintptr_t)native))
            *slot = native;
        return;
    }
    elfheader_t* owner = FindElfAddress(my_context, p);
    if (!owner) {
        // inherited from a native base: a host address, not an offset
        if (current_type && current_native_base) {
            size_t off = (size_t)((char*)slot - (char*)current_type);
            if (off + sizeof(void*) <= sizeof(py_type_object_t)
                && *(void**)((char*)current_native_base + off) == *slot)
                return;
        }
        // Try rebasing before the host-code test: a guest offset can land on the interpreter's (non-PIE) pages.
        // A static type only holds offsets into its own ELF, a heap type can hold offsets into another library.
        uintptr_t fixed = default_owner ? py_resolve_slot(default_owner, p)
                                        : py_resolve_any_elf(p);
        if (fixed) {
            p = fixed;
            py_make_writable(slot);
            *slot = (void*)p;
        } else {
            return; // native (or a bridge): bridge_slot decides whether to register
        }
    }
    (void)owner;
    void* stub = py_tramp(sig, p);
    if (stub) {
        py_make_writable(slot);
        *slot = stub;
    }
}

// Native slots must stay native for the interpreter.
// Guest code reaches them through an alternate that jumps to a bridge.
static void bridge_slot(void** slot, pysig_t sig)
{
    if (!slot || !*slot)
        return;
    if (py_is_tramp(*slot))
        return;
    if (FindElfAddress(my_context, (uintptr_t)*slot))
        return; // guest code, already handled by patch_slot
    // patch_slot already rebased every offset it could, re-resolving here could mistake a native pointer that happens to land in a guest section for an offset.
    if (hasAlternate(*slot) || !py_is_host_code((uintptr_t)*slot))
        return;
    wrapper_t w = py_wrapper_for(sig);
    if (!w)
        return;
    uintptr_t bridge = AddCheckBridge(my_context->system, w, *slot, 0, "libpython-slot");
    if (bridge)
        addAlternate(*slot, (void*)bridge);
}

// Function slots in Include/moduleobject.h.
#define PY_MOD_CREATE_SLOT_ID 1
#define PY_MOD_EXEC_SLOT_ID 2

_Static_assert(offsetof(py_module_def_t, m_methods) == 64, "PyModuleDef::m_methods is not at offset 64");
_Static_assert(offsetof(py_module_def_t, m_slots) == 72, "PyModuleDef::m_slots is not at offset 72");
_Static_assert(offsetof(py_module_def_t, m_traverse) == 80, "PyModuleDef::m_traverse is not at offset 80");
_Static_assert(offsetof(py_module_def_t, m_clear) == 88, "PyModuleDef::m_clear is not at offset 88");
_Static_assert(offsetof(py_module_def_t, m_free) == 96, "PyModuleDef::m_free is not at offset 96");

static void patch_one_method(py_methoddef_t* m)
{
    if (!m || !m->ml_meth)
        return;
    // METH_FASTCALL takes (args, nargs[, kwnames]); the others (self, args[, kwargs]).
    // The third word travels in a 64-bit slot, so the callee's EDX/RDX is intact.
    pysig_t sig;
    if (m->ml_flags & PY_METH_FASTCALL)
        sig = (m->ml_flags & PY_METH_KEYWORDS) ? SIG_PFppLp : SIG_PFppi;
    else
        sig = (m->ml_flags & PY_METH_KEYWORDS) ? SIG_PFppp : SIG_PFpp;
    patch_slot(&m->ml_meth, sig);
}

static void patch_methods(py_methoddef_t* methods)
{
    for (; methods && methods->ml_name; ++methods)
        patch_one_method(methods);
}

static void patch_getset(py_getsetdef_t* getset)
{
    for (; getset && getset->name; ++getset) {
        patch_slot(&getset->get, SIG_PFpp);  // getter(self, void* closure)
        patch_slot(&getset->set, SIG_IFppp); // setter(self, value, void* closure)
    }
}

void py_patch_type_methods(void* type)
{
    py_type_object_t* t = (py_type_object_t*)type;
    if(!t)
        return;
    elfheader_t* saved = default_owner;
    default_owner = FindElfAddress(my_context, (uintptr_t)t);
    patch_methods(t->tp_methods);
    patch_getset(t->tp_getset);
    default_owner = saved;
}

typedef struct slot_desc_s {
    size_t offset;
    pysig_t sig;
} slot_desc_t;

#define SLOT(T, F, S) { offsetof(T, F), S }

static const slot_desc_t type_slots[] = {
    SLOT(py_type_object_t, tp_dealloc, SIG_VFp),
    SLOT(py_type_object_t, tp_getattr, SIG_PFpp),
    SLOT(py_type_object_t, tp_setattr, SIG_IFppp),
    SLOT(py_type_object_t, tp_repr, SIG_PFp),
    SLOT(py_type_object_t, tp_hash, SIG_LFp),
    SLOT(py_type_object_t, tp_call, SIG_PFppp),
    SLOT(py_type_object_t, tp_str, SIG_PFp),
    SLOT(py_type_object_t, tp_getattro, SIG_PFpp),
    SLOT(py_type_object_t, tp_setattro, SIG_IFppp),
    SLOT(py_type_object_t, tp_traverse, SIG_IFppv),
    SLOT(py_type_object_t, tp_clear, SIG_IFp),
    SLOT(py_type_object_t, tp_richcompare, SIG_PFppi),
    SLOT(py_type_object_t, tp_iter, SIG_PFp),
    SLOT(py_type_object_t, tp_iternext, SIG_PFp),
    SLOT(py_type_object_t, tp_descr_get, SIG_PFppp),
    SLOT(py_type_object_t, tp_descr_set, SIG_IFppp),
    SLOT(py_type_object_t, tp_init, SIG_IFppp),
    SLOT(py_type_object_t, tp_alloc, SIG_PFpl),
    SLOT(py_type_object_t, tp_new, SIG_PFppp),
    SLOT(py_type_object_t, tp_free, SIG_VFp),
    SLOT(py_type_object_t, tp_is_gc, SIG_IFp),
    SLOT(py_type_object_t, tp_del, SIG_VFp),
    SLOT(py_type_object_t, tp_finalize, SIG_VFp),
    SLOT(py_type_object_t, tp_vectorcall, SIG_PFppLp),
};

// Each suite is walked twice: patch_slot for guest types, bridge_slot for native ones.
typedef void (*slot_op_t)(void**, pysig_t);

static void each_number(py_number_methods_t* n, slot_op_t op)
{
    if (!n)
        return;
    // binaryfunc: (PyObject*, PyObject*)
    op(&n->nb_add, SIG_PFpp);
    op(&n->nb_subtract, SIG_PFpp);
    op(&n->nb_multiply, SIG_PFpp);
    op(&n->nb_remainder, SIG_PFpp);
    op(&n->nb_divmod, SIG_PFpp);
    op(&n->nb_power, SIG_PFppp); // ternaryfunc
    op(&n->nb_lshift, SIG_PFpp);
    op(&n->nb_rshift, SIG_PFpp);
    op(&n->nb_and, SIG_PFpp);
    op(&n->nb_xor, SIG_PFpp);
    op(&n->nb_or, SIG_PFpp);
    op(&n->nb_floor_divide, SIG_PFpp);
    op(&n->nb_true_divide, SIG_PFpp);
    op(&n->nb_matrix_multiply, SIG_PFpp);
    op(&n->nb_inplace_add, SIG_PFpp);
    op(&n->nb_inplace_subtract, SIG_PFpp);
    op(&n->nb_inplace_multiply, SIG_PFpp);
    op(&n->nb_inplace_remainder, SIG_PFpp);
    op(&n->nb_inplace_power, SIG_PFppp); // ternaryfunc
    op(&n->nb_inplace_lshift, SIG_PFpp);
    op(&n->nb_inplace_rshift, SIG_PFpp);
    op(&n->nb_inplace_and, SIG_PFpp);
    op(&n->nb_inplace_xor, SIG_PFpp);
    op(&n->nb_inplace_or, SIG_PFpp);
    op(&n->nb_inplace_floor_divide, SIG_PFpp);
    op(&n->nb_inplace_true_divide, SIG_PFpp);
    op(&n->nb_inplace_matrix_multiply, SIG_PFpp);
    // unaryfunc: (PyObject*)
    op(&n->nb_negative, SIG_PFp);
    op(&n->nb_positive, SIG_PFp);
    op(&n->nb_absolute, SIG_PFp);
    op(&n->nb_invert, SIG_PFp);
    op(&n->nb_int, SIG_PFp);
    op(&n->nb_float, SIG_PFp);
    op(&n->nb_index, SIG_PFp);
    // inquiry: (PyObject*) -> int
    op(&n->nb_bool, SIG_IFp);
}

static void each_sequence(py_sequence_methods_t* s, slot_op_t op)
{
    if (!s)
        return;
    op(&s->sq_length, SIG_LFp);
    op(&s->sq_concat, SIG_PFpp);
    op(&s->sq_repeat, SIG_PFpl);
    op(&s->sq_item, SIG_PFpl);
    op(&s->sq_ass_item, SIG_IFplp);
    op(&s->sq_contains, SIG_IFpp);
    op(&s->sq_inplace_concat, SIG_PFpp);
    op(&s->sq_inplace_repeat, SIG_PFpl);
}

static void each_mapping(py_mapping_methods_t* m, slot_op_t op)
{
    if (!m)
        return;
    op(&m->mp_length, SIG_LFp);
    op(&m->mp_subscript, SIG_PFpp);
    op(&m->mp_ass_subscript, SIG_IFppp);
}

static void each_buffer(py_buffer_procs_t* b, slot_op_t op)
{
    if (!b)
        return;
    op(&b->bf_getbuffer, SIG_IFppi);
    op(&b->bf_releasebuffer, SIG_VFpp);
}

static void patch_number(py_number_methods_t* n) { each_number(n, patch_slot); }
static void patch_sequence(py_sequence_methods_t* s) { each_sequence(s, patch_slot); }
static void patch_mapping(py_mapping_methods_t* m) { each_mapping(m, patch_slot); }
static void patch_buffer(py_buffer_procs_t* b) { each_buffer(b, patch_slot); }
static void bridge_number(py_number_methods_t* n) { each_number(n, bridge_slot); }
static void bridge_sequence(py_sequence_methods_t* s) { each_sequence(s, bridge_slot); }
static void bridge_mapping(py_mapping_methods_t* m) { each_mapping(m, bridge_slot); }
static void bridge_buffer(py_buffer_procs_t* b) { each_buffer(b, bridge_slot); }

// Stub for guest from this type's slots; this picks the signature the slot actually has.
static void* py_tramp_for_slot(py_type_object_t* t, uintptr_t guest)
{
    for (unsigned i = 0; i < sizeof(type_slots) / sizeof(type_slots[0]); ++i) {
        void* s = *(void**)((char*)t + type_slots[i].offset);
        if (!s || !py_is_tramp(s))
            continue;
        py_tramp_entry_t* e = py_entry_for_stub(s);
        if (e && e->guest == guest)
            return s;
    }
    return py_tramp_for_guest(guest);
}

// PyType_Ready stores each slot's current value in a wrapper descriptor's d_wrapped, Python subclasses inherit slots from that copy, so patch it too.
typedef int (*py_dict_next_t)(py_object_t*, intptr_t*, py_object_t**, py_object_t**);

// The interpreter may be the main executable; resolve through libpy_handle, then the global scope.
extern void* libpy_handle;

static void* py_native_symbol(const char* name)
{
    void* p = libpy_handle ? dlsym(libpy_handle, name) : NULL;
    if (!p)
        p = dlsym(RTLD_DEFAULT, name);
    if (!p)
        p = GetNativeSymbolUnversioned(NULL, name);
    return p;
}

static py_object_t* (*py_vectorcall_call)(py_object_t*, py_object_t*, py_object_t*);

static py_object_t* py_call_guest_vectorcall(py_object_t* self, py_object_t* args, py_object_t* kwargs)
{
    py_type_object_t* t = (py_type_object_t*)self->ob_type;
    void** slot = (void**)((char*)self + t->tp_vectorcall_offset);
    uintptr_t guest = (uintptr_t)*slot;
    if (FindElfAddress(my_context, guest)) {
        void* stub = py_tramp(SIG_PFppLp, guest);
        if (!stub) {
            py_object_t* (*no_memory)(void) = py_native_symbol("PyErr_NoMemory");
            return no_memory();
        }
        *slot = stub;
    }
    return py_vectorcall_call(self, args, kwargs);
}

void py_type_prepare_vectorcall(void* type)
{
    py_type_object_t* t = (py_type_object_t*)type;
    if (!t || !(t->tp_flags & PY_TPFLAGS_HAVE_VECTORCALL) || !t->tp_name)
        return;
    elfheader_t* owner = FindElfAddress(my_context, (uintptr_t)t);
    if (!owner)
        return;
    const char* name = ElfName(owner);
    const char* slash = strrchr(name, '/');
    if (strcmp(slash ? slash + 1 : name, "libtorch_python.so"))
        return;
    if (strcmp(t->tp_name, "torch._C._PyObjectDispatchFunc") &&
        strcmp(t->tp_name, "torch._C._PyObjectRedispatchFunc"))
        return;
    if (t->tp_vectorcall_offset < (intptr_t)sizeof(py_object_t) ||
        t->tp_vectorcall_offset > t->tp_basicsize - (intptr_t)sizeof(void*))
        return;

    if (!py_vectorcall_call)
        py_vectorcall_call = py_native_symbol("PyVectorcall_Call");
    if (!py_vectorcall_call)
        return;
    if (t->tp_call != py_vectorcall_call) {
        const char* bridge = getBridgeName(t->tp_call);
        if (!bridge || strcmp(bridge, "PyVectorcall_Call"))
            return;
    }
    t->tp_flags &= ~PY_TPFLAGS_HAVE_VECTORCALL;
    t->tp_call = py_call_guest_vectorcall;
}

static void patch_dict_wrappers(py_type_object_t* t)
{
    if (!t->tp_dict)
        return;
    static py_dict_next_t dict_next = NULL;
    static py_type_object_t* wrapper_descr_type = NULL;
    static int resolved = 0;
    if (!resolved) {
        dict_next = (py_dict_next_t)py_native_symbol("PyDict_Next");
        wrapper_descr_type = (py_type_object_t*)py_native_symbol("PyWrapperDescr_Type");
        resolved = 1;
    }
    if (!dict_next || !wrapper_descr_type)
        return;
    intptr_t pos = 0;
    py_object_t* key = NULL;
    py_object_t* value = NULL;
    while (dict_next(t->tp_dict, &pos, &key, &value)) {
        py_wrapper_descr_t* d = (py_wrapper_descr_t*)value;
        if (!d || d->d_common.ob_base.ob_type != (void*)wrapper_descr_type)
            continue;
        uintptr_t guest = (uintptr_t)d->d_wrapped;
        if (!guest || py_is_tramp(d->d_wrapped))
            continue;
        if (!FindElfAddress(my_context, guest))
            continue; // a native function the interpreter installed itself
        void* stub = py_tramp_for_slot(t, guest);
        if (stub) {
            py_make_writable(&d->d_wrapped);
            d->d_wrapped = stub;
        }
    }
}

// Native types never go through PyType_Ready, but guest code calls their slots directly (pybind11 uses PyProperty_Type.tp_descr_get).
// Bridge each once.
static py_type_object_t* bridged_native_types[512];
static int bridged_native_count;

// 1 when bridged now; 0 when already done or not a native type.
static int bridge_native_type(py_type_object_t* t)
{
    if (!t || FindElfAddress(my_context, (uintptr_t)t))
        return 0;
    for (int i = 0; i < bridged_native_count; ++i)
        if (bridged_native_types[i] == t)
            return 0;
    if (bridged_native_count >= (int)(sizeof(bridged_native_types) / sizeof(bridged_native_types[0])))
        return 0;
    bridged_native_types[bridged_native_count++] = t;
    for (unsigned i = 0; i < sizeof(type_slots) / sizeof(type_slots[0]); ++i)
        bridge_slot((void**)((char*)t + type_slots[i].offset), type_slots[i].sig);
    bridge_number(t->tp_as_number);
    bridge_sequence(t->tp_as_sequence);
    bridge_mapping(t->tp_as_mapping);
    bridge_buffer(t->tp_as_buffer);
    return 1;
}

static void bridge_native_chain(py_type_object_t* t)
{
    while (t && bridge_native_type(t))
        t = t->tp_base;
}

// Bridge the native types the wrapped libpython exposes as DATA symbols.
extern const char* libpython_type_data_names[];

static void bridge_native_type_symbols(void)
{
    static int done = 0;
    if (done)
        return;
    done = 1;
    for (const char** n = libpython_type_data_names; *n; ++n) {
        void* p = py_native_symbol(*n);
        if (p)
            bridge_native_type((py_type_object_t*)p);
    }
}

static void patch_type(py_type_object_t* t)
{
    if (!t)
        return;
    bridge_native_type_symbols();
    elfheader_t* saved = default_owner;
    default_owner = FindElfAddress(my_context, (uintptr_t)t);
    // a base outside the guest ELFs is native; inherited slots must be left alone
    py_type_object_t* saved_type = current_type;
    py_type_object_t* saved_base = current_native_base;
    current_type = t;
    current_native_base = (t->tp_base && !FindElfAddress(my_context, (uintptr_t)t->tp_base)) ? t->tp_base : NULL;
    for (unsigned i = 0; i < sizeof(type_slots) / sizeof(type_slots[0]); ++i) {
        void** slot = (void**)((char*)t + type_slots[i].offset);
        // patch_slot first: only it can rebase a bare offset.
        // Then bridge a genuinely native value so guest calls through the type object reach a wrapper.
        patch_slot(slot, type_slots[i].sig);
        bridge_slot(slot, type_slots[i].sig);
    }
    patch_number(t->tp_as_number);
    patch_sequence(t->tp_as_sequence);
    patch_mapping(t->tp_as_mapping);
    patch_buffer(t->tp_as_buffer);
    patch_methods(t->tp_methods);
    patch_getset(t->tp_getset);
    patch_dict_wrappers(t);
    bridge_native_chain(t->tp_base);
    bridge_native_chain((py_type_object_t*)t->ob_base.ob_base.ob_type);
    current_type = saved_type;
    current_native_base = saved_base;
    default_owner = saved;
}

void py_patch_if_type(void* obj)
{
    if(!obj)
        return;
    py_type_object_t* meta = (py_type_object_t*)((py_object_t*)obj)->ob_type;
    if(meta && (meta->tp_flags & PY_TPFLAGS_TYPE_SUBCLASS))
        patch_type((py_type_object_t*)obj);
}

void py_type_make_writable(void* type);
void py_type_fix_offsets(void* type);

void py_prepare_type(void* obj)
{
    if(!obj)
        return;
    py_type_object_t* meta = (py_type_object_t*)((py_object_t*)obj)->ob_type;
    if(!meta || !(meta->tp_flags & PY_TPFLAGS_TYPE_SUBCLASS))
        return;
    py_type_make_writable(obj);
    py_type_fix_offsets(obj);
    py_patch_type_methods(obj);
}

void py_patch_type(void* type);

static int py_slot_needs_patch(void* p)
{
    return p && !py_is_tramp(p) && !py_is_host_code((uintptr_t)p);
}

void py_prepare_callable(void* obj)
{
    if(!obj)
        return;
    py_type_object_t* meta = (py_type_object_t*)((py_object_t*)obj)->ob_type;
    if(!meta)
        return;
    if(meta->tp_flags & PY_TPFLAGS_TYPE_SUBCLASS) {
        py_patch_type(obj);
        py_patch_type(meta);
        return;
    }
    if(py_slot_needs_patch(meta->tp_call))
        py_patch_type(meta);
    py_type_object_t* mm = (py_type_object_t*)meta->ob_base.ob_base.ob_type;
    if(mm && mm != meta && py_slot_needs_patch(mm->tp_call))
        py_patch_type(mm);
}

// Static types hold bare offsets in tp_base/tp_bases/suites; PyType_Ready walks tp_base, so rebase them first.
// Native types already hold real pointers.
void py_type_fix_offsets(void* type)
{
    py_type_object_t* t = (py_type_object_t*)type;
    if (!t)
        return;
    elfheader_t* o = FindElfAddress(my_context, (uintptr_t)t);
    if (!o)
        return;
    t->tp_base = (py_type_object_t*)py_base_any(o, (uintptr_t)t->tp_base);
    t->tp_as_number = (py_number_methods_t*)py_base_any(o, (uintptr_t)t->tp_as_number);
    t->tp_as_sequence = (py_sequence_methods_t*)py_base_any(o, (uintptr_t)t->tp_as_sequence);
    t->tp_as_mapping = (py_mapping_methods_t*)py_base_any(o, (uintptr_t)t->tp_as_mapping);
    t->tp_as_buffer = (py_buffer_procs_t*)py_base_any(o, (uintptr_t)t->tp_as_buffer);
    t->tp_methods = (py_methoddef_t*)py_base_any(o, (uintptr_t)t->tp_methods);
    t->tp_getset = (py_getsetdef_t*)py_base_any(o, (uintptr_t)t->tp_getset);
}

// A static type usually sits in GNU_RELRO, which box64 marks read-only.
// PyType_Ready writes into it, so make the range writable again.
void py_type_make_writable(void* type)
{
    if (!type || !box64_pagesize)
        return;
    if (!FindElfAddress(my_context, (uintptr_t)type))
        return;
    uintptr_t page = (uintptr_t)type & ~(box64_pagesize - 1);
    uintptr_t end = ((uintptr_t)type + sizeof(py_type_object_t) + box64_pagesize - 1) & ~(box64_pagesize - 1);
    for (uintptr_t p = page; p < end; p += box64_pagesize) {
        uint32_t prot = getProtection(p);
        if (!(prot & PROT_WRITE)) {
            mprotect((void*)p, box64_pagesize, PROT_READ | PROT_WRITE);
            updateProtection(p, box64_pagesize, PROT_READ | PROT_WRITE);
        }
    }
    // PyType_Ready also writes tp_dict/tp_mro/tp_bases elsewhere in the RELRO range.
    elfheader_t* h = FindElfAddress(my_context, (uintptr_t)type);
    if (h) {
        for (size_t i = 0; i < h->numPHEntries; ++i) {
            const Elf64_Phdr* ph = &h->PHEntries._64[i];
            if (ph->p_type != PT_GNU_RELRO || !ph->p_memsz)
                continue;
            uintptr_t start = ALIGN_DOWN(ph->p_vaddr + h->delta);
            uintptr_t stop = ALIGN_DOWN(ph->p_vaddr + h->delta + ph->p_memsz);
            for (uintptr_t q = start; q < stop; q += box64_pagesize) {
                if (!(getProtection(q) & PROT_WRITE)) {
                    mprotect((void*)q, box64_pagesize, PROT_READ | PROT_WRITE);
                    updateProtection(q, box64_pagesize, PROT_READ | PROT_WRITE);
                }
            }
            break;
        }
    }
}

// PyDateTime_CAPI: type pointers, the UTC singleton, then nine native functions.
// Bridge the functions when the capsule is imported.
static void py_bridge_datetime_api(void* api)
{
    if (!api)
        return;
    void** slots = (void**)api;
    static const struct {
        int index;
        wrapper_t w;
    } funcs[] = {
        { 6, pFiiip },        // Date_FromDate(int, int, int, PyTypeObject*)
        { 7, pFiiiiiiipp },   // DateTime_FromDateAndTime(7 ints, PyObject*, PyTypeObject*)
        { 8, pFiiiipp },      // Time_FromTime(4 ints, PyObject*, PyTypeObject*)
        { 9, pFiiiip },       // Delta_FromDelta(4 ints, PyTypeObject*)
        { 10, pFpp },         // TimeZone_FromTimeZone(PyObject*, PyObject*)
        { 11, pFppp },        // DateTime_FromTimestamp(PyObject*, PyObject*, PyObject*)
        { 12, pFpp },         // Date_FromTimestamp(PyObject*, PyObject*)
        { 13, pFiiiiiiipip }, // DateTime_FromDateAndTimeAndFold(7 ints, PyObject*, int, PyTypeObject*)
        { 14, pFiiiipip },    // Time_FromTimeAndFold(4 ints, PyObject*, int, PyTypeObject*)
    };
    for (unsigned i = 0; i < sizeof(funcs) / sizeof(funcs[0]); ++i) {
        uintptr_t fn = (uintptr_t)slots[funcs[i].index];
        if (!fn || FindElfAddress(my_context, fn) || isBridgeAddress(fn) || hasAlternate((void*)fn))
            continue;
        uintptr_t br = AddCheckBridge(my_context->system, funcs[i].w, (void*)fn, 0, "libpython-datetime");
        if (br)
            addAlternate((void*)fn, (void*)br);
    }
}

static wrapper_t numpy_wrapper_for(const char* sig)
{
    for (unsigned i = 0; i < sizeof(numpy_wrappers) / sizeof(numpy_wrappers[0]); ++i)
        if (!strcmp(numpy_wrappers[i].sig, sig))
            return numpy_wrappers[i].w;
    return NULL;
}

// NumPy's C API has hundreds of entries, the installed headers provide prototypes and libbox64/tools/gen_numpy_capsule.py builds the table.
// Unsupported shapes are omitted.
static void py_bridge_numpy_api(void* api, int ufunc)
{
    if (!api)
        return;
    void** slots = (void**)api;
    const numpy_api_entry_t* e = ufunc ? numpy_ufunc_api_entries : numpy_array_api_entries;
    unsigned n = ufunc ? (unsigned)(sizeof(numpy_ufunc_api_entries) / sizeof(numpy_ufunc_api_entries[0]))
                       : (unsigned)(sizeof(numpy_array_api_entries) / sizeof(numpy_array_api_entries[0]));
    for (unsigned i = 0; i < n; ++i) {
        uintptr_t fn = (uintptr_t)slots[e[i].index];
        if (!fn || FindElfAddress(my_context, fn) || isBridgeAddress(fn) || hasAlternate((void*)fn))
            continue;
        wrapper_t w = numpy_wrapper_for(e[i].sig);
        if (!w)
            continue;
        uintptr_t br = AddCheckBridge(my_context->system, w, (void*)fn, 0, e[i].name);
        if (br)
            addAlternate((void*)fn, (void*)br);
    }
}

void py_bridge_capsule(const char* name, void* api)
{
    if (!api)
        return;
    if (name) {
        if (!strcmp(name, "datetime.datetime_CAPI")) {
            py_bridge_datetime_api(api);
            return;
        }
        if (!strcmp(name, "numpy._core._multiarray_umath._ARRAY_API")) {
            py_bridge_numpy_api(api, 0);
            return;
        }
        if (!strcmp(name, "numpy._core._umath._UFUNC_API")) {
            py_bridge_numpy_api(api, 1);
            return;
        }
    }
    Dl_info info;
    if (dladdr(api, &info) && info.dli_fname && strstr(info.dli_fname, "numpy")) {
        // unnamed numpy capsule (this is how PyTorch gets the array API)
        py_bridge_numpy_api(api, 0);
    }
}

void py_patch_type(void* type)
{
    patch_type((py_type_object_t*)type);
}

void* py_guest_callback(void* fnc, int int_return)
{
    if (!fnc || !FindElfAddress(my_context, (uintptr_t)fnc))
        return fnc;
    return py_tramp(int_return ? SIG_IFp : SIG_VFp, (uintptr_t)fnc);
}

void py_patch_methods(void* methods)
{
    elfheader_t* saved = default_owner;
    default_owner = FindElfAddress(my_context, (uintptr_t)methods); // NULL on the heap
    patch_methods((py_methoddef_t*)methods);
    default_owner = saved;
}

// A single heap PyMethodDef (pybind11); it is not a NULL-terminated table.
void py_patch_one_method(void* method)
{
    elfheader_t* saved = default_owner;
    default_owner = FindElfAddress(my_context, (uintptr_t)method); // NULL on the heap
    patch_one_method((py_methoddef_t*)method);
    default_owner = saved;
}

void py_patch_module_def(void* def)
{
    if (!def)
        return;
    py_module_def_t* d = (py_module_def_t*)def;
    // ml_meth entries can be bare offsets into the module's library
    elfheader_t* saved = default_owner;
    default_owner = FindElfAddress(my_context, (uintptr_t)def);
    patch_methods(d->m_methods);
    patch_slot(&d->m_traverse, SIG_IFppv);
    patch_slot(&d->m_clear, SIG_IFp);
    patch_slot(&d->m_free, SIG_VFp);
    for (py_moduledef_slot_t* sl = d->m_slots; sl && sl->slot != 0; ++sl) {
        if (sl->slot == PY_MOD_CREATE_SLOT_ID)
            patch_slot(&sl->value, SIG_PFpp);
        else if (sl->slot == PY_MOD_EXEC_SLOT_ID)
            patch_slot(&sl->value, SIG_IFp);
    }
    default_owner = saved;
}
