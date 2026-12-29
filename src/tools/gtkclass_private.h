// SPDX-License-Identifier: MIT
#ifndef GTKCLASS_PRIVATE_H
#define GTKCLASS_PRIVATE_H

#include "bridge.h"
#include "gtkclass.h"

extern bridge_t* gtkclass_bridge;

#define GTKCLASS(A)                         \
    void wrap##A##Class(my_##A##Class_t*);   \
    void unwrap##A##Class(my_##A##Class_t*); \
    void bridge##A##Class(my_##A##Class_t*); \
    void unwrap##A##Instance(my_##A##_t*);  \
    void bridge##A##Instance(my_##A##_t*);
#define GTKIFACE(A)                                 \
    void wrap##A##Interface(my_##A##Interface_t*);   \
    void unwrap##A##Interface(my_##A##Interface_t*); \
    void bridge##A##Interface(my_##A##Interface_t*);
GTKCLASSES()
#undef GTKIFACE
#undef GTKCLASS

#endif // GTKCLASS_PRIVATE_H
