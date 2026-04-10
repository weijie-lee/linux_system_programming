/*
 * vdso_demo.c - Demonstrate vDSO acceleration
 *
 * Compares the performance of vDSO-accelerated calls (gettimeofday,
 * clock_gettime) against regular syscalls (getpid via raw syscall).
 * Also reads /proc/self/maps to display the vDSO memory mapping.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o vdso_demo vdso_demo.c
 * Usage: ./vdso_demo
 *
 * Observe:
 *   strace -c ./vdso_demo    # vDSO calls won't show up in strace!
 *   ltrace ./vdso_demo        # but they show up in ltrace
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/time.h>
#include <sys/syscall.h>

#define BENCH_ITERATIONS 2000000

/*
 * get_ns - helper to get current time in nanoseconds
 */
static inline long long get_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/*
 * show_vdso_mapping - read /proc/self/maps to display vDSO and vvar regions
 */
static void show_vdso_mapping(void)
{
    printf("=== vDSO Memory Mapping (/proc/self/maps) ===\n\n");

    FILE *fp = fopen("/proc/self/maps", "r");
    if (!fp) {
        perror("fopen /proc/self/maps");
        return;
    }

    char line[512];
    int found = 0;

    while (fgets(line, sizeof(line), fp)) {
        /* Look for [vdso] and [vvar] entries */
        if (strstr(line, "[vdso]") || strstr(line, "[vvar]")) {
            printf("  %s", line);
            found++;
        }
    }

    fclose(fp);

    if (found == 0) {
        printf("  (No vDSO/vvar mappings found - unusual!)\n");
    }

    printf("\n");
    printf("  [vvar] - Kernel-maintained read-only data page (clock data, etc.)\n");
    printf("  [vdso] - User-space executable code page (vDSO functions)\n");
    printf("  Note: These are mapped by the kernel into every process.\n");
    printf("        They have no corresponding file on disk.\n\n");
}

/*
 * bench_clock_gettime - benchmark clock_gettime() (vDSO-accelerated)
 *
 * clock_gettime(CLOCK_MONOTONIC) is implemented in the vDSO.
 * It reads the vvar page and the CPU's TSC register to compute time,
 * all without entering the kernel.
 */
static double bench_clock_gettime(int iterations)
{
    struct timespec ts;
    long long start = get_ns();

    for (int i = 0; i < iterations; i++) {
        clock_gettime(CLOCK_MONOTONIC, &ts);
    }

    long long end = get_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_gettimeofday - benchmark gettimeofday() (vDSO-accelerated)
 */
static double bench_gettimeofday(int iterations)
{
    struct timeval tv;
    long long start = get_ns();

    for (int i = 0; i < iterations; i++) {
        gettimeofday(&tv, NULL);
    }

    long long end = get_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_time - benchmark time() (vDSO-accelerated)
 */
static double bench_time(int iterations)
{
    long long start = get_ns();

    for (int i = 0; i < iterations; i++) {
        volatile time_t t = time(NULL);
        (void)t;
    }

    long long end = get_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_getpid_raw - benchmark raw getpid syscall (NOT vDSO, must enter kernel)
 *
 * Uses raw syscall() to bypass glibc's PID caching, forcing a real
 * kernel entry every time. This serves as a baseline for comparison.
 */
static double bench_getpid_raw(int iterations)
{
    long long start = get_ns();

    for (int i = 0; i < iterations; i++) {
        volatile pid_t pid = (pid_t)syscall(SYS_getpid);
        (void)pid;
    }

    long long end = get_ns();
    return (double)(end - start) / iterations;
}

/*
 * bench_getuid - benchmark getuid() (real syscall, not vDSO)
 */
static double bench_getuid(int iterations)
{
    long long start = get_ns();

    for (int i = 0; i < iterations; i++) {
        volatile uid_t uid = getuid();
        (void)uid;
    }

    long long end = get_ns();
    return (double)(end - start) / iterations;
}

int main(void)
{
    printf("============================================\n");
    printf("  vDSO Acceleration Demonstration\n");
    printf("============================================\n\n");

    /* Show the vDSO mapping first */
    show_vdso_mapping();

    /* Benchmark */
    printf("=== Performance Comparison (%d iterations) ===\n\n", BENCH_ITERATIONS);
    printf("  %-30s %10s  %s\n", "Function", "ns/call", "Type");
    printf("  %-30s %10s  %s\n",
           "------------------------------", "----------",
           "-------------------");

    /* vDSO-accelerated calls */
    double ns_clock = bench_clock_gettime(BENCH_ITERATIONS);
    printf("  %-30s %10.1f  %s\n",
           "clock_gettime(MONOTONIC)", ns_clock, "vDSO (user-space)");

    double ns_gtod = bench_gettimeofday(BENCH_ITERATIONS);
    printf("  %-30s %10.1f  %s\n",
           "gettimeofday()", ns_gtod, "vDSO (user-space)");

    double ns_time = bench_time(BENCH_ITERATIONS);
    printf("  %-30s %10.1f  %s\n",
           "time()", ns_time, "vDSO (user-space)");

    /* Regular syscalls (must enter kernel) */
    double ns_getpid = bench_getpid_raw(BENCH_ITERATIONS);
    printf("  %-30s %10.1f  %s\n",
           "syscall(SYS_getpid)", ns_getpid, "real syscall (kernel)");

    double ns_getuid = bench_getuid(BENCH_ITERATIONS);
    printf("  %-30s %10.1f  %s\n",
           "getuid()", ns_getuid, "real syscall (kernel)");

    /* Analysis */
    printf("\n=== Analysis ===\n\n");

    if (ns_getpid > 0.0 && ns_clock > 0.0) {
        printf("  Speed ratio (real syscall / vDSO):\n");
        printf("    getpid / clock_gettime = %.1fx\n", ns_getpid / ns_clock);
        printf("    getpid / gettimeofday  = %.1fx\n", ns_getpid / ns_gtod);
    }

    printf("\n  Why is vDSO faster?\n");
    printf("  - vDSO functions execute entirely in user space (Ring 3)\n");
    printf("  - No privilege level switch (Ring 3 -> Ring 0 -> Ring 3)\n");
    printf("  - No register saving/restoring for kernel entry\n");
    printf("  - vDSO reads the vvar page (kernel-updated shared memory)\n");
    printf("  - Regular syscalls must execute 'syscall' instruction and\n");
    printf("    go through the full kernel entry/exit path\n");

    printf("\n  Verification with strace:\n");
    printf("  - Run: strace -c ./vdso_demo\n");
    printf("  - You will NOT see gettimeofday/clock_gettime in the output!\n");
    printf("  - You WILL see getpid/getuid calls (they are real syscalls)\n");
    printf("  - This proves vDSO calls never enter the kernel.\n");

    return EXIT_SUCCESS;
}
