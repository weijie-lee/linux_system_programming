/*
 * flock_demo.c - Demonstrate flock() whole-file locking
 *
 * This program demonstrates:
 *   1. Two processes competing for an exclusive lock
 *   2. Shared locks (multiple holders allowed)
 *   3. Non-blocking lock attempts (LOCK_NB)
 *   4. Lock behavior across fork (shared struct file)
 *   5. Lock release on close
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o flock_demo flock_demo.c
 * Usage: ./flock_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>

#define LOCK_FILE "/tmp/flock_demo.lock"
#define DATA_FILE "/tmp/flock_demo.txt"

/* Get current time as a string for logging */
static void timestamp(char *buf, size_t size)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    snprintf(buf, size, "%ld.%03ld", (long)ts.tv_sec % 100, ts.tv_nsec / 1000000);
}

/*
 * Part 1: Two processes competing for exclusive lock
 */
static void demo_exclusive_lock(void)
{
    printf("=== Part 1: Exclusive Lock Competition ===\n\n");

    /* Create the lock file */
    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(fd);
        return;
    }

    char ts[32];
    const char *role = (pid == 0) ? "Child " : "Parent";

    if (pid == 0) {
        /* Child: give parent a tiny head start */
        usleep(50000);
    }

    /* Both processes try to acquire exclusive lock */
    timestamp(ts, sizeof(ts));
    printf("  [%s] [%s] Requesting LOCK_EX...\n", ts, role);
    fflush(stdout);

    if (flock(fd, LOCK_EX) < 0) {
        perror("flock");
        if (pid == 0) _exit(1);
        return;
    }

    timestamp(ts, sizeof(ts));
    printf("  [%s] [%s] Got exclusive lock! Working...\n", ts, role);
    fflush(stdout);

    /* Simulate some work while holding the lock */
    usleep(500000);  /* 500ms */

    timestamp(ts, sizeof(ts));
    printf("  [%s] [%s] Releasing lock.\n", ts, role);
    fflush(stdout);

    flock(fd, LOCK_UN);

    if (pid == 0) {
        close(fd);
        _exit(0);
    } else {
        int status;
        waitpid(pid, &status, 0);
        close(fd);
    }

    printf("\n");
}

/*
 * Part 2: Shared locks (multiple readers)
 */
static void demo_shared_lock(void)
{
    printf("=== Part 2: Shared Locks (Multiple Readers) ===\n\n");

    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    /* Fork 3 children, each gets a shared lock */
    for (int i = 0; i < 3; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }

        if (pid == 0) {
            char ts[32];
            char label[16];
            snprintf(label, sizeof(label), "Reader %d", i);

            /* Each child opens independently to get its own struct file */
            int child_fd = open(LOCK_FILE, O_RDONLY);
            if (child_fd < 0) {
                perror("open in child");
                _exit(1);
            }
            close(fd);  /* close the inherited fd */

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s] Requesting LOCK_SH...\n", ts, label);
            fflush(stdout);

            if (flock(child_fd, LOCK_SH) < 0) {
                perror("flock LOCK_SH");
                _exit(1);
            }

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s] Got shared lock! Holding for 300ms...\n", ts, label);
            fflush(stdout);

            usleep(300000);

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s] Releasing shared lock.\n", ts, label);
            fflush(stdout);

            flock(child_fd, LOCK_UN);
            close(child_fd);
            _exit(0);
        }
    }

    close(fd);

    /* Wait for all children */
    for (int i = 0; i < 3; i++) {
        wait(NULL);
    }

    printf("  All readers finished (notice they ran concurrently).\n\n");
}

/*
 * Part 3: Non-blocking lock (LOCK_NB)
 */
static void demo_nonblocking(void)
{
    printf("=== Part 3: Non-Blocking Lock (LOCK_NB) ===\n\n");

    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    /* Parent acquires exclusive lock */
    printf("  [Parent] Acquiring exclusive lock...\n");
    if (flock(fd, LOCK_EX) < 0) {
        perror("flock");
        close(fd);
        return;
    }
    printf("  [Parent] Got lock. Forking child...\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        flock(fd, LOCK_UN);
        close(fd);
        return;
    }

    if (pid == 0) {
        /* Child opens independently (needs its own struct file for independent lock) */
        int child_fd = open(LOCK_FILE, O_RDWR);
        if (child_fd < 0) {
            perror("child open");
            _exit(1);
        }

        /* Try non-blocking lock */
        printf("  [Child]  Trying LOCK_EX | LOCK_NB...\n");
        if (flock(child_fd, LOCK_EX | LOCK_NB) < 0) {
            if (errno == EWOULDBLOCK) {
                printf("  [Child]  EWOULDBLOCK -- lock is held by parent!\n");
                printf("  [Child]  This is the expected behavior with LOCK_NB.\n");
            } else {
                perror("flock NB");
            }
        } else {
            printf("  [Child]  Unexpectedly got the lock!\n");
            flock(child_fd, LOCK_UN);
        }

        close(child_fd);
        _exit(0);
    }

    int status;
    waitpid(pid, &status, 0);

    flock(fd, LOCK_UN);
    close(fd);
    printf("\n");
}

/*
 * Part 4: Practical example -- protected file writing
 */
static void demo_protected_write(void)
{
    printf("=== Part 4: Protected File Writing ===\n\n");

    /* Fork 4 children, each writes to the same file with lock protection */
    const int num_children = 4;
    const int lines_per_child = 5;

    /* Create/truncate the data file */
    int dfd = open(DATA_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (dfd < 0) {
        perror("open data file");
        return;
    }
    close(dfd);

    for (int i = 0; i < num_children; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }

        if (pid == 0) {
            int fd = open(DATA_FILE, O_WRONLY | O_APPEND);
            if (fd < 0) {
                perror("open data");
                _exit(1);
            }

            for (int j = 0; j < lines_per_child; j++) {
                /* Acquire lock before writing */
                if (flock(fd, LOCK_EX) < 0) {
                    perror("flock");
                    break;
                }

                char line[64];
                int len = snprintf(line, sizeof(line),
                                   "Process %d (pid %d): line %d\n",
                                   i, getpid(), j + 1);
                write(fd, line, (size_t)len);

                /* Small delay while holding lock (simulate work) */
                usleep(10000);

                flock(fd, LOCK_UN);

                /* Small delay without lock (give others a chance) */
                usleep(5000);
            }

            close(fd);
            _exit(0);
        }
    }

    /* Wait for all children */
    for (int i = 0; i < num_children; i++) {
        wait(NULL);
    }

    /* Read and display the file */
    printf("  Data file contents (each line is complete -- no corruption):\n");
    dfd = open(DATA_FILE, O_RDONLY);
    if (dfd >= 0) {
        char buf[1024];
        ssize_t n;
        while ((n = read(dfd, buf, sizeof(buf) - 1)) > 0) {
            buf[n] = '\0';
            /* Indent each line */
            char *line = buf;
            char *nl;
            while ((nl = strchr(line, '\n')) != NULL) {
                *nl = '\0';
                printf("    %s\n", line);
                line = nl + 1;
            }
        }
        close(dfd);
    }

    /* Verify: count lines */
    dfd = open(DATA_FILE, O_RDONLY);
    if (dfd >= 0) {
        char buf[2048];
        ssize_t n = read(dfd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            int line_count = 0;
            for (ssize_t i = 0; i < n; i++) {
                if (buf[i] == '\n') line_count++;
            }
            printf("\n  Total lines: %d (expected: %d)\n",
                   line_count, num_children * lines_per_child);
        }
        close(dfd);
    }
    printf("\n");
}

int main(void)
{
    printf("==========================================\n");
    printf("        flock() Locking Demo\n");
    printf("==========================================\n\n");

    demo_exclusive_lock();
    demo_shared_lock();
    demo_nonblocking();
    demo_protected_write();

    /* Cleanup */
    unlink(LOCK_FILE);
    unlink(DATA_FILE);

    return EXIT_SUCCESS;
}
