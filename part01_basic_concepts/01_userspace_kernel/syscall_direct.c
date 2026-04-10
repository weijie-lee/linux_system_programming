/*
 * syscall_direct.c - Direct system call interface demonstration
 *
 * Demonstrates using the raw syscall() function to invoke system calls
 * without glibc wrapper functions. Shows how system calls work at the
 * lowest user-space level.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o syscall_direct syscall_direct.c
 * Usage: ./syscall_direct
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/types.h>

/*
 * write_direct - write a string to a file descriptor using raw syscall
 *
 * Instead of calling write(), we use syscall(SYS_write, ...) to directly
 * invoke the write system call by its number (1 on x86_64).
 */
static ssize_t write_direct(int fd, const void *buf, size_t count)
{
    /* SYS_write is defined in <sys/syscall.h> and equals __NR_write.
     * On x86_64, SYS_write = 1.
     *
     * The syscall() function sets up registers:
     *   rax = SYS_write (1)
     *   rdi = fd
     *   rsi = buf
     *   rdx = count
     * Then executes the 'syscall' instruction.
     */
    return syscall(SYS_write, fd, buf, count);
}

/*
 * getpid_direct - get process ID using raw syscall
 *
 * Uses syscall(SYS_getpid) instead of the glibc getpid() wrapper.
 * On x86_64, SYS_getpid = 39.
 */
static pid_t getpid_direct(void)
{
    return (pid_t)syscall(SYS_getpid);
}

/*
 * gettid_direct - get thread ID using raw syscall
 *
 * gettid() has a glibc wrapper only since glibc 2.30.
 * Using syscall(SYS_gettid) works on all versions.
 * On x86_64, SYS_gettid = 186.
 */
static pid_t gettid_direct(void)
{
    return (pid_t)syscall(SYS_gettid);
}

/*
 * getuid_direct - get user ID using raw syscall
 *
 * On x86_64, SYS_getuid = 102.
 */
static uid_t getuid_direct(void)
{
    return (uid_t)syscall(SYS_getuid);
}

int main(void)
{
    /* ---- Demo 1: write() via raw syscall ---- */
    const char msg1[] = "=== Direct System Call Demo ===\n";
    ssize_t n = write_direct(STDOUT_FILENO, msg1, sizeof(msg1) - 1);
    if (n < 0) {
        perror("syscall(SYS_write)");
        return EXIT_FAILURE;
    }

    /* ---- Demo 2: getpid() via raw syscall ---- */
    pid_t pid = getpid_direct();
    char buf[128];
    int len = snprintf(buf, sizeof(buf),
                       "PID via syscall(SYS_getpid): %d\n", pid);
    write_direct(STDOUT_FILENO, buf, (size_t)len);

    /* ---- Demo 3: gettid() via raw syscall ---- */
    pid_t tid = gettid_direct();
    len = snprintf(buf, sizeof(buf),
                   "TID via syscall(SYS_gettid): %d\n", tid);
    write_direct(STDOUT_FILENO, buf, (size_t)len);

    /* In a single-threaded program, PID == TID */
    len = snprintf(buf, sizeof(buf),
                   "PID == TID? %s (expected: yes in single-threaded program)\n",
                   (pid == tid) ? "yes" : "no");
    write_direct(STDOUT_FILENO, buf, (size_t)len);

    /* ---- Demo 4: getuid() via raw syscall ---- */
    uid_t uid = getuid_direct();
    len = snprintf(buf, sizeof(buf),
                   "UID via syscall(SYS_getuid): %u\n", uid);
    write_direct(STDOUT_FILENO, buf, (size_t)len);

    /* ---- Demo 5: Show the actual syscall numbers ---- */
    len = snprintf(buf, sizeof(buf),
                   "\nSystem call numbers (x86_64):\n"
                   "  SYS_write  = %d\n"
                   "  SYS_getpid = %d\n"
                   "  SYS_gettid = %d\n"
                   "  SYS_getuid = %d\n"
                   "  SYS_exit   = %d\n",
                   SYS_write, SYS_getpid, SYS_gettid,
                   SYS_getuid, SYS_exit);
    write_direct(STDOUT_FILENO, buf, (size_t)len);

    /* ---- Demo 6: exit() via raw syscall ---- */
    const char msg_exit[] = "\nExiting via syscall(SYS_exit_group, 0)...\n";
    write_direct(STDOUT_FILENO, msg_exit, sizeof(msg_exit) - 1);

    /* SYS_exit_group (231) terminates all threads in the process.
     * This is what glibc's exit() eventually calls.
     * We use it here to demonstrate that we can even exit without
     * going through glibc's exit() or _exit(). */
    syscall(SYS_exit_group, 0);

    /* This line is never reached */
    return EXIT_FAILURE;
}
