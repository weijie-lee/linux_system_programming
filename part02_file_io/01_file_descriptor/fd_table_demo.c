/*
 * fd_table_demo.c - Demonstrate file descriptor table behavior
 *
 * This program shows:
 *   1. File descriptors are allocated as smallest available integers
 *   2. /proc/self/fd reveals all open file descriptors
 *   3. After close(), the fd number is reused by the next open()
 *   4. Default fd 0,1,2 are stdin/stdout/stderr
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o fd_table_demo fd_table_demo.c
 * Usage: ./fd_table_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>

/* Print all open file descriptors by reading /proc/self/fd */
static void show_open_fds(const char *label)
{
    printf("\n=== %s ===\n", label);

    DIR *dir = opendir("/proc/self/fd");
    if (dir == NULL) {
        perror("opendir /proc/self/fd");
        return;
    }

    struct dirent *entry;
    printf("Open fds: ");
    while ((entry = readdir(dir)) != NULL) {
        /* Skip "." and ".." */
        if (entry->d_name[0] == '.')
            continue;

        int fd_num = atoi(entry->d_name);

        /* Skip the fd used by opendir itself */
        int dir_fd = dirfd(dir);
        if (fd_num == dir_fd)
            continue;

        /* Read the symlink target to see what the fd points to */
        char link_path[256];
        char target[256];
        snprintf(link_path, sizeof(link_path), "/proc/self/fd/%d", fd_num);
        ssize_t len = readlink(link_path, target, sizeof(target) - 1);
        if (len > 0) {
            target[len] = '\0';
            printf("\n  fd %d -> %s", fd_num, target);
        } else {
            printf("\n  fd %d -> (unknown)", fd_num);
        }
    }
    printf("\n");

    closedir(dir);
}

/* Read and print /proc/self/fdinfo/<fd> to see offset and flags */
static void show_fdinfo(int fd)
{
    char path[64];
    snprintf(path, sizeof(path), "/proc/self/fdinfo/%d", fd);

    int info_fd = open(path, O_RDONLY);
    if (info_fd < 0) {
        perror("open fdinfo");
        return;
    }

    char buf[512];
    ssize_t n = read(info_fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("  fdinfo for fd %d:\n%s", fd, buf);
    }
    close(info_fd);
}

int main(void)
{
    printf("=== File Descriptor Table Demo ===\n\n");

    /* Step 1: Show default fds (0, 1, 2) */
    printf("[Step 1] Default file descriptors:\n");
    printf("  STDIN_FILENO  = %d\n", STDIN_FILENO);
    printf("  STDOUT_FILENO = %d\n", STDOUT_FILENO);
    printf("  STDERR_FILENO = %d\n", STDERR_FILENO);

    show_open_fds("Initial state (only stdin/stdout/stderr)");

    /* Step 2: Open several files, observe fd numbers */
    printf("\n[Step 2] Opening 4 temporary files...\n");

    /* Create temporary files */
    const char *tmpfiles[] = {
        "/tmp/fd_demo_a.txt",
        "/tmp/fd_demo_b.txt",
        "/tmp/fd_demo_c.txt",
        "/tmp/fd_demo_d.txt"
    };
    int fds[4];

    for (int i = 0; i < 4; i++) {
        fds[i] = open(tmpfiles[i], O_RDWR | O_CREAT | O_TRUNC, 0644);
        if (fds[i] < 0) {
            fprintf(stderr, "open(%s): %s\n", tmpfiles[i], strerror(errno));
            /* Clean up already opened fds */
            for (int j = 0; j < i; j++) {
                close(fds[j]);
                unlink(tmpfiles[j]);
            }
            return EXIT_FAILURE;
        }
        printf("  Opened '%s' -> fd %d\n", tmpfiles[i], fds[i]);
    }

    show_open_fds("After opening 4 files");

    /* Step 3: Demonstrate fd reuse after close */
    printf("\n[Step 3] Closing fd %d (%s)...\n", fds[1], tmpfiles[1]);
    if (close(fds[1]) < 0) {
        perror("close");
        /* Continue anyway for demo purposes */
    }

    printf("  Closing fd %d (%s)...\n", fds[2], tmpfiles[2]);
    if (close(fds[2]) < 0) {
        perror("close");
    }

    show_open_fds("After closing fd 4 and fd 5");

    /* Open a new file -- should reuse the smallest available fd */
    const char *new_file = "/tmp/fd_demo_new.txt";
    int new_fd = open(new_file, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (new_fd < 0) {
        perror("open new file");
        goto cleanup;
    }
    printf("\n  Opened '%s' -> fd %d (reused smallest free fd!)\n",
           new_file, new_fd);

    show_open_fds("After opening new file (fd reuse)");

    /* Step 4: Write data and show fdinfo (offset) */
    printf("\n[Step 4] Writing data and inspecting fdinfo...\n");

    const char *msg = "Hello, file descriptor world!\n";
    ssize_t written = write(fds[0], msg, strlen(msg));
    if (written < 0) {
        perror("write");
        goto cleanup;
    }
    printf("  Wrote %zd bytes to fd %d\n", written, fds[0]);
    show_fdinfo(fds[0]);

    /* Step 5: Show that fd numbers are per-process */
    printf("\n[Step 5] fd is per-process -- child gets its own fd table copy\n");
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        goto cleanup;
    }

    if (pid == 0) {
        /* Child process */
        printf("\n  [Child PID %d] Inherited fds from parent.\n", getpid());

        /* Write more data -- this affects the SHARED struct file offset */
        const char *child_msg = "Child wrote this!\n";
        ssize_t cw = write(fds[0], child_msg, strlen(child_msg));
        if (cw < 0) {
            perror("child write");
        } else {
            printf("  [Child] Wrote %zd bytes to inherited fd %d\n", cw, fds[0]);
        }

        /* Show child's fdinfo -- offset should reflect both writes */
        show_fdinfo(fds[0]);
        _exit(EXIT_SUCCESS);
    } else {
        /* Parent process -- wait for child */
        int status;
        if (waitpid(pid, &status, 0) < 0) {
            perror("waitpid");
        }

        /* Parent's offset was also advanced by child's write (shared struct file) */
        off_t offset = lseek(fds[0], 0, SEEK_CUR);
        printf("\n  [Parent PID %d] After child exited:\n", getpid());
        printf("  Current offset of fd %d = %ld (shared with child!)\n",
               fds[0], (long)offset);
    }

cleanup:
    /* Clean up */
    printf("\n[Cleanup] Closing remaining fds and removing temp files...\n");
    close(fds[0]);
    close(fds[3]);
    close(new_fd);

    for (int i = 0; i < 4; i++)
        unlink(tmpfiles[i]);
    unlink(new_file);

    printf("\nDone.\n");
    return EXIT_SUCCESS;
}
