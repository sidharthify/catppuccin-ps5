#ifndef CAVE_H
#define CAVE_H

#include <stdint.h>

#define CAVE_MAGIC "CTPPS5\1"

struct shared_ptr {
    uint64_t object, control;
};

/* Start of the memory put into SceShellUI, followed by the code and then the
 * script. Pointers hold offsets into it until hook.c adds its address. */
struct cave {
    char magic[8];
    uint64_t hook;              /* takes the place of next */
    uint64_t next;              /* evaluateJavaScript, or another payload's hook */
    uint64_t vtable[4];         /* of buffer, a facebook::jsi::Buffer */
    uint64_t control[3];        /* never reaches zero owners */
    struct {
        uint64_t vtable, size, data;
    } buffer;
    struct shared_ptr script;
    struct {                    /* a std::string of Sony's C++ library, up to 15 characters */
        char text[16];
        uint64_t size, capacity;
    } url;
};

#endif
