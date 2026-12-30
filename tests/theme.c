/* Makes a theme in a folder laid out like the console's file system, which
 * needs Sony's files in system_ex/vsh_asset. Usage: theme <folder> */
#include "../src/theme.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int made;

void log_line(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
    made++;
}

static void check(const char *root, const char *flavor, const char *accent, int new_expected, int made_expected) {
    char id[THEME_ID_SIZE];
    int is_new;
    made = 0;
    assert(theme_make(root, "14.42", find_flavor(flavor), find_color(accent), id, &is_new) == 0);
    assert(is_new == new_expected && made == made_expected);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char command[1024], id[THEME_ID_SIZE];
    int is_new;
    check(argv[1], "mocha", "lavender", 1, 1);
    check(argv[1], "mocha", "lavender", 0, 0);
    check(argv[1], "latte", "peach", 1, 1);
    check(argv[1], "mocha", "lavender", 1, 1);
    /* gone, but the colors are the same */
    snprintf(command, sizeof(command), "rm -r '%s/data/ps5-theme/themes/catppuccin-mocha-lavender'", argv[1]);
    assert(system(command) == 0);
    check(argv[1], "mocha", "lavender", 0, 1);
    /* no Sony files */
    assert(theme_make("/nowhere", "14.42", find_flavor("mocha"), 0, id, &is_new) == -1);
    puts("ok");
    return 0;
}
