/* Gives the PS5's React screens Catppuccin colours. Stays resident, because
 * SceShellUI starts over after rest mode and needs the script again. */
#include "hook.h"
#include "log.h"
#include "process.h"
#include "shellui_coord.h"

#include <ctype.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NAME                "catppuccin-ps5"
#define SHELL               "SceShellUI"
#define CONFIG_FILE         DATA_DIR "/config"
#define LOG_FILE            DATA_DIR "/log.txt"
#define PID_FILE            DATA_DIR "/pid"
#define THEME_CHOICE        "/data/ps5-theme/active"
#define THEME_FILES         "/data/ps5-theme/stage/"
#define THEME_WAIT_SECONDS  60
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

static int is_word(const char *text) {
    if (!*text) return 0;
    for (; *text; text++) {
        if (!islower((unsigned char)*text) && !isdigit((unsigned char)*text)) return 0;
    }
    return 1;
}

/* The script, after a line that tells it the colours picked in CONFIG_FILE. */
static char *build_script(size_t *size) {
    char flavor[16] = "mocha", accent[16] = "lavender", line[96];
    FILE *file = fopen(CONFIG_FILE, "r");
    if (file) {
        if (fscanf(file, "%15s %15s", flavor, accent) != 2 || !is_word(flavor) || !is_word(accent)) {
            log_line("%s should be a flavor and an accent, using mocha lavender", CONFIG_FILE);
            strcpy(flavor, "mocha");
            strcpy(accent, "lavender");
        }
        fclose(file);
    }
    log_line("colors: %s %s", flavor, accent);
    size_t prefix = (size_t)snprintf(line, sizeof(line), "globalThis.__catppuccin=['%s','%s'];", flavor, accent);
    size_t length = (size_t)(theme_script_end - theme_script);
    char *script = malloc(prefix + length);
    if (!script) return NULL;
    memcpy(script, line, prefix);
    memcpy(script + prefix, theme_script, length);
    *size = prefix + length;
    return script;
}

static int theme_chosen(void) {
    char name[128] = "none";
    FILE *file = fopen(THEME_CHOICE, "r");
    if (!file) return 0;
    if (fscanf(file, "%127s", name) != 1) strcpy(name, "none");
    fclose(file);
    return strcmp(name, "none") != 0;
}

static int theme_mounted(void) {
    int count = getfsstat(NULL, 0, MNT_NOWAIT), found = 0;
    size_t size = (size_t)(count > 0 ? count + 16 : 0) * sizeof(struct statfs);
    struct statfs *mounts = size ? malloc(size) : NULL;
    if (!mounts) return 0;
    count = getfsstat(mounts, (long)size, MNT_NOWAIT);
    for (int i = 0; i < count && !found; i++) found = strncmp(mounts[i].f_mntfromname, THEME_FILES, strlen(THEME_FILES)) == 0;
    free(mounts);
    return found;
}

/* SceShellUI restarts once at the start. ps5-theme's files are only read then
 * too, so let it put them in place first. */
static void wait_for_theme(void) {
    if (!theme_chosen()) return;
    for (int i = 0; i < THEME_WAIT_SECONDS; i++) {
        if (theme_mounted()) return;
        sleep(1);
    }
    log_line("ps5-theme didn't apply its theme, going on without it");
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
    size_t size;
    char *script = build_script(&size);
    if (!script) return 1;
    wait_for_theme();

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
