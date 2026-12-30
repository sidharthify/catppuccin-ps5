/* Runs out/cave.bin on a PC the way hook.c sets it up inside SceShellUI. */
#include "../src/cave.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

typedef void *(*evaluate_t)(void *result, void *runtime, const struct shared_ptr *buffer, const void *url);

struct fake {
    const uint64_t *vtable;
    size_t size;
    const void *data;
};

struct name {
    char text[16];
    uint64_t size, capacity;
};

static size_t fake_size(const struct fake *f) { return f->size; }
static const void *fake_data(const struct fake *f) { return f->data; }

static char ran[8][64];
static int runs;

/* Stands in for Hermes, and reads the buffer through its vtable like it does. */
static void *evaluate(void *result, void *runtime, const struct shared_ptr *buffer, const void *url) {
    assert(runtime == (void *)0x1234);
    const uint64_t *vtable = *(const uint64_t *const *)buffer->object;
    size_t size = ((size_t (*)(const void *))vtable[2])((const void *)buffer->object);
    const char *data = ((const char *(*)(const void *))vtable[3])((const void *)buffer->object);
    const struct name *name = url;
    assert(name->capacity == 15 && name->size == strlen(name->text));
    snprintf(ran[runs++], sizeof(ran[0]), "%zu %.*s %s", size, size < 32 ? (int)size : 0, data, name->text);
    memset(result, runs, 32);
    return result;
}

int main(int argc, char **argv) {
    static uint8_t image[0x4000];
    static uint64_t library[0x20000];
    static const char script[] = "the script";
    FILE *file = argc > 1 ? fopen(argv[1], "rb") : NULL;
    assert(file);
    size_t code_size = fread(image, 1, sizeof(image) - sizeof(script), file);
    uint8_t *at = mmap(NULL, sizeof(image), PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    memcpy(image + code_size, script, sizeof(script) - 1);
    struct cave *cave = (struct cave *)image;
    assert(strcmp(cave->magic, CAVE_MAGIC) == 0);
    cave->next = (uint64_t)evaluate;
    cave->buffer.size = sizeof(script) - 1;
    cave->buffer.data = code_size;
    uint64_t *pointers[] = {
        &cave->hook, &cave->vtable[0], &cave->vtable[1], &cave->vtable[2], &cave->vtable[3],
        &cave->buffer.vtable, &cave->buffer.data, &cave->script.object, &cave->script.control,
    };
    for (size_t i = 0; i < sizeof(pointers) / sizeof(*pointers); i++) *pointers[i] += (uint64_t)at;
    memcpy(at, image, sizeof(image));

    const uint64_t vtable[4] = {0, 0, (uint64_t)fake_size, (uint64_t)fake_data};
    struct fake buffer = {vtable, 850000, library};
    struct shared_ptr shared = {(uint64_t)&buffer, 0};
    evaluate_t hook = (evaluate_t)((struct cave *)at)->hook;
    uint8_t result[32];
    const struct name url = {"library", 7, 15};

    library[0] = 0x1f1903c103bc1fc6ull;
    assert(hook(result, (void *)0x1234, &shared, &url) == result);
    assert(runs == 2 && strcmp(ran[0], "10 the script theme") == 0 && strcmp(ran[1], "850000  library") == 0);
    assert(result[31] == 2);

    buffer.size = 5000000; /* an app */
    hook(result, (void *)0x1234, &shared, &url);
    buffer.size = 850000;
    library[0] = 0; /* not Hermes bytecode */
    hook(result, (void *)0x1234, &shared, &url);
    assert(runs == 4);
    puts("ok");
}
