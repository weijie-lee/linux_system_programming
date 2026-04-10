/*
 * open_read_write.c - Complete file I/O demonstration
 *
 * This program demonstrates the full lifecycle of file I/O:
 *   1. Create a new file with open() + O_CREAT
 *   2. Write structured data to the file
 *   3. Close the file
 *   4. Reopen the file in read-only mode
 *   5. Read the data back and verify correctness
 *   6. Show O_APPEND behavior
 *   7. Show O_EXCL behavior
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o open_read_write open_read_write.c
 * Usage: ./open_read_write
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>

#define TEST_FILE   "/tmp/basic_io_demo.txt"
#define APPEND_FILE "/tmp/basic_io_append.txt"
#define EXCL_FILE   "/tmp/basic_io_excl.txt"

/* Write exactly n bytes, handling partial writes and EINTR */
static ssize_t write_all(int fd, const void *buf, size_t n)
{
    const char *p = (const char *)buf;
    size_t remaining = n;

    while (remaining > 0) {
        ssize_t w = write(fd, p, remaining);
        if (w < 0) {
            if (errno == EINTR)
                continue;   /* interrupted by signal, retry */
            return -1;      /* real error */
        }
        p += w;
        remaining -= (size_t)w;
    }
    return (ssize_t)n;
}

/* Read exactly n bytes (or until EOF), handling partial reads and EINTR */
static ssize_t read_all(int fd, void *buf, size_t n)
{
    char *p = (char *)buf;
    size_t total = 0;

    while (total < n) {
        ssize_t r = read(fd, p, n - total);
        if (r < 0) {
            if (errno == EINTR)
                continue;   /* interrupted by signal, retry */
            return -1;      /* real error */
        }
        if (r == 0)
            break;          /* EOF reached */
        p += r;
        total += (size_t)r;
    }
    return (ssize_t)total;
}

/* Demonstrate basic create/write/close/reopen/read/verify cycle */
static int demo_basic_io(void)
{
    printf("=== Part 1: Basic Create/Write/Read Cycle ===\n\n");

    /* --- Step 1: Create and write --- */
    printf("[1] Creating file '%s' with O_CREAT | O_TRUNC...\n", TEST_FILE);

    int fd = open(TEST_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open(%s, O_CREAT): %s\n", TEST_FILE, strerror(errno));
        return -1;
    }
    printf("    Opened successfully, fd = %d\n", fd);

    /* Write several lines */
    const char *lines[] = {
        "Line 1: Hello from open/read/write demo!\n",
        "Line 2: This is basic Linux file I/O.\n",
        "Line 3: Each write() is a system call.\n",
        "Line 4: No buffering happens in user space.\n",
        "Line 5: End of test data.\n"
    };
    size_t num_lines = sizeof(lines) / sizeof(lines[0]);
    size_t total_written = 0;

    for (size_t i = 0; i < num_lines; i++) {
        size_t len = strlen(lines[i]);
        ssize_t w = write_all(fd, lines[i], len);
        if (w < 0) {
            fprintf(stderr, "write: %s\n", strerror(errno));
            close(fd);
            return -1;
        }
        total_written += (size_t)w;
        printf("    Wrote line %zu (%zu bytes)\n", i + 1, len);
    }
    printf("    Total written: %zu bytes\n", total_written);

    /* --- Step 2: Close --- */
    printf("\n[2] Closing file...\n");
    if (close(fd) < 0) {
        fprintf(stderr, "close: %s\n", strerror(errno));
        return -1;
    }
    printf("    File closed.\n");

    /* --- Step 3: Reopen in read-only mode --- */
    printf("\n[3] Reopening file in O_RDONLY mode...\n");
    fd = open(TEST_FILE, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "open(%s, O_RDONLY): %s\n", TEST_FILE, strerror(errno));
        return -1;
    }
    printf("    Reopened, fd = %d\n", fd);

    /* --- Step 4: Read back the entire content --- */
    printf("\n[4] Reading file contents:\n");
    printf("    -------- begin --------\n");

    char buf[256];
    ssize_t n;
    size_t total_read = 0;

    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("%s", buf);
        total_read += (size_t)n;
    }

    if (n < 0) {
        fprintf(stderr, "\n    read error: %s\n", strerror(errno));
        close(fd);
        return -1;
    }

    printf("    -------- end --------\n");
    printf("    Total read: %zu bytes\n", total_read);

    /* --- Step 5: Verify --- */
    printf("\n[5] Verification: ");
    if (total_read == total_written) {
        printf("PASS (read %zu == written %zu)\n", total_read, total_written);
    } else {
        printf("FAIL (read %zu != written %zu)\n", total_read, total_written);
    }

    close(fd);
    return 0;
}

/* Demonstrate O_APPEND behavior */
static int demo_append(void)
{
    printf("\n=== Part 2: O_APPEND Atomicity ===\n\n");

    /* Create file with initial content */
    int fd = open(APPEND_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return -1;
    }

    const char *initial = "Initial content.\n";
    write_all(fd, initial, strlen(initial));
    close(fd);

    /* Reopen with O_APPEND */
    fd = open(APPEND_FILE, O_WRONLY | O_APPEND);
    if (fd < 0) {
        fprintf(stderr, "open(O_APPEND): %s\n", strerror(errno));
        return -1;
    }

    printf("[1] File opened with O_APPEND. Current offset:\n");
    off_t pos = lseek(fd, 0, SEEK_CUR);
    printf("    lseek(fd, 0, SEEK_CUR) = %ld\n", (long)pos);
    printf("    (Note: offset starts at 0, but O_APPEND seeks to end before each write)\n");

    /* Append several lines */
    for (int i = 1; i <= 3; i++) {
        char line[64];
        int len = snprintf(line, sizeof(line), "Appended line %d.\n", i);
        write_all(fd, line, (size_t)len);
    }

    /* Try to lseek to beginning and write -- O_APPEND overrides! */
    printf("\n[2] Seeking to offset 0 and writing (O_APPEND overrides lseek)...\n");
    lseek(fd, 0, SEEK_SET);
    const char *override_test = "This goes to the END despite lseek to 0!\n";
    write_all(fd, override_test, strlen(override_test));

    close(fd);

    /* Read and display the file */
    fd = open(APPEND_FILE, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return -1;
    }

    printf("\n[3] File contents (notice append-only behavior):\n");
    printf("    -------- begin --------\n");
    char buf[512];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("    %s", buf);
    }
    printf("    -------- end --------\n");

    close(fd);
    return 0;
}

/* Demonstrate O_EXCL behavior */
static int demo_excl(void)
{
    printf("\n=== Part 3: O_EXCL Exclusive Creation ===\n\n");

    /* Remove if exists from previous run */
    unlink(EXCL_FILE);

    /* First creation should succeed */
    printf("[1] First open with O_CREAT | O_EXCL...\n");
    int fd = open(EXCL_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        fprintf(stderr, "    Unexpected failure: %s\n", strerror(errno));
        return -1;
    }
    printf("    Success! fd = %d\n", fd);
    write_all(fd, "Exclusive!\n", 11);
    close(fd);

    /* Second creation should fail with EEXIST */
    printf("\n[2] Second open with O_CREAT | O_EXCL (same file)...\n");
    fd = open(EXCL_FILE, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        printf("    Expected failure: %s (errno=%d)\n", strerror(errno), errno);
        if (errno == EEXIST) {
            printf("    This is the correct behavior -- O_EXCL prevents overwriting.\n");
        }
    } else {
        printf("    Unexpected success!\n");
        close(fd);
    }

    return 0;
}

int main(void)
{
    printf("====================================\n");
    printf("   open/read/write/close Demo\n");
    printf("====================================\n\n");

    int rc = 0;

    rc |= demo_basic_io();
    rc |= demo_append();
    rc |= demo_excl();

    /* Cleanup temp files */
    printf("\n=== Cleanup ===\n");
    unlink(TEST_FILE);
    unlink(APPEND_FILE);
    unlink(EXCL_FILE);
    printf("Temporary files removed.\n");

    return rc ? EXIT_FAILURE : EXIT_SUCCESS;
}
