/*
 * trace_target.c - A program designed to produce interesting strace/ltrace output
 *
 * Performs a variety of operations:
 *   - File I/O (open, read, write, stat)
 *   - Memory allocation (malloc, free, mmap)
 *   - Network operations (socket, connect)
 *   - Process operations (getpid, getuid, uname)
 *   - Time operations (clock_gettime, nanosleep)
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o trace_target trace_target.c
 *
 * Usage:
 *   strace ./trace_target
 *   strace -c ./trace_target
 *   strace -T -e trace=file ./trace_target
 *   ltrace ./trace_target
 *   ltrace -e malloc,free,fopen,fclose ./trace_target
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#define TEST_FILE "/tmp/trace_target_test.dat"

/* ------------------------------------------------------------------
 * File I/O operations
 * Produces: openat, write, read, fstat, close, unlink
 * ------------------------------------------------------------------ */
static void do_file_io(void)
{
    printf("=== File I/O ===\n");

    /* Create and write a file */
    int fd = open(TEST_FILE, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    const char *data = "Hello, strace! Tracing file operations.\n";
    ssize_t written = write(fd, data, strlen(data));
    printf("  Wrote %zd bytes to %s\n", written, TEST_FILE);

    /* Seek back to start and read */
    lseek(fd, 0, SEEK_SET);

    char buf[256];
    ssize_t nread = read(fd, buf, sizeof(buf) - 1);
    if (nread > 0) {
        buf[nread] = '\0';
        printf("  Read back: %s", buf);
    }

    /* Get file stats */
    struct stat st;
    fstat(fd, &st);
    printf("  File size: %ld bytes, mode: %o\n", (long)st.st_size, st.st_mode & 0777);

    close(fd);

    /* Also use stdio (generates ltrace output for fopen/fwrite/fclose) */
    FILE *fp = fopen(TEST_FILE, "a");
    if (fp) {
        fprintf(fp, "Appended via stdio.\n");
        fclose(fp);
        printf("  Appended data via stdio\n");
    }

    /* Check if file exists with access() */
    if (access(TEST_FILE, F_OK) == 0) {
        printf("  File exists (verified with access())\n");
    }

    /* Clean up */
    unlink(TEST_FILE);
    printf("  Cleaned up test file\n\n");
}

/* ------------------------------------------------------------------
 * Memory operations
 * Produces: brk/mmap (malloc), munmap (free), mmap (anonymous)
 * ------------------------------------------------------------------ */
static void do_memory_ops(void)
{
    printf("=== Memory Operations ===\n");

    /* Small allocations (typically use brk/sbrk via malloc) */
    char *small = malloc(64);
    if (small) {
        strcpy(small, "small allocation");
        printf("  Small malloc: %p -> \"%s\"\n", (void *)small, small);
        free(small);
    }

    /* Large allocation (typically uses mmap via malloc) */
    size_t large_size = 256 * 1024;  /* 256 KB - usually triggers mmap */
    char *large = malloc(large_size);
    if (large) {
        memset(large, 'X', 64);
        large[64] = '\0';
        printf("  Large malloc (%zu KB): %p\n", large_size / 1024, (void *)large);
        free(large);
    }

    /* Explicit mmap */
    size_t mmap_size = 4096;
    void *mapped = mmap(NULL, mmap_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapped != MAP_FAILED) {
        memset(mapped, 0, mmap_size);
        printf("  mmap anonymous: %p (%zu bytes)\n", mapped, mmap_size);
        munmap(mapped, mmap_size);
    }

    /* Calloc and realloc for ltrace variety */
    int *arr = calloc(10, sizeof(int));
    if (arr) {
        for (int i = 0; i < 10; i++)
            arr[i] = i * i;
        printf("  calloc: 10 ints at %p\n", (void *)arr);

        arr = realloc(arr, 20 * sizeof(int));
        printf("  realloc: expanded to 20 ints at %p\n", (void *)arr);
        free(arr);
    }

    printf("\n");
}

/* ------------------------------------------------------------------
 * Network operations (non-blocking connect to avoid hangs)
 * Produces: socket, connect, close
 * ------------------------------------------------------------------ */
static void do_network_ops(void)
{
    printf("=== Network Operations ===\n");

    /* Create a TCP socket */
    int sockfd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (sockfd < 0) {
        perror("  socket");
        return;
    }
    printf("  Created TCP socket: fd=%d\n", sockfd);

    /* Try to connect (non-blocking, will likely get EINPROGRESS) */
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port   = htons(80),
    };
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    int ret = connect(sockfd, (struct sockaddr *)&addr, sizeof(addr));
    if (ret < 0 && errno == EINPROGRESS) {
        printf("  connect() returned EINPROGRESS (non-blocking, expected)\n");
    } else if (ret < 0) {
        printf("  connect() failed: %s (expected for demo)\n", strerror(errno));
    } else {
        printf("  connect() succeeded\n");
    }

    close(sockfd);

    /* Also create a UDP socket to show different socket types */
    int udpfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpfd >= 0) {
        printf("  Created UDP socket: fd=%d\n", udpfd);
        close(udpfd);
    }

    /* Create a Unix domain socket */
    int unixfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (unixfd >= 0) {
        printf("  Created Unix socket: fd=%d\n", unixfd);
        close(unixfd);
    }

    printf("\n");
}

/* ------------------------------------------------------------------
 * Process and system information
 * Produces: getpid, getuid, getgid, uname, getcwd
 * ------------------------------------------------------------------ */
static void do_process_info(void)
{
    printf("=== Process / System Info ===\n");

    printf("  PID:  %d\n", getpid());
    printf("  PPID: %d\n", getppid());
    printf("  UID:  %d\n", getuid());
    printf("  GID:  %d\n", getgid());
    printf("  EUID: %d\n", geteuid());

    char cwd[256];
    if (getcwd(cwd, sizeof(cwd))) {
        printf("  CWD:  %s\n", cwd);
    }

    struct utsname uts;
    if (uname(&uts) == 0) {
        printf("  System: %s %s %s\n", uts.sysname, uts.release, uts.machine);
        printf("  Host:   %s\n", uts.nodename);
    }

    /* Environment variables (generates readlink, openat for /proc) */
    const char *home = getenv("HOME");
    const char *path = getenv("PATH");
    printf("  HOME: %s\n", home ? home : "(unset)");
    printf("  PATH length: %zu\n", path ? strlen(path) : 0);

    printf("\n");
}

/* ------------------------------------------------------------------
 * Time operations
 * Produces: clock_gettime, nanosleep
 * ------------------------------------------------------------------ */
static void do_time_ops(void)
{
    printf("=== Time Operations ===\n");

    /* clock_gettime with different clocks */
    struct timespec ts;

    clock_gettime(CLOCK_REALTIME, &ts);
    printf("  CLOCK_REALTIME:  %ld.%09ld\n", ts.tv_sec, ts.tv_nsec);

    clock_gettime(CLOCK_MONOTONIC, &ts);
    printf("  CLOCK_MONOTONIC: %ld.%09ld\n", ts.tv_sec, ts.tv_nsec);

    /* Short sleep (shows nanosleep syscall) */
    struct timespec sleep_ts = { .tv_sec = 0, .tv_nsec = 1000000 }; /* 1ms */
    printf("  Sleeping 1ms...\n");
    nanosleep(&sleep_ts, NULL);
    printf("  Woke up\n");

    /* time() for variety */
    time_t now = time(NULL);
    printf("  time(): %ld\n", (long)now);

    /* ctime uses localtime internally - generates ltrace output */
    char *time_str = ctime(&now);
    if (time_str) {
        /* Remove trailing newline */
        time_str[strlen(time_str) - 1] = '\0';
        printf("  ctime(): %s\n", time_str);
    }

    printf("\n");
}

/* ------------------------------------------------------------------
 * String operations (for ltrace: strlen, strcpy, strcmp, etc.)
 * ------------------------------------------------------------------ */
static void do_string_ops(void)
{
    printf("=== String Operations (for ltrace) ===\n");

    char buf[256];
    const char *src = "Hello, ltrace!";

    size_t len = strlen(src);
    printf("  strlen(\"%s\") = %zu\n", src, len);

    strcpy(buf, src);
    strcat(buf, " More text.");
    printf("  After strcat: \"%s\"\n", buf);

    int cmp = strcmp("abc", "abd");
    printf("  strcmp(\"abc\", \"abd\") = %d\n", cmp);

    char *found = strstr(buf, "ltrace");
    printf("  strstr found 'ltrace' at offset %ld\n",
           found ? (long)(found - buf) : -1L);

    snprintf(buf, sizeof(buf), "formatted: %d %s %f", 42, "test", 3.14);
    printf("  snprintf: \"%s\"\n", buf);

    printf("\n");
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Trace Target Program ===\n");
    printf("Run with strace or ltrace to see system/library calls.\n\n");

    do_file_io();
    do_memory_ops();
    do_network_ops();
    do_process_info();
    do_time_ops();
    do_string_ops();

    printf("=== Done ===\n");
    printf("Try these commands:\n");
    printf("  strace ./trace_target              # All syscalls\n");
    printf("  strace -c ./trace_target            # Syscall summary\n");
    printf("  strace -T -e trace=file ./trace_target  # File ops with timing\n");
    printf("  ltrace ./trace_target               # Library calls\n");
    printf("  ltrace -c ./trace_target            # Library call summary\n");

    return EXIT_SUCCESS;
}
