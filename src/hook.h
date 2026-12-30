#ifndef HOOK_H
#define HOOK_H

#include <stddef.h>
#include <sys/types.h>

/* Makes SceShellUI run script ahead of Sony's shared React library, so in
 * every app that starts from now on. 0 when it is in place. */
int hook_install(pid_t shell, const char *script, size_t size);

/* Whether SceShellUI has loaded Hermes yet. */
int hook_ready(pid_t shell);

#endif
