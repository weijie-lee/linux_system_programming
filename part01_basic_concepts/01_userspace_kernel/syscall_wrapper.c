/*
 * syscall_wrapper.c - Compare glibc wrapper vs raw syscall()
 *
 * Demonstrates that glibc wrapper functions and raw syscall() produce
 * identical results, and measures the timing difference between them.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o syscall_wrapper syscall_wrapper.c
 * Usage: ./syscall_wrapper
 *
 * Try also: strace ./syscall_wrapper  (observe the actual system calls)
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/syscall.h>
#include <sys/types.h>

#define ITERATIONS 1000000

/*
 * get_time_ns - get current time in nanoseconds using clock_gettime
 */
static long long get_time_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/*
 * demo_getpid_comparison - compare getpid() wrapper vs raw syscall
 */
static void demo_getpid_comparison(void)
{
    printf("=== getpid(): glibc wrapper vs raw syscall ===\n\n");

    /* Get PID using glibc wrapper */
    pid_t pid_wrapper = getpid();
    printf("getpid() via glibc wrapper: %d\n", pid_wrapper);

    /* Get PID using raw syscall */
    pid_t pid_raw = (pid_t)syscall(SYS_getpid);
    printf("getpid() via syscall():     %d\n", pid_raw);

    /* Verify they match */
    printf("Results match: %s\n\n",
           (pid_wrapper == pid_raw) ? "YES" : "NO (BUG!)");
}

/*
 * demo_write_comparison - compare write() wrapper vs raw syscall
 */
static void demo_write_comparison(void)
{
    printf("=== write(): glibc wrapper vs raw syscall ===\n\n");

    const char msg1[] = "  [glibc write()] Hello, World!\n";
    const char msg2[] = "  [raw syscall()] Hello, World!\n";

    /* Write using glibc wrapper */
    ssize_t n1 = write(STDOUT_FILENO, msg1, sizeof(msg1) - 1);

    /* Write using raw syscall */
    ssize_t n2 = syscall(SYS_write, STDOUT_FILENO, msg2, sizeof(msg2) - 1);

    printf("  glibc write() returned: %zd\n", n1);
    printf("  raw syscall() returned: %zd\n", n2);
    printf("  Both wrote same number of bytes: %s\n\n",
           (n1 == n2) ? "YES" : "NO");
}

/*
 * bench_getpid_wrapper - benchmark glibc getpid() wrapper
 *
 * Note: glibc caches the PID after the first call, so repeated
 * calls to getpid() may NOT actually invoke the system call each time.
 * This is an important optimization to be aware of.
 */
static double bench_getpid_wrapper(int iterations)
{
    long long start = get_time_ns();

    volatile pid_t pid;
    for (int i = 0; i < iterations; i++) {
        pid = getpid();
    }
    (void)pid;  /* suppress unused warning */

    long long end = get_time_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_getpid_raw - benchmark raw syscall(SYS_getpid)
 *
 * Unlike the glibc wrapper, syscall(SYS_getpid) always enters the kernel,
 * so this will be slower than the cached glibc version.
 */
static double bench_getpid_raw(int iterations)
{
    long long start = get_time_ns();

    volatile pid_t pid;
    for (int i = 0; i < iterations; i++) {
        pid = (pid_t)syscall(SYS_getpid);
    }
    (void)pid;

    long long end = get_time_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_write_wrapper - benchmark glibc write() to /dev/null
 */
static double bench_write_wrapper(int fd, int iterations)
{
    const char data[] = "x";
    long long start = get_time_ns();

    for (int i = 0; i < iterations; i++) {
        write(fd, data, 1);
    }

    long long end = get_time_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_write_raw - benchmark raw syscall(SYS_write) to /dev/null
 */
static double bench_write_raw(int fd, int iterations)
{
    const char data[] = "x";
    long long start = get_time_ns();

    for (int i = 0; i < iterations; i++) {
        syscall(SYS_write, fd, data, (size_t)1);
    }

    long long end = get_time_ns();
    return (double)(end - start) / iterations;
}

int main(void)
{
    printf("============================================\n");
    printf("  glibc Wrapper vs Raw syscall() Comparison\n");
    printf("============================================\n\n");

    /* Demo 1: Correctness comparison */
    demo_getpid_comparison();
    demo_write_comparison();

    /* Demo 2: Performance comparison */
    printf("=== Performance Benchmark (%d iterations) ===\n\n", ITERATIONS);

    /* Benchmark getpid */
    double ns_wrapper = bench_getpid_wrapper(ITERATIONS);
    double ns_raw = bench_getpid_raw(ITERATIONS);

    printf("getpid():\n");
    printf("  glibc wrapper: %.1f ns/call\n", ns_wrapper);
    printf("  raw syscall(): %.1f ns/call\n", ns_raw);
    printf("  ratio (raw/wrapper): %.1fx\n", ns_raw / ns_wrapper);
    printf("  Note: glibc caches PID, so wrapper is much faster!\n\n");

    /* Benchmark write to /dev/null */
    FILE *devnull = fopen("/dev/null", "w");
    if (!devnull) {
        perror("fopen /dev/null");
        return EXIT_FAILURE;
    }
    int devnull_fd = fileno(devnull);

    double ns_write_wrapper = bench_write_wrapper(devnull_fd, ITERATIONS);
    double ns_write_raw = bench_write_raw(devnull_fd, ITERATIONS);

    printf("write() to /dev/null:\n");
    printf("  glibc wrapper: %.1f ns/call\n", ns_write_wrapper);
    printf("  raw syscall(): %.1f ns/call\n", ns_write_raw);
    printf("  ratio (raw/wrapper): %.2fx\n", ns_write_raw / ns_write_wrapper);
    printf("  Note: Both must enter kernel, so difference is minimal.\n");
    printf("  The small overhead of glibc is errno handling.\n\n");

    fclose(devnull);

    /* Demo 3: Key takeaways */
    printf("=== Key Takeaways ===\n\n");
    printf("1. glibc wrappers and raw syscall() produce identical results.\n");
    printf("2. glibc may add optimizations (e.g., PID caching).\n");
    printf("3. glibc handles errno translation (negative retval -> errno).\n");
    printf("4. For most cases, use glibc wrappers for portability.\n");
    printf("5. Use raw syscall() only for new/unsupported syscalls.\n");

    return EXIT_SUCCESS;
}
