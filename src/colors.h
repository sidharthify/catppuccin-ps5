#ifndef COLORS_H
#define COLORS_H

#include <stddef.h>
#include <stdint.h>

#define COLOR_COUNT     26
#define FLAVOR_COUNT    4
#define ACCENT          (-1)

struct flavor {
    const char *name;
    uint32_t colors[COLOR_COUNT];
    const uint8_t *background;  /* a .dds.zst in the base color */
    size_t background_size;
};

/* The color for entries of Sony's palette whose name is prefix or continues
 * it after a dot. The longest prefix wins. */
struct rule {
    const char *prefix;
    int color;                  /* in COLOR_NAMES, or ACCENT */
};

extern const char *const COLOR_NAMES[COLOR_COUNT];
extern const struct flavor FLAVORS[FLAVOR_COUNT];
extern const struct rule RULES[];
extern const int RULE_COUNT;

/* NULL and -1 for names that don't exist. */
const struct flavor *find_flavor(const char *name);
int find_color(const char *name);

#endif
