#ifndef HOOK_H
#define HOOK_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* Where SceShellUI's Hermes keeps evaluateJavaScript, or 0 if it isn't ready
 * yet. The first time this stops the process to search its code, which can
 * only be read then. After that it knows where to look. */
uintptr_t hook_find(pid_t shell);

/* Makes SceShellUI run script ahead of Sony's shared React library, so in
 * every app that starts from now on. 0 when it is in place. The process has
 * to be attached. */
int hook_install(pid_t shell, uintptr_t slot, const char *script, size_t size);

#endif
