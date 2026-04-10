/*
 * posix_aio_demo.c - Demonstrate POSIX AIO (aio_read / aio_write)
 *
 * This program shows the basic usage of POSIX AIO and highlights
 * its limitations:
 *   1. glibc implements it via a user-space thread pool (not true async)
 *   2. No batch submission support
 *   3. Completion notification is limited (signal or polling)
 *   4. Cannot integrate with epoll
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o posix_aio_demo posix_aio_demo.c -lrt
 *
 * Usage:
 *   ./posix_aio_demo
 */

#define _GNU_SOURCE
#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BUF_SIZE    4096
#define TEST_FILE   "/tmp/posix_aio_test.dat"
#define WRITE_DATA  "Hello from POSIX AIO! This is a demonstration of async I/O.\n"

/* ------------------------------------------------------------------
 * Helper: wait for a single AIO operation to complete by polling
 * This demonstrates the awkward two-step error checking pattern.
 * ------------------------------------------------------------------ */
static int wait_for_aio(struct aiocb *cb, const char *op_name)
{
    int err;

    printf("[%s] Waiting for completion (polling aio_error)...\n", op_name);

    /* Poll until the operation finishes.
     * In a real program this busy-wait is wasteful; aio_suspend()
     * or signal notification would be used instead, but both have
     * their own drawbacks (aio_suspend blocks, signals are complex). */
    while ((err = aio_error(cb)) == EINPROGRESS) {
        /* Busy wait - this is one of POSIX AIO's pain points:
         * there is no good way to multiplex with other I/O. */
        usleep(1000);
    }

    if (err != 0) {
        fprintf(stderr, "[%s] aio_error returned: %s\n",
                op_name, strerror(err));
        return -1;
    }

    /* Step 2: retrieve the actual return value */
    ssize_t ret = aio_return(cb);
    if (ret < 0) {
        fprintf(stderr, "[%s] aio_return failed: %s\n",
                op_name, strerror(errno));
        return -1;
    }

    printf("[%s] Completed, %zd bytes transferred\n", op_name, ret);
    return (int)ret;
}

/* ------------------------------------------------------------------
 * Demonstrate asynchronous write
 * ------------------------------------------------------------------ */
static int demo_aio_write(int fd)
{
    struct aiocb cb;
    memset(&cb, 0, sizeof(cb));

    cb.aio_fildes = fd;
    cb.aio_buf    = (void *)WRITE_DATA;
    cb.aio_nbytes = strlen(WRITE_DATA);
    cb.aio_offset = 0;

    /* Limitation: POSIX AIO has no batch submit - one call per request */
    printf("\n--- Async Write ---\n");
    printf("Submitting aio_write (%zu bytes)...\n", cb.aio_nbytes);

    if (aio_write(&cb) == -1) {
        perror("aio_write");
        return -1;
    }

    /* Under the hood, glibc spawns a worker thread that performs a
     * blocking pwrite(). You can verify this with strace:
     *   strace -f ./posix_aio_demo
     * You will see clone() calls creating threads. */

    return wait_for_aio(&cb, "WRITE");
}

/* ------------------------------------------------------------------
 * Demonstrate asynchronous read
 * ------------------------------------------------------------------ */
static int demo_aio_read(int fd)
{
    char buf[BUF_SIZE];
    struct aiocb cb;
    memset(&cb, 0, sizeof(cb));
    memset(buf, 0, sizeof(buf));

    cb.aio_fildes = fd;
    cb.aio_buf    = buf;
    cb.aio_nbytes = sizeof(buf) - 1;
    cb.aio_offset = 0;

    printf("\n--- Async Read ---\n");
    printf("Submitting aio_read...\n");

    if (aio_read(&cb) == -1) {
        perror("aio_read");
        return -1;
    }

    int bytes = wait_for_aio(&cb, "READ");
    if (bytes > 0) {
        buf[bytes] = '\0';
        printf("Data read back: %s", buf);
    }

    return bytes;
}

/* ------------------------------------------------------------------
 * Demonstrate signal-based notification (alternative to polling)
 * ------------------------------------------------------------------ */
static volatile sig_atomic_t g_signal_received = 0;

static void aio_signal_handler(int signo, siginfo_t *info, void *context)
{
    (void)context;
    if (signo == SIGUSR1 && info->si_code == SI_ASYNCIO) {
        g_signal_received = 1;
    }
}

static int demo_aio_with_signal(int fd)
{
    char buf[BUF_SIZE];
    struct aiocb cb;

    printf("\n--- Async Read with Signal Notification ---\n");

    /* Set up signal handler */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = aio_signal_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGUSR1, &sa, NULL) == -1) {
        perror("sigaction");
        return -1;
    }

    memset(&cb, 0, sizeof(cb));
    memset(buf, 0, sizeof(buf));

    cb.aio_fildes = fd;
    cb.aio_buf    = buf;
    cb.aio_nbytes = sizeof(buf) - 1;
    cb.aio_offset = 0;

    /* Request signal notification on completion.
     * Limitation: signals are per-process, not per-fd; managing
     * multiple concurrent AIO operations with signals is painful. */
    cb.aio_sigevent.sigev_notify          = SIGEV_SIGNAL;
    cb.aio_sigevent.sigev_signo           = SIGUSR1;
    cb.aio_sigevent.sigev_value.sival_ptr = &cb;

    if (aio_read(&cb) == -1) {
        perror("aio_read (signal)");
        return -1;
    }

    printf("Waiting for signal notification...\n");
    while (!g_signal_received) {
        /* In practice you would use sigsuspend() or signalfd() */
        usleep(1000);
    }

    ssize_t ret = aio_return(&cb);
    if (ret > 0) {
        buf[ret] = '\0';
        printf("Signal-notified read got %zd bytes: %s", ret, buf);
    }

    return (int)ret;
}

/* ------------------------------------------------------------------
 * Demonstrate aio_suspend (blocking wait for multiple operations)
 * ------------------------------------------------------------------ */
static int demo_aio_suspend(int fd)
{
    char buf1[BUF_SIZE], buf2[BUF_SIZE];
    struct aiocb cb1, cb2;

    printf("\n--- aio_suspend: wait for multiple operations ---\n");

    memset(&cb1, 0, sizeof(cb1));
    memset(&cb2, 0, sizeof(cb2));
    memset(buf1, 0, sizeof(buf1));
    memset(buf2, 0, sizeof(buf2));

    /* Submit two reads at different offsets */
    cb1.aio_fildes = fd;
    cb1.aio_buf    = buf1;
    cb1.aio_nbytes = 16;
    cb1.aio_offset = 0;

    cb2.aio_fildes = fd;
    cb2.aio_buf    = buf2;
    cb2.aio_nbytes = 16;
    cb2.aio_offset = 16;

    if (aio_read(&cb1) == -1 || aio_read(&cb2) == -1) {
        perror("aio_read (suspend demo)");
        return -1;
    }

    /* Limitation: aio_suspend blocks the calling thread, making it
     * impossible to mix AIO waiting with epoll/select.  This is a
     * fundamental composability problem. */
    const struct aiocb *cbs[2] = { &cb1, &cb2 };
    struct timespec timeout = { .tv_sec = 5, .tv_nsec = 0 };

    printf("Calling aio_suspend (blocks until at least one completes)...\n");
    if (aio_suspend(cbs, 2, &timeout) == -1) {
        perror("aio_suspend");
        return -1;
    }

    /* Check both completions */
    for (int i = 0; i < 2; i++) {
        const struct aiocb *cb = cbs[i];
        if (aio_error(cb) == 0) {
            ssize_t n = aio_return((struct aiocb *)cb);
            printf("  Request %d completed: %zd bytes\n", i, n);
        }
    }

    return 0;
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== POSIX AIO Demonstration ===\n");
    printf("Note: glibc implements POSIX AIO using a user-space thread pool.\n");
    printf("Run with 'strace -f' to see the clone() calls creating threads.\n");

    /* Create test file */
    int fd = open(TEST_FILE, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (fd == -1) {
        perror("open");
        return EXIT_FAILURE;
    }

    /* Demo 1: async write */
    if (demo_aio_write(fd) < 0) {
        close(fd);
        return EXIT_FAILURE;
    }

    /* Ensure data is flushed for subsequent reads */
    fsync(fd);

    /* Demo 2: async read */
    if (demo_aio_read(fd) < 0) {
        close(fd);
        return EXIT_FAILURE;
    }

    /* Demo 3: signal-based notification */
    if (demo_aio_with_signal(fd) < 0) {
        close(fd);
        return EXIT_FAILURE;
    }

    /* Demo 4: aio_suspend */
    if (demo_aio_suspend(fd) < 0) {
        close(fd);
        return EXIT_FAILURE;
    }

    close(fd);
    unlink(TEST_FILE);

    printf("\n=== Summary of POSIX AIO Limitations ===\n");
    printf("1. User-space thread pool: not truly asynchronous\n");
    printf("2. No batch submission: one aio_read/write per call\n");
    printf("3. Cannot integrate with epoll (no fd to poll on)\n");
    printf("4. aio_suspend blocks: no composability with event loops\n");
    printf("5. Signal notification is per-process, hard to manage\n");
    printf("6. Two-step completion check (aio_error + aio_return)\n");
    printf("\n=> io_uring addresses all of these problems.\n");

    return EXIT_SUCCESS;
}
