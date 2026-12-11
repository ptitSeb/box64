// SPDX-License-Identifier: MIT
#ifndef __LIBBOX64_H_
#define __LIBBOX64_H_

// libbox64 API: run x86_64 shared libraries inside a native process.

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#define LIBBOX64_OK       0
#define LIBBOX64_ERROR    -1
#define LIBBOX64_NOT_INIT -2

int libbox64_init(void);

void libbox64_fini(void);

int libbox64_is_init(void);

int libbox64_add_library_path(const char* path);

// dlopen() an x86_64 library. NULL on error (see libbox64_error()).
void* libbox64_dlopen(const char* path, int flags);

int libbox64_dlclose(void* handle);

// A NULL handle searches the global scope, result is a guest address.
void* libbox64_dlsym(void* handle, const char* name);

// Return whether an address belongs to a guest ELF loaded by this runtime.
int libbox64_is_guest_address(const void* address);

// Obtain a guest-callable address for a native callback.
void* libbox64_bridge_callback(void* callback, const char* signature);

// Patch a PyModuleDef from a multi-phase PyInit_ (PEP 489), call before PyModule_FromDefAndSpec2.
void libbox64_patch_module_def(void* def);

// Last error message, never NULL.
const char* libbox64_error(void);

int libbox64_call(void* fnc, const char* fmt, const uint64_t* args, uint64_t* ret, double* dret);

#ifdef __cplusplus
}
#endif

#endif // __LIBBOX64_H_
