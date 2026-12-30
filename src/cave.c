/* Runs inside SceShellUI. Position independent, built by build.sh. */
#include "cave.h"

#include <stddef.h>

/* Sony's shared React library is about 850 KB, apps don't matter if they fall
 * in here too because the script only runs once. */
#define LIBRARY_MIN     0x80000u
#define LIBRARY_MAX     0x200000u
#define HERMES_MAGIC    0x1f1903c103bc1fc6ull
#define VALUE_SIZE      32

typedef void *(*evaluate_t)(void *result, void *runtime, const struct shared_ptr *buffer, const void *url);
typedef size_t (*size_t_method)(const void *self);
typedef const uint64_t *(*data_method)(const void *self);

void release(void *self);
size_t script_size(const void *self);
const uint8_t *script_data(const void *self);
void *evaluate(void *result, void *runtime, const struct shared_ptr *buffer, const void *url);

__attribute__((section(".cave"), used))
static volatile struct cave cave = {
    .magic = CAVE_MAGIC,
    .hook = (uint64_t)evaluate,
    .vtable = {(uint64_t)release, (uint64_t)release, (uint64_t)script_size, (uint64_t)script_data},
    .control = {0, 1u << 30, 1u << 30},
    .buffer = {.vtable = offsetof(struct cave, vtable)},
    .script = {offsetof(struct cave, buffer), offsetof(struct cave, control)},
    .url = {"theme", 5, 15},
};

void release(void *self) {
    (void)self;
}

size_t script_size(const void *self) {
    (void)self;
    return cave.buffer.size;
}

const uint8_t *script_data(const void *self) {
    (void)self;
    return (const uint8_t *)cave.buffer.data;
}

static int is_shared_library(const struct shared_ptr *buffer) {
    if (!buffer || !buffer->object) return 0;
    const void *self = (const void *)buffer->object;
    const uint64_t *vtable = *(const uint64_t *const *)self;
    size_t size = ((size_t_method)vtable[2])(self);
    if (size < LIBRARY_MIN || size >= LIBRARY_MAX) return 0;
    const uint64_t *data = ((data_method)vtable[3])(self);
    return data && *data == HERMES_MAGIC;
}

void *evaluate(void *result, void *runtime, const struct shared_ptr *buffer, const void *url) {
    evaluate_t next = (evaluate_t)cave.next;
    if (is_shared_library(buffer)) {
        uint8_t ignored[VALUE_SIZE];
        next(ignored, runtime, (const struct shared_ptr *)&cave.script, (const void *)&cave.url);
    }
    return next(result, runtime, buffer, url);
}
