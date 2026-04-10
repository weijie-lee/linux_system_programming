/*
 * dup_demo.c - Demonstrate dup() and dup2() behavior
 *
 * This program demonstrates:
 *   1. dup() returns the smallest available fd
 *   2. Duplicated fds share the same struct file (offset, flags)
 *   3. Writing via one fd advances the offset seen by the other
 *   4. dup2() duplicates to a specific fd number
 *   5. FD_CLOEXEC behavior with dup vs F_DUPFD_CLOEXEC
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o dup_demo dup_demo.c
 * Usage: ./dup_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#define TEST_FILE "/tmp/dup_demo.txt"

/*
 * Part 1: Basic dup -- duplicate fd, show shared offset
 */
static int demo_basic_dup(void)
{
    printf("=== Part 1: Basic dup() ===\n\n");

    int fd1 = open(TEST_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd1 < 0) {
        perror("open");
        return -1;
    }
    printf("  Original fd: %d\n", fd1);

    /* Duplicate the fd */
    int fd2 = dup(fd1);
    if (fd2 < 0) {
        perror("dup");
        close(fd1);
        return -1;
    }
    printf("  Duplicated fd: %d (should be smallest available)\n\n", fd2);

    /* Write via fd1 */
    const char *msg1 = "Hello from fd1! ";
    ssize_t w = write(fd1, msg1, strlen(msg1));
    if (w < 0) {
        perror("write fd1");
        close(fd1);
        close(fd2);
        return -1;
    }

    /* Check offsets -- both should be at the same position */
    off_t off1 = lseek(fd1, 0, SEEK_CUR);
    off_t off2 = lseek(fd2, 0, SEEK_CUR);
    printf("  After writing %zd bytes via fd1:\n", w);
    printf("    fd1 offset: %ld\n", (long)off1);
    printf("    fd2 offset: %ld (same -- shared struct file!)\n\n", (long)off2);

    /* Write via fd2 -- offset continues from where fd1 left off */
    const char *msg2 = "Hello from fd2!\n";
    w = write(fd2, msg2, strlen(msg2));
    if (w < 0) {
        perror("write fd2");
        close(fd1);
        close(fd2);
        return -1;
    }

    off1 = lseek(fd1, 0, SEEK_CUR);
    off2 = lseek(fd2, 0, SEEK_CUR);
    printf("  After writing %zd bytes via fd2:\n", w);
    printf("    fd1 offset: %ld\n", (long)off1);
    printf("    fd2 offset: %ld (both advanced)\n\n", (long)off2);

    /* Read back the file to verify continuous content */
    lseek(fd1, 0, SEEK_SET);
    char buf[128] = {0};
    ssize_t n = read(fd1, buf, sizeof(buf) - 1);
    if (n > 0) {
        printf("  File content: \"%s\"\n", buf);
        printf("  (Both writes contributed to a continuous stream)\n");
    }

    close(fd1);
    close(fd2);
    return 0;
}

/*
 * Part 2: dup2 -- duplicate to a specific fd
 */
static int demo_dup2(void)
{
    printf("\n=== Part 2: dup2() -- Duplicate to Specific fd ===\n\n");

    int fd1 = open(TEST_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd1 < 0) {
        perror("open");
        return -1;
    }

    /* Open another file to occupy a fd */
    int fd_other = open("/dev/null", O_WRONLY);
    if (fd_other < 0) {
        perror("open /dev/null");
        close(fd1);
        return -1;
    }
    printf("  fd1 = %d (test file)\n", fd1);
    printf("  fd_other = %d (/dev/null)\n\n", fd_other);

    /* dup2: make fd_other point to the same file as fd1 */
    printf("  Calling dup2(fd1=%d, fd_other=%d)...\n", fd1, fd_other);
    int result = dup2(fd1, fd_other);
    if (result < 0) {
        perror("dup2");
        close(fd1);
        close(fd_other);
        return -1;
    }
    printf("  dup2 returned: %d\n", result);
    printf("  fd_other(%d) now points to the same file as fd1(%d)\n\n", fd_other, fd1);

    /* Write via fd_other -- goes to test file, not /dev/null */
    const char *msg = "Written via dup2'd fd!\n";
    write(fd_other, msg, strlen(msg));

    /* Verify by reading via fd1 */
    lseek(fd1, 0, SEEK_SET);
    char buf[128] = {0};
    ssize_t n = read(fd1, buf, sizeof(buf) - 1);
    if (n > 0) {
        printf("  Read via fd1: \"%s\"", buf);
    }

    /* dup2 with oldfd == newfd */
    printf("\n  dup2(%d, %d) where oldfd==newfd: ", fd1, fd1);
    result = dup2(fd1, fd1);
    if (result >= 0) {
        printf("returns %d (no-op, just returns newfd)\n", result);
    }

    close(fd1);
    close(fd_other);
    return 0;
}

/*
 * Part 3: Demonstrate shared flags
 */
static int demo_shared_flags(void)
{
    printf("\n=== Part 3: Shared File Status Flags ===\n\n");

    int fd1 = open(TEST_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd1 < 0) {
        perror("open");
        return -1;
    }

    int fd2 = dup(fd1);
    if (fd2 < 0) {
        perror("dup");
        close(fd1);
        return -1;
    }

    /* Get flags via fd1 */
    int flags1 = fcntl(fd1, F_GETFL);
    int flags2 = fcntl(fd2, F_GETFL);
    printf("  Initial flags:\n");
    printf("    fd1 flags: 0x%x (O_RDWR=%d)\n", flags1, (flags1 & O_ACCMODE) == O_RDWR);
    printf("    fd2 flags: 0x%x (same)\n\n", flags2);

    /* Set O_APPEND on fd1 -- fd2 should also see it */
    printf("  Setting O_APPEND on fd1...\n");
    int new_flags = flags1 | O_APPEND;
    if (fcntl(fd1, F_SETFL, new_flags) < 0) {
        perror("fcntl F_SETFL");
        close(fd1);
        close(fd2);
        return -1;
    }

    flags1 = fcntl(fd1, F_GETFL);
    flags2 = fcntl(fd2, F_GETFL);
    printf("    fd1 O_APPEND: %s\n", (flags1 & O_APPEND) ? "YES" : "NO");
    printf("    fd2 O_APPEND: %s (shared!)\n\n", (flags2 & O_APPEND) ? "YES" : "NO");

    close(fd1);
    close(fd2);
    return 0;
}

/*
 * Part 4: FD_CLOEXEC behavior
 */
static int demo_cloexec(void)
{
    printf("=== Part 4: FD_CLOEXEC with dup ===\n\n");

    /* Open with O_CLOEXEC */
    int fd1 = open(TEST_FILE, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd1 < 0) {
        perror("open");
        return -1;
    }

    int fd1_flags = fcntl(fd1, F_GETFD);
    printf("  fd1 (opened with O_CLOEXEC):\n");
    printf("    FD_CLOEXEC: %s\n\n", (fd1_flags & FD_CLOEXEC) ? "YES" : "NO");

    /* dup() clears FD_CLOEXEC */
    int fd2 = dup(fd1);
    if (fd2 < 0) {
        perror("dup");
        close(fd1);
        return -1;
    }
    int fd2_flags = fcntl(fd2, F_GETFD);
    printf("  fd2 = dup(fd1):\n");
    printf("    FD_CLOEXEC: %s (dup CLEARS it!)\n\n", (fd2_flags & FD_CLOEXEC) ? "YES" : "NO");

    /* F_DUPFD_CLOEXEC preserves it */
    int fd3 = fcntl(fd1, F_DUPFD_CLOEXEC, 0);
    if (fd3 < 0) {
        perror("fcntl F_DUPFD_CLOEXEC");
        close(fd1);
        close(fd2);
        return -1;
    }
    int fd3_flags = fcntl(fd3, F_GETFD);
    printf("  fd3 = fcntl(fd1, F_DUPFD_CLOEXEC, 0):\n");
    printf("    FD_CLOEXEC: %s (preserved!)\n\n", (fd3_flags & FD_CLOEXEC) ? "YES" : "NO");

    printf("  Summary:\n");
    printf("    dup/dup2        -> FD_CLOEXEC is CLEARED on the new fd\n");
    printf("    F_DUPFD_CLOEXEC -> FD_CLOEXEC is SET on the new fd\n");
    printf("    dup3(O_CLOEXEC) -> FD_CLOEXEC is SET on the new fd\n");

    close(fd1);
    close(fd2);
    close(fd3);
    return 0;
}

int main(void)
{
    printf("=====================================\n");
    printf("     dup / dup2 Demo Program\n");
    printf("=====================================\n\n");

    int rc = 0;
    rc |= demo_basic_dup();
    rc |= demo_dup2();
    rc |= demo_shared_flags();
    rc |= demo_cloexec();

    /* Cleanup */
    unlink(TEST_FILE);

    printf("\n=====================================\n");
    printf("  Key takeaway: dup'd fds share the\n");
    printf("  same struct file (offset + flags),\n");
    printf("  but FD_CLOEXEC is per-fd.\n");
    printf("=====================================\n");

    return rc ? EXIT_FAILURE : EXIT_SUCCESS;
}
