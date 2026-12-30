/* Gives the PS5's interface Catppuccin colors. Stays resident, because
 * SceShellUI starts over after rest mode and needs the script again. */
#include "hook.h"
#include "log.h"
#include "process.h"
#include "shellui_coord.h"
#include "theme.h"

#include <ps5/kernel.h>

#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NAME                "catppuccin-ps5"
#define SHELL               "SceShellUI"
#define CONFIG_FILE         DATA_DIR "/config"
#define LOG_FILE            DATA_DIR "/log.txt"
#define PID_FILE            DATA_DIR "/pid"
#define DEFAULT_FLAVOR      "mocha"
#define DEFAULT_ACCENT      "lavender"
#define INSTALL_TRIES       60
#define INSTALL_WAIT_US     500000
#define TICK_US             250000
#define MAX_CRASHES         3
#define CRASH_WINDOW        180 /* seconds */

__asm__(".section .rodata\n.global theme_script, theme_script_end\n"
        "theme_script: .incbin \"" THEME_SCRIPT "\"\ntheme_script_end:\n.previous\n");
extern const char theme_script[], theme_script_end[];

int sceKernelSendNotificationRequest(int device, void *request, size_t size, int blocking);

void log_line(const char *format, ...) {
    FILE *file = fopen(LOG_FILE, "a");
    if (!file) return;
    char date[32];
    time_t now = time(NULL);
    struct tm local;
    strftime(date, sizeof(date), "%F %T", localtime_r(&now, &local));
    fprintf(file, "%s ", date);
    va_list args;
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
    fputc('\n', file);
    fclose(file);
}

static void notify(const char *message) {
    struct {
        char header[45];
        char message[3075];
    } request = {0};
    snprintf(request.message, sizeof(request.message), "%s", message);
    sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
}

/* One copy at a time. A new one replaces the one that is running. */
static int take_over(void) {
    char text[16] = {0};
    int fd = open(PID_FILE, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return -1;
    if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        pid_t other = read(fd, text, sizeof(text) - 1) > 0 ? atoi(text) : 0;
        int lock = shellui_coord_attach_lock(10000); /* not while it changes SceShellUI */
        if (other > 1) kill(other, SIGKILL);
        shellui_coord_attach_unlock(lock);
        for (int i = 0; flock(fd, LOCK_EX | LOCK_NB) != 0; i++) {
            if (i == 20) return -1;
            usleep(TICK_US);
        }
    }
    ftruncate(fd, 0);
    int length = snprintf(text, sizeof(text), "%d\n", getpid());
    return pwrite(fd, text, (size_t)length, 0) == length ? 0 : -1; /* fd stays open and holds the lock */
}

/* The colors picked in CONFIG_FILE, which is made the first time. */
static const struct flavor *read_config(int *accent) {
    char flavor_name[16] = "", accent_name[16] = "";
    FILE *file = fopen(CONFIG_FILE, "r");
    if (file) {
        if (fscanf(file, "%15s %15s", flavor_name, accent_name) != 2) flavor_name[0] = 0;
        fclose(file);
    } else if ((file = fopen(CONFIG_FILE, "w"))) {
        fputs(DEFAULT_FLAVOR " " DEFAULT_ACCENT "\n", file);
        fclose(file);
        strcpy(flavor_name, DEFAULT_FLAVOR);
        strcpy(accent_name, DEFAULT_ACCENT);
    }
    const struct flavor *flavor = find_flavor(flavor_name);
    *accent = find_color(accent_name);
    if (!flavor || *accent < 0) {
        notify("Catppuccin doesn't know the colors in " CONFIG_FILE ", using " DEFAULT_FLAVOR " " DEFAULT_ACCENT ".");
        flavor = find_flavor(DEFAULT_FLAVOR);
        *accent = find_color(DEFAULT_ACCENT);
    }
    log_line("colors: %s %s", flavor->name, COLOR_NAMES[*accent]);
    return flavor;
}

/* The script, after a line that tells it the colors. */
static char *build_script(const struct flavor *flavor, int accent, size_t *size) {
    char line[96];
    size_t prefix = (size_t)snprintf(line, sizeof(line), "globalThis.__catppuccin=['%s','%s'];", flavor->name, COLOR_NAMES[accent]);
    size_t length = (size_t)(theme_script_end - theme_script);
    char *script = malloc(prefix + length);
    if (!script) return NULL;
    memcpy(script, line, prefix);
    memcpy(script + prefix, theme_script, length);
    *size = prefix + length;
    return script;
}

/* The files of the look. SceShellUI only reads them when it starts, so they
 * have to be there before it restarts for the script. */
static void add_theme(const struct flavor *flavor, int accent) {
    char id[THEME_ID_SIZE], firmware[16];
    int is_new;
    uint32_t version = kernel_get_fw_version();
    snprintf(firmware, sizeof(firmware), "%x.%02x", version >> 24, version >> 16 & 255);
    if (theme_make("", firmware, flavor, accent, id, &is_new) != 0) {
        log_line("can't make the theme on %s", firmware);
        notify("Catppuccin couldn't make its theme, so backgrounds and font stay Sony's.");
    } else if (theme_apply(id, is_new) != 0) {
        log_line("can't start ps5-theme");
        notify("Catppuccin couldn't start ps5-theme, so backgrounds and font stay Sony's.");
    } else {
        log_line("%s %s", id, theme_wait(id) ? "is on" : "isn't on, or not the chosen theme");
    }
}

static int install_at(pid_t shell, uintptr_t slot, const char *script, size_t size) {
    int lock = shellui_coord_attach_lock(10000);
    int rc = process_attach(shell);
    if (rc == 0) {
        rc = hook_install(shell, slot, script, size);
        process_detach(shell);
    } else {
        log_line("can't attach to SceShellUI %d", shell);
    }
    shellui_coord_attach_unlock(lock);
    return rc;
}

/* Hermes takes a while to be ready in a starting SceShellUI. Stopping it over
 * and over to look can crash it. The first search happens in the one that is
 * already up, so new ones are only stopped for the change itself. */
static int install(pid_t shell, const char *script, size_t size) {
    for (int i = 0; i < INSTALL_TRIES; i++) {
        if (process_find(SHELL) != shell) return -1; /* the next one gets it */
        int lock = shellui_coord_attach_lock(10000);
        uintptr_t slot = hook_find(shell);
        shellui_coord_attach_unlock(lock);
        if (slot) return install_at(shell, slot, script, size);
        usleep(INSTALL_WAIT_US);
    }
    log_line("can't hook SceShellUI %d, this firmware may not be supported", shell);
    return -1;
}

/* True when SceShellUI keeps crashing. Rest mode and restarts on request
 * don't count, and neither do crashes far apart. */
static int keeps_crashing(pid_t old, time_t started) {
    static int crashes;
    if (shellui_coord_was_intentional(old) || time(NULL) - started > CRASH_WINDOW) {
        crashes = 0;
        return 0;
    }
    log_line("SceShellUI %d ended after %ld s", old, (long)(time(NULL) - started));
    return ++crashes >= MAX_CRASHES;
}

int main(void) {
    mkdir(DATA_DIR, 0755);
    unlink(LOG_FILE);
    if (take_over() != 0) {
        notify("Catppuccin can't replace the copy that is running. Restart the console.");
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    int accent;
    const struct flavor *flavor = read_config(&accent);
    size_t size;
    char *script = build_script(flavor, accent, &size);
    if (!script) return 1;
    add_theme(flavor, accent);

    pid_t shell = process_find(SHELL);
    if (shell <= 0 || install(shell, script, size) != 0) {
        notify("Catppuccin couldn't start. See " LOG_FILE);
        return 1;
    }
    time_t started = time(NULL);
    shellui_coord_request(NAME, shell, 0, 0);
    for (;; usleep(TICK_US)) {
        pid_t now = process_find(SHELL);
        shellui_coord_tick(now, notify);
        if (now <= 0 || now == shell) continue;
        if (keeps_crashing(shell, started)) {
            log_line("stopped, the interface keeps crashing");
            notify("Catppuccin stopped because the PS5's interface kept crashing.");
            return 1;
        }
        shell = now;
        started = time(NULL);
        install(shell, script, size);
    }
}
