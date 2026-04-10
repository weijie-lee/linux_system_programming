/*
 * fcntl_lock.c - Demonstrate fcntl() byte-range locking
 *
 * This program demonstrates:
 *   1. Setting a write lock (F_WRLCK) on a byte range
 *   2. Setting a read lock (F_RDLCK) -- multiple readers allowed
 *   3. Testing lock status with F_GETLK
 *   4. Non-blocking lock attempt with F_SETLK
 *   5. Blocking lock with F_SETLKW
 *   6. The pitfall: close any fd on same inode releases ALL locks
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o fcntl_lock fcntl_lock.c
 * Usage: ./fcntl_lock
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>

#define LOCK_FILE "/tmp/fcntl_lock_demo.dat"

/* Helper: set a lock on a byte range */
static int set_lock(int fd, short type, off_t start, off_t len, int wait_flag)
{
    struct flock fl = {
        .l_type = type,
        .l_whence = SEEK_SET,
        .l_start = start,
        .l_len = len
    };

    int cmd = wait_flag ? F_SETLKW : F_SETLK;
    return fcntl(fd, cmd, &fl);
}

/* Helper: unlock a byte range */
static int unlock(int fd, off_t start, off_t len)
{
    return set_lock(fd, F_UNLCK, start, len, 0);
}

/* Helper: test if a lock is held on a byte range */
static void test_lock(int fd, off_t start, off_t len)
{
    struct flock fl = {
        .l_type = F_WRLCK,     /* test with strongest lock type */
        .l_whence = SEEK_SET,
        .l_start = start,
        .l_len = len
    };

    if (fcntl(fd, F_GETLK, &fl) < 0) {
        perror("fcntl F_GETLK");
        return;
    }

    if (fl.l_type == F_UNLCK) {
        printf("  Range [%ld, +%ld): no lock held\n", (long)start, (long)len);
    } else {
        const char *type_str = (fl.l_type == F_RDLCK) ? "READ" : "WRITE";
        printf("  Range [%ld, +%ld): %s lock held by PID %d\n",
               (long)fl.l_start, (long)fl.l_len, type_str, fl.l_pid);
    }
}

/* Helper: timestamp for logging */
static void timestamp(char *buf, size_t size)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    snprintf(buf, size, "%ld.%03ld",
             (long)ts.tv_sec % 100, ts.tv_nsec / 1000000);
}

/*
 * Part 1: Basic byte-range write lock
 */
static void demo_basic_lock(void)
{
    printf("=== Part 1: Basic Byte-Range Write Lock ===\n\n");

    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    /* Write some data to have a non-empty file */
    const char *data = "AAAAABBBBBCCCCCDDDDDEEEEE";  /* 25 bytes */
    write(fd, data, strlen(data));

    printf("  File: %s (%zu bytes)\n\n", LOCK_FILE, strlen(data));

    /* Lock bytes 0-9 (first 10 bytes) */
    printf("  Locking bytes [0, 10)...\n");
    if (set_lock(fd, F_WRLCK, 0, 10, 0) < 0) {
        perror("set_lock");
        close(fd);
        return;
    }
    printf("  Lock acquired!\n\n");

    /* Test lock status from the same process (F_GETLK reports OTHER processes) */
    printf("  Testing lock status (from same process -- F_GETLK shows no conflict):\n");
    test_lock(fd, 0, 10);
    printf("  (F_GETLK only detects locks by OTHER processes)\n\n");

    /* Fork to test from another process */
    pid_t pid = fork();
    if (pid == 0) {
        int child_fd = open(LOCK_FILE, O_RDWR);
        if (child_fd < 0) {
            perror("child open");
            _exit(1);
        }

        printf("  [Child] Testing lock status:\n");
        test_lock(child_fd, 0, 10);   /* Should see parent's lock */
        test_lock(child_fd, 10, 10);  /* Should be free */
        test_lock(child_fd, 20, 5);   /* Should be free */

        printf("  [Child] Trying non-blocking write lock on [0, 10)...\n");
        if (set_lock(child_fd, F_WRLCK, 0, 10, 0) < 0) {
            printf("  [Child] Failed as expected: %s\n", strerror(errno));
        }

        printf("  [Child] Locking bytes [10, 20) (unlocked region)...\n");
        if (set_lock(child_fd, F_WRLCK, 10, 10, 0) == 0) {
            printf("  [Child] Success! Different byte ranges don't conflict.\n");
            unlock(child_fd, 10, 10);
        }

        close(child_fd);
        _exit(0);
    }

    waitpid(pid, NULL, 0);

    /* Unlock */
    unlock(fd, 0, 10);
    printf("\n  Lock released.\n\n");
    close(fd);
}

/*
 * Part 2: Read locks (shared) vs Write locks (exclusive)
 */
static void demo_read_write_locks(void)
{
    printf("=== Part 2: Read Locks vs Write Locks ===\n\n");

    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }
    write(fd, "test data for locking\n", 22);

    /* Fork 3 readers and 1 writer */
    printf("  Forking 3 readers and 1 writer...\n\n");

    for (int i = 0; i < 4; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            continue;
        }

        if (pid == 0) {
            int child_fd = open(LOCK_FILE, O_RDWR);
            if (child_fd < 0) {
                perror("child open");
                _exit(1);
            }

            char ts[32];
            short lock_type;
            const char *label;

            if (i < 3) {
                lock_type = F_RDLCK;
                label = "Reader";
                usleep((unsigned)(i * 50000));  /* stagger slightly */
            } else {
                lock_type = F_WRLCK;
                label = "Writer";
                usleep(100000);  /* writer starts after readers */
            }

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s %d] Requesting %s lock...\n",
                   ts, label, i,
                   lock_type == F_RDLCK ? "READ" : "WRITE");
            fflush(stdout);

            if (set_lock(child_fd, lock_type, 0, 0, 1) < 0) {
                perror("set_lock");
                _exit(1);
            }

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s %d] Got lock! Holding for 200ms...\n",
                   ts, label, i);
            fflush(stdout);

            usleep(200000);

            timestamp(ts, sizeof(ts));
            printf("  [%s] [%s %d] Releasing lock.\n", ts, label, i);
            fflush(stdout);

            unlock(child_fd, 0, 0);
            close(child_fd);
            _exit(0);
        }
    }

    /* Wait for all children */
    for (int i = 0; i < 4; i++) {
        wait(NULL);
    }

    printf("\n  Notice: readers got locks concurrently, writer had to wait.\n\n");
    close(fd);
}

/*
 * Part 3: The close() pitfall with fcntl locks
 */
static void demo_close_pitfall(void)
{
    printf("=== Part 3: The close() Pitfall ===\n\n");

    int fd1 = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd1 < 0) {
        perror("open");
        return;
    }
    write(fd1, "important data\n", 15);

    /* Lock via fd1 */
    printf("  [Step 1] Locking file via fd1 (%d)...\n", fd1);
    if (set_lock(fd1, F_WRLCK, 0, 0, 0) < 0) {
        perror("set_lock");
        close(fd1);
        return;
    }
    printf("  Lock acquired on fd1.\n\n");

    /* Open the same file via fd2 */
    int fd2 = open(LOCK_FILE, O_RDONLY);
    if (fd2 < 0) {
        perror("open fd2");
        close(fd1);
        return;
    }
    printf("  [Step 2] Opened same file as fd2 (%d)\n\n", fd2);

    /* Verify lock is still held (from child's perspective) */
    pid_t pid = fork();
    if (pid == 0) {
        int child_fd = open(LOCK_FILE, O_RDWR);
        printf("  [Child] Before fd2 close: ");
        test_lock(child_fd, 0, 0);
        close(child_fd);
        _exit(0);
    }
    waitpid(pid, NULL, 0);

    /* Close fd2 -- this releases ALL fcntl locks on this inode! */
    printf("\n  [Step 3] Closing fd2 (%d) -- THE PITFALL!\n", fd2);
    close(fd2);
    printf("  fd2 closed. Is the lock on fd1 still held?\n\n");

    /* Verify lock is gone */
    pid = fork();
    if (pid == 0) {
        int child_fd = open(LOCK_FILE, O_RDWR);
        printf("  [Child] After fd2 close: ");
        test_lock(child_fd, 0, 0);
        printf("  [Child] The lock was released by closing fd2!\n");
        printf("  [Child] This is the biggest fcntl lock pitfall.\n");
        close(child_fd);
        _exit(0);
    }
    waitpid(pid, NULL, 0);

    printf("\n  WARNING: With fcntl (POSIX) locks, closing ANY fd that\n");
    printf("  refers to the same file (inode) releases ALL locks held\n");
    printf("  by this process on that file.\n\n");

    close(fd1);
}

/*
 * Part 4: Blocking lock with F_SETLKW
 */
static void demo_blocking_lock(void)
{
    printf("=== Part 4: Blocking Lock (F_SETLKW) ===\n\n");

    int fd = open(LOCK_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }
    write(fd, "blocking test\n", 14);

    /* Parent holds lock */
    set_lock(fd, F_WRLCK, 0, 0, 0);
    printf("  [Parent] Holding write lock. Forking child...\n");

    pid_t pid = fork();
    if (pid == 0) {
        int child_fd = open(LOCK_FILE, O_RDWR);
        if (child_fd < 0) {
            perror("child open");
            _exit(1);
        }

        char ts[32];
        timestamp(ts, sizeof(ts));
        printf("  [%s] [Child] Requesting write lock (F_SETLKW, will block)...\n", ts);
        fflush(stdout);

        if (set_lock(child_fd, F_WRLCK, 0, 0, 1) < 0) {
            perror("set_lock F_SETLKW");
            _exit(1);
        }

        timestamp(ts, sizeof(ts));
        printf("  [%s] [Child] Finally got the lock!\n", ts);

        unlock(child_fd, 0, 0);
        close(child_fd);
        _exit(0);
    }

    /* Parent holds lock for 1 second, then releases */
    printf("  [Parent] Holding lock for 1 second...\n");
    fflush(stdout);
    sleep(1);

    char ts[32];
    timestamp(ts, sizeof(ts));
    printf("  [%s] [Parent] Releasing lock now.\n", ts);
    fflush(stdout);
    unlock(fd, 0, 0);

    waitpid(pid, NULL, 0);
    printf("\n");
    close(fd);
}

int main(void)
{
    printf("==========================================\n");
    printf("    fcntl() Byte-Range Lock Demo\n");
    printf("==========================================\n\n");

    demo_basic_lock();
    demo_read_write_locks();
    demo_close_pitfall();
    demo_blocking_lock();

    /* Cleanup */
    unlink(LOCK_FILE);

    printf("==========================================\n");
    printf("  Key points:\n");
    printf("  1. fcntl locks are per-(process, inode)\n");
    printf("  2. close ANY fd releases ALL locks\n");
    printf("  3. Locks NOT inherited across fork\n");
    printf("  4. F_GETLK tests for OTHER process locks\n");
    printf("  5. Consider OFD locks (F_OFD_SETLK) for\n");
    printf("     saner close behavior\n");
    printf("==========================================\n");

    return EXIT_SUCCESS;
}
