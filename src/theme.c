#include "theme.h"

#include "log.h"
#include "palette.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_SIZE       512
#define THEMES          "/data/ps5-theme"
#define ASSETS          "/system_ex/vsh_asset"
#define FONTS           "/preinst/common/font"
#define INTERFACE       "Sce.PlayStation.PUI_UI3.rco"
#define MADE_FILE       DATA_DIR "/theme"
#define LOADER_PORT     9021
#define MANAGER_PORT    8095
#define WAIT_SECONDS    60

#define EMBED(name, path) \
    __asm__(".section .rodata\n.balign 16\n" #name ": .incbin \"" path "\"\n" #name "_end:\n.previous\n"); \
    extern const uint8_t name[] __asm__(#name), name##_end[] __asm__(#name "_end")

EMBED(font_regular, "fonts/GoogleSans-Regular.ttf");
EMBED(font_bold, "fonts/GoogleSans-Bold.ttf");
EMBED(ps5_theme, PS5_THEME);

static const struct {
    const char *name;
    const uint8_t *data, *end;
} FONT_FILES[] = {
    {"SST-Light.otf", font_regular, font_regular_end},
    {"SST-Bold.otf", font_bold, font_bold_end},
};

static int make_directories(char *path) {
    for (char *slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
        *slash = 0;
        int rc = mkdir(path, 0777);
        *slash = '/';
        if (rc != 0 && errno != EEXIST) return -1;
    }
    return 0;
}

/* Through a temporary file, so there is never half a one. */
static int save(const char *root, const char *path, const void *data, size_t size) {
    char full[PATH_SIZE], part[PATH_SIZE + 8];
    snprintf(full, sizeof(full), "%s%s", root, path);
    snprintf(part, sizeof(part), "%s.part", full);
    if (make_directories(full) != 0) return -1;
    FILE *file = fopen(part, "wb");
    if (!file) return -1;
    int bad = fwrite(data, 1, size, file) != size;
    bad |= fclose(file) != 0;
    return bad || rename(part, full) != 0 ? -1 : 0;
}

static uint8_t *load(const char *path, size_t *size) {
    struct stat info;
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    uint8_t *data = fstat(fileno(file), &info) == 0 && info.st_size > 0 ? malloc((size_t)info.st_size) : NULL;
    if (data && fread(data, 1, (size_t)info.st_size, file) != (size_t)info.st_size) {
        free(data);
        data = NULL;
    }
    if (data) *size = (size_t)info.st_size;
    fclose(file);
    return data;
}

/* The first line of a file, "" if there is none. */
static void read_line(const char *path, char *line, size_t size) {
    line[0] = 0;
    FILE *file = fopen(path, "r");
    if (!file) return;
    if (fgets(line, (int)size, file)) line[strcspn(line, "\r\n")] = 0;
    fclose(file);
}

static int is_background(const char *name) {
    static const char END[] = ".dds.zst";
    size_t length = strlen(name);
    if (length <= sizeof(END) || strcmp(name + length - (sizeof(END) - 1), END) != 0) return 0;
    return strncmp(name, "bg_hub_default.", 15) == 0 || strncmp(name, "bg_NPXS", 7) == 0 || strncmp(name, "Library_BG_", 11) == 0;
}

static int save_backgrounds(const char *root, const char *assets, const char *files, const struct flavor *flavor) {
    char path[PATH_SIZE];
    DIR *directory = opendir(assets);
    if (!directory) return -1;
    int rc = 0;
    for (struct dirent *entry; rc == 0 && (entry = readdir(directory));) {
        if (!is_background(entry->d_name)) continue;
        snprintf(path, sizeof(path), "%s" ASSETS "/%s", files, entry->d_name);
        rc = save(root, path, flavor->background, flavor->background_size);
    }
    closedir(directory);
    return rc;
}

/* ps5-theme keeps copies of Sony's files, and while a theme is on those are
 * the only originals to be seen. */
static void find_assets(const char *root, const char *firmware, char *assets, size_t size) {
    char path[PATH_SIZE];
    snprintf(assets, size, "%s" THEMES "/stock/%s" ASSETS, root, firmware);
    snprintf(path, sizeof(path), "%s/" INTERFACE, assets);
    if (access(path, R_OK) != 0) snprintf(assets, size, "%s" ASSETS, root);
}

static int save_theme(const char *root, const char *firmware, const struct flavor *flavor, int accent, const char *id) {
    char assets[PATH_SIZE], files[PATH_SIZE / 2], path[PATH_SIZE], text[128];
    size_t size;
    find_assets(root, firmware, assets, sizeof(assets) - sizeof(INTERFACE));
    snprintf(path, sizeof(path), "%s/" INTERFACE, assets);
    uint8_t *interface = load(path, &size);
    if (!interface) return -1;
    snprintf(files, sizeof(files), THEMES "/themes/%s/files", id);
    snprintf(path, sizeof(path), "%s" ASSETS "/" INTERFACE, files);
    int rc = palette_recolor(interface, size, flavor, accent) > 0 ? save(root, path, interface, size) : -1;
    free(interface);
    if (rc == 0) rc = save_backgrounds(root, assets, files, flavor);
    for (size_t i = 0; rc == 0 && i < sizeof(FONT_FILES) / sizeof(*FONT_FILES); i++) {
        snprintf(path, sizeof(path), "%s" FONTS "/%s", files, FONT_FILES[i].name);
        rc = save(root, path, FONT_FILES[i].data, (size_t)(FONT_FILES[i].end - FONT_FILES[i].data));
    }
    snprintf(path, sizeof(path), THEMES "/themes/%s/theme.ini", id);
    int length = snprintf(text, sizeof(text), "name=Catppuccin %s %s\nfw=any\n", flavor->name, COLOR_NAMES[accent]);
    return rc == 0 ? save(root, path, text, (size_t)length) : rc;
}

int theme_make(const char *root, const char *firmware, const struct flavor *flavor, int accent,
               char id[THEME_ID_SIZE], int *is_new) {
    char path[PATH_SIZE], made[128], wanted[128];
    snprintf(id, THEME_ID_SIZE, "catppuccin-%s-%s", flavor->name, COLOR_NAMES[accent]);
    snprintf(wanted, sizeof(wanted), "%s %s %s", id, VERSION, firmware);
    snprintf(path, sizeof(path), "%s" MADE_FILE, root);
    read_line(path, made, sizeof(made));
    size_t length = strlen(id);
    *is_new = strncmp(made, id, length) != 0 || made[length] != ' ';
    snprintf(path, sizeof(path), "%s" THEMES "/themes/%s/theme.ini", root, id);
    if (strcmp(made, wanted) == 0 && access(path, R_OK) == 0) return 0;
    if (save_theme(root, firmware, flavor, accent, id) != 0) return -1;
    log_line("made %s", id);
    return save(root, MADE_FILE, wanted, strlen(wanted));
}

static int connect_to(int port) {
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0) return fd;
    close(fd);
    return -1;
}

static int start_ps5_theme(void) {
    int fd = connect_to(MANAGER_PORT);
    if (fd >= 0) {
        close(fd);
        return 0;
    }
    fd = connect_to(LOADER_PORT);
    if (fd < 0) return -1;
    const uint8_t *at = ps5_theme;
    while (at < ps5_theme_end) {
        ssize_t sent = write(fd, at, (size_t)(ps5_theme_end - at));
        if (sent <= 0) break;
        at += sent;
    }
    close(fd);
    return at == ps5_theme_end ? 0 : -1;
}

int theme_apply(const char *id, int select) {
    /* Or it downloads an app of its own the first time. */
    static const char SETTINGS[] = "updates=0\n";
    if (access(THEMES "/settings", F_OK) != 0) save("", THEMES "/settings", SETTINGS, sizeof(SETTINGS) - 1);
    if (select && save("", THEMES "/active", id, strlen(id)) != 0) return -1;
    return start_ps5_theme();
}

/* It lists the theme that is on in a file, which can be from before a restart,
 * so it has to be running too. */
int theme_wait(const char *id) {
    char line[128], wanted[128];
    snprintf(wanted, sizeof(wanted), "theme\t%s", id);
    for (int i = 0; i < WAIT_SECONDS; i++) {
        read_line(THEMES "/active", line, sizeof(line));
        if (strcmp(line, id) != 0) return 0;
        int fd = connect_to(MANAGER_PORT);
        if (fd >= 0) {
            close(fd);
            read_line(THEMES "/live", line, sizeof(line));
            if (strcmp(line, wanted) == 0) return 1;
        }
        sleep(1);
    }
    return 0;
}
