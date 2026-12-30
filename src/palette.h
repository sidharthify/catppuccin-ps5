#ifndef PALETTE_H
#define PALETTE_H

#include "colors.h"

/* Recolors Sce.PlayStation.PUI_UI3.rco in memory, the file with the
 * interface's palette. Returns how many colors changed, or -1 when it isn't
 * laid out as expected. */
int palette_recolor(uint8_t *file, size_t size, const struct flavor *flavor, int accent);

#endif
