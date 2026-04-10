/*
 * glibc_vs_raw.c - Demonstrate how glibc wraps system calls
 *
 * Shows the relationship between glibc wrapper functions and raw syscall():
 *   1. getpid() via glibc vs syscall(SYS_getpid)
 *   2. gettimeofday() via glibc (uses vDSO, no kernel entry)
 *   3. write() via glibc vs syscall(SYS_write)
 *   4. How glibc handles errno translation
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o glibc_vs_raw glibc_vs_raw.c
 * Usage: ./glibc_vs_raw
 *
 * Observe with:
 *   strace ./glibc_vs_raw       # see actual syscalls
 *   ltrace ./glibc_vs_raw       # see glibc function calls
 *   ldd ./glibc_vs_raw          # see linked libraries including vDSO
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <time.h>

/*
 * demo_getpid - compare getpid() wrapper vs raw syscall
 */
static void demo_getpid(void)
{
    printf("--- Demo 1: getpid() ---\n");

    /* glibc wrapper: getpid()
     * glibc may cache the PID to avoid repeated kernel entry.
     * After glibc 2.25, the cache was removed and it always calls
     * the kernel, but this is an implementation detail. */
    pid_t pid_glibc = getpid();

    /* Raw syscall: bypasses any glibc caching/wrapping */
    pid_t pid_raw = (pid_t)syscall(SYS_getpid);

    printf("  glibc getpid():       %d\n", pid_glibc);
    printf("  syscall(SYS_getpid):  %d\n", pid_raw);
    printf("  Match: %s\n\n", (pid_glibc == pid_raw) ? "YES" : "NO");
}

/*
 * demo_gettimeofday - show vDSO-accelerated gettimeofday()
 *
 * gettimeofday() is implemented in the vDSO, so calling it via glibc
 * does NOT actually enter the kernel. This means strace won't see it!
 */
static void demo_gettimeofday(void)
{
    printf("--- Demo 2: gettimeofday() via vDSO ---\n");

    struct timeval tv;

    /* This call goes through glibc -> vDSO -> reads vvar page.
     * No kernel entry! No syscall instruction executed! */
    int ret = gettimeofday(&tv, NULL);

    printf("  gettimeofday() returned: %d\n", ret);
    printf("  Time: %ld.%06ld seconds since epoch\n",
           (long)tv.tv_sec, (long)tv.tv_usec);

    /* Also demonstrate clock_gettime (also vDSO-accelerated) */
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    printf("  clock_gettime(CLOCK_REALTIME): %ld.%09ld\n",
           (long)ts.tv_sec, ts.tv_nsec);

    printf("  NOTE: These calls use vDSO - they run entirely in user space!\n");
    printf("  TIP:  Run 'strace -e gettimeofday ./glibc_vs_raw' to verify\n");
    printf("        that gettimeofday does NOT appear in strace output.\n\n");
}

/*
 * demo_write - compare write() wrapper vs raw syscall
 */
static void demo_write(void)
{
    printf("--- Demo 3: write() ---\n");

    const char msg1[] = "  [glibc]  Hello via write()\n";
    const char msg2[] = "  [raw]    Hello via syscall(SYS_write)\n";

    /* glibc wrapper */
    ssize_t n1 = write(STDOUT_FILENO, msg1, sizeof(msg1) - 1);

    /* Raw syscall */
    ssize_t n2 = syscall(SYS_write, STDOUT_FILENO, msg2, sizeof(msg2) - 1);

    printf("  glibc write() returned:  %zd bytes\n", n1);
    printf("  raw syscall() returned:  %zd bytes\n", n2);
    printf("  Both produce the same output and return value.\n\n");
}

/*
 * demo_errno_handling - show how glibc translates kernel error codes to errno
 *
 * When a syscall fails, the kernel returns a negative error code in rax.
 * glibc detects this, stores the absolute value in errno, and returns -1.
 */
static void demo_errno_handling(void)
{
    printf("--- Demo 4: errno handling by glibc ---\n");

    /* Attempt to open a non-existent file using glibc wrapper */
    errno = 0;
    int fd = open("/nonexistent_file_for_demo", O_RDONLY);
    int saved_errno = errno;

    printf("  open() via glibc:\n");
    printf("    return value: %d\n", fd);
    printf("    errno:        %d (%s)\n", saved_errno, strerror(saved_errno));

    /* Same attempt using raw syscall */
    errno = 0;
    long raw_ret = syscall(SYS_open, "/nonexistent_file_for_demo", O_RDONLY, 0);
    saved_errno = errno;

    printf("  open() via raw syscall:\n");
    printf("    return value: %ld\n", raw_ret);
    printf("    errno:        %d (%s)\n", saved_errno, strerror(saved_errno));

    printf("\n  Both approaches:\n");
    printf("    - Return -1 on failure (glibc translates the raw kernel error)\n");
    printf("    - Set errno to ENOENT (%d) = 'No such file or directory'\n",
           ENOENT);
    printf("    - The kernel actually returned -%d in rax, glibc converted it\n\n",
           ENOENT);
}

/*
 * demo_no_glibc_wrapper - show syscalls without glibc wrappers
 */
static void demo_no_glibc_wrapper(void)
{
    printf("--- Demo 5: Syscalls without glibc wrappers ---\n");

    /* gettid() - had no glibc wrapper before glibc 2.30 */
    pid_t tid = (pid_t)syscall(SYS_gettid);
    printf("  gettid() via syscall(): %d\n", tid);

    /* getrandom() - added in Linux 3.17, glibc wrapper since 2.25 */
    unsigned char rand_bytes[8];
    long ret = syscall(SYS_getrandom, rand_bytes, sizeof(rand_bytes), 0);
    if (ret == (long)sizeof(rand_bytes)) {
        printf("  getrandom() via syscall(): ");
        for (size_t i = 0; i < sizeof(rand_bytes); i++) {
            printf("%02x", rand_bytes[i]);
        }
        printf("\n");
    }

    printf("  TIP: Use syscall() for new or glibc-unsupported syscalls.\n\n");
}

int main(void)
{
    printf("========================================\n");
    printf("  glibc Wrapper vs Raw System Call Demo\n");
    printf("========================================\n\n");

    demo_getpid();
    demo_gettimeofday();
    demo_write();
    demo_errno_handling();
    demo_no_glibc_wrapper();

    printf("========================================\n");
    printf("  Summary\n");
    printf("========================================\n");
    printf("  1. glibc wrappers provide a convenient C API for syscalls.\n");
    printf("  2. glibc handles errno translation (kernel -ENOENT -> errno=2).\n");
    printf("  3. Some calls (gettimeofday) use vDSO and never enter kernel.\n");
    printf("  4. Use raw syscall() for syscalls without glibc wrappers.\n");
    printf("  5. Use 'strace' for syscalls, 'ltrace' for library calls.\n");

    return EXIT_SUCCESS;
}
