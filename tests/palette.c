/* Recolors a console's Sce.PlayStation.PUI_UI3.rco, for looking at the result
 * or checking it. Usage: palette <file> <flavor> <accent> <output> */
#include "../src/palette.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    assert(argc == 5);
    FILE *file = fopen(argv[1], "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    size_t size = (size_t)ftell(file);
    uint8_t *data = malloc(size);
    rewind(file);
    assert(fread(data, 1, size, file) == size);
    fclose(file);
    const struct flavor *flavor = find_flavor(argv[2]);
    int accent = find_color(argv[3]);
    assert(flavor && accent >= 0);
    printf("%s %s: %d colors\n", argv[2], argv[3], palette_recolor(data, size, flavor, accent));
    file = fopen(argv[4], "wb");
    assert(file && fwrite(data, 1, size, file) == size && fclose(file) == 0);
    free(data);
    return 0;
}
