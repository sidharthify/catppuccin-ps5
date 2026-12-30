#ifndef THEME_H
#define THEME_H

#include "colors.h"

#define THEME_ID_SIZE 64

/* The part of the look that lives in files. ps5-theme by Blaze414 lays them
 * over Sony's, so a theme for it is made here from the console's own. */

/* Makes the theme unless it is there already. root is "" on the console. Sets
 * is_new when these colors weren't used last time. */
int theme_make(const char *root, const char *firmware, const struct flavor *flavor, int accent,
               char id[THEME_ID_SIZE], int *is_new);

/* Starts ps5-theme if it isn't running, and picks the theme if select. */
int theme_apply(const char *id, int select);

/* Waits until it is on. False when another theme or none is chosen, or it
 * takes too long. */
int theme_wait(const char *id);

#endif
