/* Finding evaluateJavaScript is from ps5-discord-ng by geodox (MIT). */
#include "hook.h"

#include "cave.h"
#include "log.h"
#include "process.h"

#include <ps5/kernel.h>

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#define HERMES      "libhermes-0.11.sprx"
#define HERMES_MAX  0x800000u
#define PAGE        0x4000u
#define SMALL_PAGE  0x1000u
#define READ_SIZE   0x40000u

__asm__(".section .rodata\n.balign 16\n.global cave_image, cave_image_end\n"
        "cave_image: .incbin \"" CAVE_BIN "\"\ncave_image_end:\n.previous\n");
extern const uint8_t cave_image[], cave_image_end[];

/* Starts of functions next to each other in Hermes' runtime vtable. A zero in
 * the mask is a byte that differs between firmwares. */
struct signature {
    uint8_t bytes[32], mask[32];
    size_t size;
};

static const struct signature EVALUATE = {
    {0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x83,0xec,0x20,0x4c,0x8b,0x35,0,0,0,0,0x48,0x89,0xfb,0x49,0x89,0xc8,0xc5,0xf8,0x57,0xc0},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,1,1,1,1,1,1,1,1,1,1}, 28,
};
static const struct signature PREPARE = {
    {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x48,0x4c,0x8b,0x25,0,0,0,0,0xc5,0xf8,0x57,0xc0,0x49,0x89,0xce},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,1,1,1,1,1,1,1}, 31,
};
static const struct signature EVALUATE_PREPARED = {
    {0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xa8,0x01,0x00,0x00,0x48,0x8b,0x05,0,0,0,0,0x49,0x89,0xf6},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,1,1,1}, 30,
};

/* Offset of the only match, or -1. */
static intptr_t find(const uint8_t *data, size_t size, const struct signature *s) {
    intptr_t found = -1;
    for (size_t i = 0; i + s->size <= size; i++) {
        size_t k = 0;
        while (k < s->size && (!s->mask[k] || data[i + k] == s->bytes[k])) k++;
        if (k < s->size) continue;
        if (found >= 0) return -1;
        found = (intptr_t)i;
    }
    return found;
}

static uintptr_t hermes_base(pid_t shell) {
    uint32_t handle = 0;
    if (kernel_dynlib_handle(shell, HERMES, &handle) != 0) return 0;
    return kernel_dynlib_mapbase_addr(shell, handle);
}

static int read_module(pid_t shell, uintptr_t base, uint8_t **out, size_t *size, size_t *code_size) {
    *size = *code_size = 0;
    for (; *size < HERMES_MAX; *size += SMALL_PAGE) {
        int protection = kernel_get_vmem_protection(shell, base + *size, 1);
        if (protection < 0) break;
        if (!*code_size && !(protection & PROT_EXEC)) *code_size = *size;
    }
    uint8_t *data = *code_size ? malloc(*size) : NULL;
    if (!data) return -1;
    for (size_t at = 0; at < *size; at += READ_SIZE) {
        size_t part = *size - at < READ_SIZE ? *size - at : READ_SIZE;
        if (process_read(shell, base + at, data + at, part) != 0) {
            free(data);
            return -1;
        }
    }
    *out = data;
    return 0;
}

/* The vtable holds evaluateJavaScript right before the two others. Its place
 * is the same distance from the start of the module in every SceShellUI. */
static uintptr_t search_slot(pid_t shell, uintptr_t base) {
    uintptr_t distance = 0;
    uint8_t *data;
    size_t size, code_size;
    if (read_module(shell, base, &data, &size, &code_size) != 0) return 0;
    intptr_t evaluate = find(data, code_size, &EVALUATE), prepare = find(data, code_size, &PREPARE);
    intptr_t prepared = find(data, code_size, &EVALUATE_PREPARED);
    if (evaluate >= 0 && prepare >= 0 && prepared >= 0) {
        uint64_t neighbours[2] = {base + (uintptr_t)prepare, base + (uintptr_t)prepared};
        for (size_t at = code_size + 8; at + sizeof(neighbours) <= size; at += 8) {
            if (memcmp(data + at, neighbours, sizeof(neighbours)) == 0) distance = at - 8;
        }
    }
    free(data);
    return distance;
}

/* Before the module is ready the slot holds nothing, or an address that is
 * still counted from the start of the module. */
uintptr_t hook_find(pid_t shell) {
    static uintptr_t distance;
    uintptr_t base = hermes_base(shell);
    uint64_t current;
    if (!base) return 0;
    if (!distance && process_attach(shell) == 0) {
        distance = search_slot(shell, base);
        process_detach(shell);
    }
    if (!distance || process_read(shell, base + distance, &current, sizeof(current)) != 0 || current < HERMES_MAX) return 0;
    return base + distance;
}

/* A cave left by an earlier copy is skipped, not chained to. */
static uint64_t next_in_chain(pid_t shell, uint64_t current) {
    struct cave old;
    if (process_read(shell, current & ~(uint64_t)(PAGE - 1), &old, sizeof(old)) == 0 && memcmp(old.magic, CAVE_MAGIC, sizeof(old.magic)) == 0)
        return old.next;
    return current;
}

static int write_slot(pid_t shell, uintptr_t slot, uint64_t value) {
    int protection = kernel_get_vmem_protection(shell, slot, sizeof(value));
    if (protection < 0) return -1;
    kernel_set_vmem_protection(shell, slot, sizeof(value), protection | PROT_READ | PROT_WRITE);
    int rc = process_write(shell, slot, &value, sizeof(value));
    kernel_set_vmem_protection(shell, slot, sizeof(value), protection);
    return rc;
}

int hook_install(pid_t shell, uintptr_t slot, const char *script, size_t script_size) {
    const size_t code_size = (size_t)(cave_image_end - cave_image);
    const size_t size = (code_size + script_size + PAGE - 1) & ~(size_t)(PAGE - 1);
    uint64_t current = 0;
    if (process_read(shell, slot, &current, sizeof(current)) != 0 || !current) {
        log_line("can't read SceShellUI %d", shell);
        return -1;
    }
    uintptr_t base = process_map(shell, size);
    uint8_t *image = calloc(1, size);
    if (!base || !image) {
        log_line("no memory for the script");
        free(image);
        return -1;
    }
    memcpy(image, cave_image, code_size);
    memcpy(image + code_size, script, script_size);
    struct cave *cave = (struct cave *)image;
    cave->next = next_in_chain(shell, current);
    cave->buffer.size = script_size;
    cave->buffer.data = code_size;
    uint64_t *pointers[] = {
        &cave->hook, &cave->vtable[0], &cave->vtable[1], &cave->vtable[2], &cave->vtable[3],
        &cave->buffer.vtable, &cave->buffer.data, &cave->script.object, &cave->script.control,
    };
    for (size_t i = 0; i < sizeof(pointers) / sizeof(*pointers); i++) *pointers[i] += base;

    int rc = process_write(shell, base, image, size);
    if (rc == 0) rc = write_slot(shell, slot, cave->hook);
    log_line(rc == 0 ? "in SceShellUI %d at %#lx, before %#lx" : "can't write to SceShellUI %d at %#lx, before %#lx",
             shell, (unsigned long)base, (unsigned long)cave->next);
    free(image);
    return rc;
}
