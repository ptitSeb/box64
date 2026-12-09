// SPDX-License-Identifier: MIT
#ifndef __HOSTMAPS_H_
#define __HOSTMAPS_H_

#include <stdio.h>
#include <stdint.h>

// Is this page mapped executable by the kernel?
static inline int hostPageIsExec(uintptr_t page)
{
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f)
        return 0;
    char buf[512];
    int found = 0;
    while (fgets(buf, sizeof(buf), f)) {
        unsigned long s, e;
        char perms[8] = { 0 };
        if (sscanf(buf, "%lx-%lx %7s", &s, &e, perms) != 3)
            continue;
        if (page >= s && page < e) {
            found = (perms[2] == 'x');
            break;
        }
    }
    fclose(f);
    return found;
}

#endif // __HOSTMAPS_H_
