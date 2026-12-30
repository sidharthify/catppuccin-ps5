/* From ps5-discord-ng by geodox (MIT). */
#include "process.h"

#include <ps5/kernel.h>
#include <ps5/mdbg.h>

#include <machine/reg.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

#define KINFO_PID_OFFSET    72
#define DEBUGGER_AUTHID     0x4800000000010003l
#define GETPID_NID          "HoLVWNanBBc"
#define SYSCALL_OFFSET      0xa     /* of the syscall instruction in getpid */
#define ATTACH_TRIES        40
#define MAX_STEPS           1000

static int has_name(const uint8_t *record, int size, const char *name) {
    size_t length = strlen(name) + 1;
    for (int i = 0; i + (int)length <= size; i++) {
        if (memcmp(record + i, name, length) == 0) return 1;
    }
    return 0;
}

pid_t process_find(const char *name) {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t size = 0;
    pid_t found = -1;
    if (sysctl(mib, 4, NULL, &size, NULL, 0) != 0) return -1;
    size += size / 4; /* processes may start meanwhile */
    uint8_t *records = malloc(size);
    if (!records) return -1;
    if (sysctl(mib, 4, records, &size, NULL, 0) != 0) size = 0;
    for (uint8_t *p = records; p + sizeof(int) <= records + size;) {
        int record_size = *(int *)p;
        if (record_size <= KINFO_PID_OFFSET || p + record_size > records + size) break;
        pid_t pid = *(pid_t *)(p + KINFO_PID_OFFSET);
        if (pid != getpid() && has_name(p, record_size, name)) found = pid;
        p += record_size;
    }
    free(records);
    return found;
}

/* ptrace needs a debugger's rights, which this process only holds during the call. */
static int trace(int request, pid_t pid, void *address, int data) {
    uint8_t all[16], caps[16];
    pid_t self = getpid();
    int result = -1;
    memset(all, 0xff, sizeof(all));
    uint64_t authid = kernel_get_ucred_authid(self);
    if (!authid || kernel_get_ucred_caps(self, caps) != 0) return -1;
    if (kernel_set_ucred_authid(self, DEBUGGER_AUTHID) == 0 && kernel_set_ucred_caps(self, all) == 0)
        result = (int)__syscall(SYS_ptrace, request, pid, address, data);
    kernel_set_ucred_authid(self, authid);
    kernel_set_ucred_caps(self, caps);
    return result;
}

int process_attach(pid_t pid) {
    for (int i = 0; i < ATTACH_TRIES; i++) {
        if (trace(PT_ATTACH, pid, NULL, 0) == 0) {
            if (waitpid(pid, NULL, 0) != -1) return 0;
            process_detach(pid);
        }
        if (kill(pid, 0) != 0) return -1;
        usleep(250000);
    }
    return -1;
}

void process_detach(pid_t pid) {
    trace(PT_DETACH, pid, NULL, 0);
}

int process_read(pid_t pid, uintptr_t address, void *out, size_t size) {
    return mdbg_copyout(pid, (intptr_t)address, out, size);
}

int process_write(pid_t pid, uintptr_t address, const void *data, size_t size) {
    struct ptrace_io_desc io = {
        .piod_op = PIOD_WRITE_D, .piod_offs = (void *)address, .piod_addr = (void *)data, .piod_len = size,
    };
    return trace(PT_IO, pid, &io, 0);
}

/* Runs mmap in the process by stepping it through its own syscall instruction. */
static int remote_mmap(pid_t pid, size_t size, uint64_t *result) {
    intptr_t getpid_at = kernel_dynlib_resolve(pid, 0x1, GETPID_NID);
    if (!getpid_at) getpid_at = kernel_dynlib_resolve(pid, 0x2001, GETPID_NID);
    struct reg saved, call;
    if (!getpid_at || trace(PT_GETREGS, pid, &saved, 0) != 0) return -1;
    call = saved;
    call.r_rax = SYS_mmap;
    call.r_rdi = 0;
    call.r_rsi = (int64_t)size;
    call.r_rdx = PROT_READ | PROT_WRITE;
    call.r_r10 = MAP_PRIVATE | MAP_ANONYMOUS;
    call.r_r8 = -1;
    call.r_r9 = 0;
    call.r_rip = getpid_at + SYSCALL_OFFSET;
    if (trace(PT_SETREGS, pid, &call, 0) != 0) return -1;

    int rc = -1;
    for (int i = 0; i < MAX_STEPS && rc != 0; i++) {
        if (trace(PT_STEP, pid, (void *)1, 0) != 0 || waitpid(pid, NULL, 0) == -1 || trace(PT_GETREGS, pid, &call, 0) != 0) break;
        if (call.r_rsp > saved.r_rsp) rc = 0; /* it returned */
    }
    *result = (uint64_t)call.r_rax;
    return trace(PT_SETREGS, pid, &saved, 0) == 0 ? rc : -1;
}

uintptr_t process_map(pid_t pid, size_t size) {
    uint64_t address = 0;
    if (remote_mmap(pid, size, &address) != 0 || !address || address == (uint64_t)MAP_FAILED) return 0;
    if (kernel_mprotect(pid, (intptr_t)address, size, PROT_READ | PROT_WRITE | PROT_EXEC) != 0) return 0;
    return address;
}
