// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <sys/prctl.h>

#include "wrappedlibs.h"

#include "debug.h"
#include "wrapper.h"
#include "bridge.h"
#include "librarian/library_private.h"
#include "x64emu.h"

const char* capName = "libcap.so.2";
#define LIBNAME cap

#include "generated/wrappedcaptypes.h"

#include "wrappercallback.h"

EXPORT int my_cap_prctl(x64emu_t* emu, long pr_cmd, long arg1, long arg2, long arg3, long arg4, long arg5)
{
    (void)emu;
    if (pr_cmd == PR_SET_SECCOMP) {
        printf_log(LOG_DEBUG, "Ignoring cap_prctl(PR_SET_SECCOMP, ...)\n");
        return 0;
    }
    return my->cap_prctl(pr_cmd, arg1, arg2, arg3, arg4, arg5);
}

EXPORT int my_cap_prctlw(x64emu_t* emu, long pr_cmd, long arg1, long arg2, long arg3, long arg4, long arg5)
{
    (void)emu;
    if (pr_cmd == PR_SET_SECCOMP) {
        printf_log(LOG_DEBUG, "Ignoring cap_prctlw(PR_SET_SECCOMP, ...)\n");
        return 0;
    }
    return my->cap_prctlw(pr_cmd, arg1, arg2, arg3, arg4, arg5);
}

#include "wrappedlib_init.h"

