/*
 * strace_demo.c - A program that exercises various system calls
 *
 * Designed to produce rich and educational strace output. Makes calls to:
 *   - openat/open, read, write, close (file I/O)
 *   - fstat/stat (file metadata)
 *   - mmap, munmap (memory mapping)
 *   - getcwd (current directory)
 *   - getpid, getuid (process info)
 *   - clock_gettime (timing)
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o strace_demo strace_demo.c
 * Usage: ./strace_demo
 *
 * Observe with:
 *   strace ./strace_demo                       # all syscalls
 *   strace -e trace=file ./strace_demo         # file-related only
 *   strace -e trace=memory ./strace_demo       # memory-related only
 *   strace -T ./strace_demo                    # show time per syscall
 *   strace -c ./strace_demo                    # summary statistics
 *   strace -e trace=open,openat,read,write,close,mmap ./strace_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/types.h>

#define DEMO_FILE "/tmp/strace_demo_test.txt"
#define BUF_SIZE  256

/*
 * demo_file_io - demonstrate file I/O system calls
 *
 * strace will show: openat, write, close, openat, fstat, read, close
 */
static void demo_file_io(void)
{
    printf("[1] File I/O operations (open, write, read, close, stat)\n");

    /* Create and write to a file */
    int fd = open(DEMO_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open for writing");
        return;
    }

    /* Write multiple lines - strace will show each write() call */
    const char *lines[] = {
        "Hello from strace demo!\n",
        "Line 2: This is written with write() syscall.\n",
        "Line 3: Each write() appears in strace output.\n",
        "Line 4: End of test data.\n",
    };

    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
        ssize_t n = write(fd, lines[i], strlen(lines[i]));
        if (n < 0) {
            perror("write");
            close(fd);
            return;
        }
    }

    close(fd);
    printf("  Written %zu lines to %s\n",
           sizeof(lines) / sizeof(lines[0]), DEMO_FILE);

    /* Stat the file - strace will show stat/fstat */
    struct stat st;
    if (stat(DEMO_FILE, &st) == 0) {
        printf("  File size: %ld bytes\n", (long)st.st_size);
        printf("  File mode: %o\n", st.st_mode & 0777);
    }

    /* Read the file back */
    fd = open(DEMO_FILE, O_RDONLY);
    if (fd < 0) {
        perror("open for reading");
        return;
    }

    /* fstat on the open fd */
    if (fstat(fd, &st) == 0) {
        printf("  fstat confirms size: %ld bytes\n", (long)st.st_size);
    }

    char buf[BUF_SIZE];
    ssize_t total_read = 0;
    ssize_t n;

    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        total_read += n;
    }

    printf("  Read back %zd bytes total\n\n", total_read);
    close(fd);
}

/*
 * demo_mmap - demonstrate memory mapping system calls
 *
 * strace will show: openat, fstat, mmap, munmap, close
 */
static void demo_mmap(void)
{
    printf("[2] Memory mapping (mmap, munmap)\n");

    int fd = open(DEMO_FILE, O_RDONLY);
    if (fd < 0) {
        perror("open for mmap");
        return;
    }

    /* Get file size for mmap */
    struct stat st;
    if (fstat(fd, &st) < 0) {
        perror("fstat");
        close(fd);
        return;
    }

    if (st.st_size == 0) {
        printf("  File is empty, skipping mmap demo\n\n");
        close(fd);
        return;
    }

    /* mmap the file - strace will show mmap() with all parameters */
    void *mapped = mmap(NULL, (size_t)st.st_size, PROT_READ,
                        MAP_PRIVATE, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }

    printf("  mmap'd %ld bytes at %p\n", (long)st.st_size, mapped);

    /* Read first line from mapped memory (no read() syscall needed!) */
    const char *first_newline = memchr(mapped, '\n', (size_t)st.st_size);
    if (first_newline) {
        int line_len = (int)(first_newline - (const char *)mapped);
        printf("  First line (via mmap): %.*s\n", line_len, (const char *)mapped);
    }

    /* Unmap - strace will show munmap() */
    munmap(mapped, (size_t)st.st_size);
    close(fd);
    printf("  munmap'd and closed\n\n");
}

/*
 * demo_process_info - demonstrate process info system calls
 *
 * strace will show: getpid, getuid, getcwd
 */
static void demo_process_info(void)
{
    printf("[3] Process information (getpid, getuid, getcwd)\n");

    pid_t pid = getpid();
    uid_t uid = getuid();

    char cwd[512];
    if (getcwd(cwd, sizeof(cwd))) {
        printf("  PID: %d\n", pid);
        printf("  UID: %u\n", uid);
        printf("  CWD: %s\n\n", cwd);
    } else {
        perror("getcwd");
    }
}

/*
 * demo_timing - demonstrate timing system calls
 *
 * strace will show: clock_gettime (if not vDSO) or nothing (if vDSO)
 * This is interesting because vDSO calls are invisible to strace!
 */
static void demo_timing(void)
{
    printf("[4] Timing operations (clock_gettime)\n");

    struct timespec start, end;

    /* This may use vDSO and NOT appear in strace! */
    clock_gettime(CLOCK_MONOTONIC, &start);

    /* Do some work */
    volatile long sum = 0;
    for (int i = 0; i < 1000000; i++) {
        sum += i;
    }
    (void)sum;

    clock_gettime(CLOCK_MONOTONIC, &end);

    long long elapsed_ns = (long long)(end.tv_sec - start.tv_sec) * 1000000000LL
                         + (end.tv_nsec - start.tv_nsec);

    printf("  Computation took: %lld ns (%.3f ms)\n", elapsed_ns,
           (double)elapsed_ns / 1000000.0);
    printf("  NOTE: clock_gettime may use vDSO and NOT appear in strace!\n\n");
}

/*
 * demo_environment - demonstrate reading environment and /proc
 *
 * strace will show: openat, read, close for /proc files
 */
static void demo_environment(void)
{
    printf("[5] Reading /proc files (open, read, close on /proc)\n");

    /* Read /proc/self/status - first few lines */
    int fd = open("/proc/self/status", O_RDONLY);
    if (fd < 0) {
        perror("open /proc/self/status");
        return;
    }

    char buf[1024];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);

    if (n > 0) {
        buf[n] = '\0';
        /* Print only the first 5 lines */
        char *line = buf;
        for (int count = 0; count < 5 && line; count++) {
            char *next = strchr(line, '\n');
            if (next) {
                *next = '\0';
                printf("  %s\n", line);
                line = next + 1;
            } else {
                printf("  %s\n", line);
                break;
            }
        }
        printf("  ... (truncated)\n");
    }
    printf("\n");
}

/*
 * cleanup - remove the temporary test file
 *
 * strace will show: unlink/unlinkat
 */
static void cleanup(void)
{
    printf("[6] Cleanup (unlink)\n");
    if (unlink(DEMO_FILE) == 0) {
        printf("  Removed %s\n", DEMO_FILE);
    } else {
        perror("unlink");
    }
}

int main(void)
{
    printf("============================================\n");
    printf("  strace Demo - Various System Calls\n");
    printf("============================================\n\n");
    printf("Run with: strace -T ./strace_demo\n");
    printf("      or: strace -c ./strace_demo\n\n");

    demo_file_io();
    demo_mmap();
    demo_process_info();
    demo_timing();
    demo_environment();
    cleanup();

    printf("\n============================================\n");
    printf("  System calls exercised:\n");
    printf("  - File I/O:  open, write, read, close, stat, fstat\n");
    printf("  - Memory:    mmap, munmap\n");
    printf("  - Process:   getpid, getuid, getcwd\n");
    printf("  - Time:      clock_gettime (may use vDSO)\n");
    printf("  - Cleanup:   unlink\n");
    printf("============================================\n");

    return EXIT_SUCCESS;
}
