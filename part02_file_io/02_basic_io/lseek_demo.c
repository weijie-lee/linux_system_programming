/*
 * lseek_demo.c - Demonstrate lseek() functionality
 *
 * This program demonstrates:
 *   1. Getting current file offset with SEEK_CUR
 *   2. Getting file size with SEEK_END
 *   3. Seeking to arbitrary positions (SEEK_SET)
 *   4. Creating file holes (sparse files)
 *   5. Comparing logical size vs disk usage for sparse files
 *   6. Seeking on non-seekable fds (pipe) fails with ESPIPE
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o lseek_demo lseek_demo.c
 * Usage: ./lseek_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>

#define DEMO_FILE   "/tmp/lseek_demo.txt"
#define SPARSE_FILE "/tmp/lseek_sparse.bin"

/* Demonstrate basic lseek operations */
static int demo_basic_lseek(void)
{
    printf("=== Part 1: Basic lseek Operations ===\n\n");

    /* Create and write test data */
    int fd = open(DEMO_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return -1;
    }

    const char *data = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    size_t data_len = strlen(data);
    if (write(fd, data, data_len) < 0) {
        perror("write");
        close(fd);
        return -1;
    }
    printf("[1] Wrote %zu bytes: \"%s\"\n\n", data_len, data);

    /* Get current offset after write */
    off_t cur = lseek(fd, 0, SEEK_CUR);
    printf("[2] Current offset (SEEK_CUR, 0): %ld (should be %zu)\n",
           (long)cur, data_len);

    /* Get file size using SEEK_END */
    off_t size = lseek(fd, 0, SEEK_END);
    printf("[3] File size (SEEK_END, 0): %ld bytes\n", (long)size);

    /* Seek to beginning */
    off_t begin = lseek(fd, 0, SEEK_SET);
    printf("[4] After SEEK_SET to 0: offset = %ld\n", (long)begin);

    /* Read first 5 characters */
    char buf[6] = {0};
    ssize_t n = read(fd, buf, 5);
    if (n > 0) {
        printf("[5] Read 5 chars from beginning: \"%s\"\n", buf);
    }

    /* Seek to position 10 and read */
    lseek(fd, 10, SEEK_SET);
    memset(buf, 0, sizeof(buf));
    n = read(fd, buf, 5);
    if (n > 0) {
        printf("[6] Read 5 chars from offset 10: \"%s\" (should be \"KLMNO\")\n", buf);
    }

    /* Seek backward from current position */
    off_t pos_before = lseek(fd, 0, SEEK_CUR);
    off_t pos_after = lseek(fd, -3, SEEK_CUR);
    printf("[7] Seek backward: from %ld, SEEK_CUR(-3) -> %ld\n",
           (long)pos_before, (long)pos_after);

    memset(buf, 0, sizeof(buf));
    n = read(fd, buf, 3);
    if (n > 0) {
        printf("    Read 3 chars: \"%s\" (re-read the last 3 chars)\n", buf);
    }

    /* Seek from end */
    lseek(fd, -5, SEEK_END);
    memset(buf, 0, sizeof(buf));
    n = read(fd, buf, 5);
    if (n > 0) {
        printf("[8] SEEK_END(-5), read 5: \"%s\" (last 5 chars)\n", buf);
    }

    close(fd);
    return 0;
}

/* Demonstrate file holes (sparse files) */
static int demo_sparse_file(void)
{
    printf("\n=== Part 2: File Holes (Sparse Files) ===\n\n");

    int fd = open(SPARSE_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return -1;
    }

    /* Write a header at the beginning */
    const char *header = "HEADER";
    if (write(fd, header, strlen(header)) < 0) {
        perror("write header");
        close(fd);
        return -1;
    }
    printf("[1] Wrote \"%s\" at offset 0\n", header);

    /* Create a 1MB hole by seeking past end of file */
    off_t hole_offset = 1024 * 1024;  /* 1 MB */
    off_t new_pos = lseek(fd, hole_offset, SEEK_SET);
    if (new_pos == (off_t)-1) {
        perror("lseek to create hole");
        close(fd);
        return -1;
    }
    printf("[2] Seeked to offset %ld (1 MB) -- creating a hole\n", (long)new_pos);

    /* Write footer after the hole */
    const char *footer = "FOOTER";
    if (write(fd, footer, strlen(footer)) < 0) {
        perror("write footer");
        close(fd);
        return -1;
    }
    printf("[3] Wrote \"%s\" at offset %ld\n", footer, (long)hole_offset);

    /* Check file size vs disk usage */
    struct stat st;
    if (fstat(fd, &st) < 0) {
        perror("fstat");
        close(fd);
        return -1;
    }

    printf("\n[4] File statistics:\n");
    printf("    Logical size (st_size):    %ld bytes (%.2f KB)\n",
           (long)st.st_size, (double)st.st_size / 1024.0);
    printf("    Disk blocks (st_blocks):   %ld (512-byte blocks)\n",
           (long)st.st_blocks);
    printf("    Actual disk usage:         %ld bytes (%.2f KB)\n",
           (long)st.st_blocks * 512, (double)st.st_blocks * 512.0 / 1024.0);
    printf("    Savings from sparse file:  %.1f%%\n",
           (1.0 - (double)(st.st_blocks * 512) / (double)st.st_size) * 100.0);

    /* Verify the hole reads as zeros */
    printf("\n[5] Reading from the hole region (should be all zeros):\n");
    lseek(fd, 100, SEEK_SET);  /* Seek into the hole */
    unsigned char hole_buf[32];
    ssize_t n = read(fd, hole_buf, sizeof(hole_buf));
    if (n > 0) {
        int all_zero = 1;
        printf("    Read %zd bytes from offset 100: ", n);
        for (ssize_t i = 0; i < n && i < 16; i++) {
            printf("%02x ", hole_buf[i]);
            if (hole_buf[i] != 0) all_zero = 0;
        }
        printf("...\n");
        printf("    All zeros: %s\n", all_zero ? "YES (hole region)" : "NO (unexpected!)");
    }

    /* Verify we can read back the header and footer */
    printf("\n[6] Verifying header and footer:\n");

    char verify_buf[16] = {0};
    lseek(fd, 0, SEEK_SET);
    n = read(fd, verify_buf, strlen(header));
    if (n > 0) {
        verify_buf[n] = '\0';
        printf("    Header at offset 0: \"%s\" %s\n",
               verify_buf,
               strcmp(verify_buf, header) == 0 ? "(OK)" : "(MISMATCH!)");
    }

    memset(verify_buf, 0, sizeof(verify_buf));
    lseek(fd, hole_offset, SEEK_SET);
    n = read(fd, verify_buf, strlen(footer));
    if (n > 0) {
        verify_buf[n] = '\0';
        printf("    Footer at offset %ld: \"%s\" %s\n",
               (long)hole_offset, verify_buf,
               strcmp(verify_buf, footer) == 0 ? "(OK)" : "(MISMATCH!)");
    }

    close(fd);
    return 0;
}

/* Demonstrate that lseek fails on non-seekable file descriptors */
static int demo_non_seekable(void)
{
    printf("\n=== Part 3: lseek on Non-Seekable FDs ===\n\n");

    /* Test with a pipe */
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        return -1;
    }

    off_t pos = lseek(pipefd[0], 0, SEEK_CUR);
    if (pos == (off_t)-1) {
        printf("[1] lseek on pipe read end:  FAILED as expected\n");
        printf("    errno = %d (%s)\n", errno, strerror(errno));
    } else {
        printf("[1] lseek on pipe: unexpectedly succeeded (pos=%ld)\n", (long)pos);
    }

    close(pipefd[0]);
    close(pipefd[1]);

    /* Test with stdin (if it's a terminal) */
    pos = lseek(STDIN_FILENO, 0, SEEK_CUR);
    if (pos == (off_t)-1) {
        printf("[2] lseek on stdin (terminal): FAILED as expected\n");
        printf("    errno = %d (%s)\n", errno, strerror(errno));
    } else {
        printf("[2] lseek on stdin: pos=%ld (stdin is a regular file/redirected)\n",
               (long)pos);
    }

    return 0;
}

/* Demonstrate using lseek to get file size without reading */
static int demo_file_size(void)
{
    printf("\n=== Part 4: Get File Size via lseek ===\n\n");

    int fd = open(DEMO_FILE, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return -1;
    }

    /* Save current position */
    off_t saved = lseek(fd, 0, SEEK_CUR);

    /* Seek to end to get size */
    off_t size = lseek(fd, 0, SEEK_END);

    /* Restore position */
    lseek(fd, saved, SEEK_SET);

    printf("[1] File '%s' size: %ld bytes\n", DEMO_FILE, (long)size);
    printf("    (Position restored to %ld after size query)\n", (long)saved);

    /* Compare with stat */
    struct stat st;
    if (fstat(fd, &st) == 0) {
        printf("[2] stat reports size: %ld bytes %s\n",
               (long)st.st_size,
               st.st_size == size ? "(matches)" : "(MISMATCH!)");
    }

    close(fd);
    return 0;
}

int main(void)
{
    printf("====================================\n");
    printf("        lseek Demo Program\n");
    printf("====================================\n\n");

    int rc = 0;

    rc |= demo_basic_lseek();
    rc |= demo_sparse_file();
    rc |= demo_non_seekable();
    rc |= demo_file_size();

    /* Cleanup */
    printf("\n=== Cleanup ===\n");
    unlink(DEMO_FILE);
    unlink(SPARSE_FILE);
    printf("Temporary files removed.\n");

    return rc ? EXIT_FAILURE : EXIT_SUCCESS;
}
