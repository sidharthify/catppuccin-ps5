#include "palette.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PALETTE_ID      "color_default"
#define ELEMENT_SIZE    28
#define ATTRIBUTE_SIZE  16
#define ATTRIBUTE_FILE  8
#define ATTRIBUTE_ID    9   /* or 10 */

/* An RCOF file starts with a magic, a version and the offset and size of nine
 * tables. The first is the element tree, the last holds the embedded files. */
enum table { TREE, ID_STRINGS, ID_INTEGERS, STRINGS, FILES = 8, TABLE_COUNT };

struct rco {
    uint8_t *data;
    uint32_t offset[TABLE_COUNT], size[TABLE_COUNT];
};

static uint32_t read32(const uint8_t *p) {
    uint32_t value;
    memcpy(&value, p, sizeof(value));
    return value;
}

static int rco_open(struct rco *r, uint8_t *data, size_t size) {
    r->data = data;
    if (size < 8 + 8 * TABLE_COUNT || memcmp(data, "RCOF", 4) != 0) return -1;
    for (int i = 0; i < TABLE_COUNT; i++) {
        r->offset[i] = read32(data + 8 + 8 * i);
        r->size[i] = read32(data + 12 + 8 * i);
        if ((uint64_t)r->offset[i] + r->size[i] > size) return -1;
    }
    return 0;
}

static int string_is(const struct rco *r, enum table table, uint64_t offset, const char *wanted) {
    size_t length = strlen(wanted) + 1;
    return offset + length <= r->size[table] && memcmp(r->data + r->offset[table] + offset, wanted, length) == 0;
}

/* The JSON of the palette, or NULL. */
static uint8_t *find_palette(const struct rco *r, size_t *size) {
    const uint8_t *p = r->data + r->offset[TREE], *end = p + r->size[TREE];
    while (end - p >= ELEMENT_SIZE) {
        uint32_t count = read32(p + 4);
        const uint8_t *attribute = p + ELEMENT_SIZE, *file = NULL;
        int wanted = 0;
        if (count > (size_t)(end - attribute) / ATTRIBUTE_SIZE) return NULL;
        for (uint32_t i = 0; i < count; i++, attribute += ATTRIBUTE_SIZE) {
            uint32_t type = read32(attribute + 4);
            if (type == ATTRIBUTE_FILE) file = attribute;
            if ((type == ATTRIBUTE_ID || type == ATTRIBUTE_ID + 1) && string_is(r, STRINGS, read32(attribute), "id"))
                wanted = string_is(r, ID_STRINGS, (uint64_t)read32(attribute + 8) + 4, PALETTE_ID);
        }
        if (wanted && file) {
            uint32_t offset = read32(file + 8);
            *size = read32(file + 12);
            return (uint64_t)offset + *size <= r->size[FILES] ? r->data + r->offset[FILES] + offset : NULL;
        }
        p = attribute;
    }
    return NULL;
}

static const struct rule *find_rule(const char *name) {
    const struct rule *best = NULL;
    for (int i = 0; i < RULE_COUNT; i++) {
        size_t length = strlen(RULES[i].prefix);
        if (strncmp(name, RULES[i].prefix, length) != 0 || (name[length] && name[length] != '.')) continue;
        if (!best || length > strlen(best->prefix)) best = &RULES[i];
    }
    return best;
}

/* The palette is {"name": 0xAARRGGBB as a decimal number, ...}. New numbers go
 * where the old ones are, after spaces if they are shorter. */
int palette_recolor(uint8_t *file, size_t size, const struct flavor *flavor, int accent) {
    struct rco rco;
    size_t left = 0;
    if (rco_open(&rco, file, size) != 0) return -1;
    char *at = (char *)find_palette(&rco, &left);
    if (!at) return -1;
    char *end = at + left;
    int changed = 0;
    while ((at = memchr(at, '"', (size_t)(end - at)))) {
        char name[64], number[24];
        at++;
        char *close = memchr(at, '"', (size_t)(end - at));
        if (!close || close - at >= (int)sizeof(name)) return -1;
        memcpy(name, at, (size_t)(close - at));
        name[close - at] = 0;
        for (at = close + 1; at < end && (*at == ':' || *at == ' '); at++) {}
        char *digits = at;
        for (; at < end && isdigit((unsigned char)*at); at++) {}
        int length = (int)(at - digits);
        const struct rule *rule = find_rule(name);
        if (length == 0 || length > 10) return -1;
        if (!rule) continue;
        memcpy(number, digits, (size_t)length);
        number[length] = 0;
        uint32_t alpha = (uint32_t)strtoul(number, NULL, 10) & 0xff000000u;
        uint32_t color = flavor->colors[rule->color == ACCENT ? accent : rule->color];
        if (snprintf(number, sizeof(number), "%*u", length, alpha | color) != length) return -1;
        memcpy(digits, number, (size_t)length);
        changed++;
    }
    return changed ? changed : -1;
}

const struct flavor *find_flavor(const char *name) {
    for (int i = 0; i < FLAVOR_COUNT; i++) {
        if (strcmp(FLAVORS[i].name, name) == 0) return &FLAVORS[i];
    }
    return NULL;
}

int find_color(const char *name) {
    for (int i = 0; i < COLOR_COUNT; i++) {
        if (strcmp(COLOR_NAMES[i], name) == 0) return i;
    }
    return -1;
}
