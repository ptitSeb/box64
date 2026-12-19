// SPDX-License-Identifier: MIT
#ifndef __ENV_PRIVATE_H__
#define __ENV_PRIVATE_H__

#include <stdbool.h>
#include <stdint.h>

#include "env.h"
#include "os.h"

typedef struct mapping_s {
    char*       filename;
    char*       fullname;
    box64env_t* env;
    uintptr_t   start;  //lower address of the map for this file
    mmaplist_t* mmaplist;
} mapping_t;

char* LowerCase(const char* s);

typedef enum {
    ENV_SECTION_SHARED,
    ENV_SECTION_WILDCARD,
    ENV_SECTION_EXACT,
    ENV_SECTION_COUNT,
} env_section_kind_t;

typedef void (*env_section_callback_t)(const char* name, env_section_kind_t kind, box64env_t* env, void* data);
void ReadEnvSections(BOXFILE* file, const char* filename, int priority, env_section_callback_t section, void* data);
void FreeEnvSection(box64env_t* env);
#if defined(BOX64EC) && defined(WOA)
void MergeEnvSection(box64env_t* dest, box64env_t* source, bool overwrite);
void ApplyEnvDefaults(box64env_t* defaults, int count);
#endif

#endif // __ENV_PRIVATE_H__
