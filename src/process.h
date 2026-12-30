#ifndef PROCESS_H
#define PROCESS_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* Other processes. Memory can only be written, and mapped, while attached. */
pid_t process_find(const char *name);
int process_attach(pid_t pid);
void process_detach(pid_t pid);
int process_read(pid_t pid, uintptr_t address, void *out, size_t size);
int process_write(pid_t pid, uintptr_t address, const void *data, size_t size);
/* New memory that can be written and run, or 0. */
uintptr_t process_map(pid_t pid, size_t size);

#endif
