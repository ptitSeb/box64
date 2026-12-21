// SPDX-License-Identifier: MIT
#ifndef __BOX64SERVER_H__
#define __BOX64SERVER_H__

#include "dynarec/dynarec_snapshot.h"

#ifdef BOX64_HAVE_SERVER
typedef struct dynablock_s dynablock_t;

void Box64ServerStart(void);
dynablock_t* InstallBox64ServerBlock(const dynarec_snapshot_t* request, const dynarec_artifact_t* artifact);
int Box64ServerIdentifyBlock(uintptr_t addr, uint64_t* file_id, uint64_t* offset, uint8_t* elf_mapped);
int Box64ServerReadGuest(uintptr_t addr, void* bytes, size_t size);
#endif

#endif
