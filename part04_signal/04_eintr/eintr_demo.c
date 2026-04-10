/*
 * eintr_demo.c - Demonstrate EINTR handling and SA_RESTART behavior
 *
 * This program shows:
 *   1. A signal handler interrupting a blocking read(), causing EINTR
 *   2. Manual EINTR retry loop
 *   3. SA_RESTART auto-restart behavior
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o eintr_demo eintr_demo.c
 *
 * Usage:
 *   ./eintr_demo
 *
 * The program runs two phases:
 *   Phase 1: read() WITHOUT SA_RESTART — SIGALRM causes EINTR
 *   Phase 2: read() WITH SA_RESTART — SIGALRM is transparent
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t alarm_fired = 0;

/*
 * Simple SIGALRM handler. It does minimal work (async-signal-safe).
 */
static void alarm_handler(int signo)
{
    (void)signo;
    alarm_fired = 1;

    const char *msg = "[handler] SIGALRM fired!\n";
    (void)write(STDOUT_FILENO, msg, strlen(msg));
}

/*
 * Register SIGALRM handler with or without SA_RESTART.
 */
static void setup_alarm_handler(int use_sa_restart)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = alarm_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = use_sa_restart ? SA_RESTART : 0;

    if (sigaction(SIGALRM, &sa, NULL) == -1) {
        perror("sigaction(SIGALRM)");
        exit(EXIT_FAILURE);
    }
}

/*
 * Phase 1: Demonstrate EINTR without SA_RESTART.
 *
 * We use a pipe instead of stdin so the demo is non-interactive.
 * - Create a pipe
 * - Set alarm to fire in 1 second
 * - Call read() on the pipe (which will block, nothing to read)
 * - When SIGALRM fires, read() is interrupted and returns -1/EINTR
 * - Show manual EINTR retry loop
 */
static void phase1_without_sa_restart(void)
{
    printf("=== Phase 1: read() WITHOUT SA_RESTART ===\n\n");

    /* Create a pipe. We'll read from pipe_fds[0] (which will block) */
    int pipe_fds[2];
    if (pipe(pipe_fds) == -1) {
        perror("pipe");
        exit(EXIT_FAILURE);
    }

    /* Register handler WITHOUT SA_RESTART */
    setup_alarm_handler(0);
    alarm_fired = 0;

    printf("Setting alarm for 2 seconds...\n");
    printf("Calling read() on pipe (will block until signal or data)...\n\n");

    alarm(2);

    char buf[64];
    ssize_t n = read(pipe_fds[0], buf, sizeof(buf));

    if (n == -1) {
        if (errno == EINTR) {
            printf("[main] read() returned -1, errno = EINTR\n");
            printf("[main] The system call was interrupted by SIGALRM.\n");
            printf("[main] This is NOT an error — just retry the call.\n\n");
        } else {
            fprintf(stderr, "[main] read() failed: %s\n", strerror(errno));
        }
    } else {
        printf("[main] read() returned %zd bytes (unexpected)\n", n);
    }

    /*
     * Demonstrate the EINTR retry loop pattern.
     * This time, we write data from another alarm handler context
     * and retry until we get data or a real error.
     */
    printf("--- Demonstrating EINTR retry loop ---\n\n");

    /* Write some data to the pipe so the retry will eventually succeed */
    const char *msg = "Hello after retry!";
    ssize_t w = write(pipe_fds[1], msg, strlen(msg));
    if (w == -1) {
        perror("write to pipe");
        exit(EXIT_FAILURE);
    }

    /* But first set another alarm to interrupt the first read attempt */
    alarm_fired = 0;
    alarm(1);

    printf("Calling read() in retry loop (alarm in 1s, data in pipe)...\n");

    /* The retry loop: keep trying on EINTR */
    int attempts = 0;
    do {
        attempts++;
        n = read(pipe_fds[0], buf, sizeof(buf) - 1);
    } while (n == -1 && errno == EINTR);

    if (n > 0) {
        buf[n] = '\0';
        printf("[main] read() succeeded after %d attempt(s): \"%s\"\n",
               attempts, buf);
    } else if (n == 0) {
        printf("[main] read() returned 0 (EOF)\n");
    } else {
        fprintf(stderr, "[main] read() failed: %s\n", strerror(errno));
    }

    close(pipe_fds[0]);
    close(pipe_fds[1]);
    alarm(0);  /* cancel any pending alarm */
}

/*
 * Phase 2: Demonstrate SA_RESTART.
 *
 * With SA_RESTART, the kernel automatically restarts the interrupted read()
 * after the signal handler returns. The caller never sees EINTR.
 */
static void phase2_with_sa_restart(void)
{
    printf("\n=== Phase 2: read() WITH SA_RESTART ===\n\n");

    int pipe_fds[2];
    if (pipe(pipe_fds) == -1) {
        perror("pipe");
        exit(EXIT_FAILURE);
    }

    /* Register handler WITH SA_RESTART */
    setup_alarm_handler(1);
    alarm_fired = 0;

    /*
     * Plan: set alarm for 1 second. After alarm fires (handler runs),
     * the kernel will auto-restart read() because SA_RESTART is set.
     * Then we'll write data after 2 seconds so read() eventually succeeds.
     *
     * We use fork() to have a child write data after a delay.
     */
    printf("Setting alarm for 1 second...\n");
    printf("A child process will write data after 2 seconds.\n");
    printf("With SA_RESTART, read() will auto-restart after SIGALRM.\n\n");

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        exit(EXIT_FAILURE);
    }

    if (pid == 0) {
        /* Child: close read end, wait, then write data */
        close(pipe_fds[0]);
        sleep(2);  /* wait 2 seconds */
        const char *msg = "Data from child!";
        ssize_t w = write(pipe_fds[1], msg, strlen(msg));
        if (w == -1) {
            perror("child: write");
        }
        close(pipe_fds[1]);
        _exit(EXIT_SUCCESS);
    }

    /* Parent: close write end, read from pipe */
    close(pipe_fds[1]);

    alarm(1);  /* SIGALRM in 1 second */

    char buf[64];
    printf("[parent] Calling read() (blocking)...\n");
    ssize_t n = read(pipe_fds[0], buf, sizeof(buf) - 1);

    if (n > 0) {
        buf[n] = '\0';
        printf("[parent] read() returned %zd bytes: \"%s\"\n", n, buf);
        if (alarm_fired) {
            printf("[parent] SIGALRM DID fire, but read() was auto-restarted!\n");
            printf("[parent] We never saw EINTR thanks to SA_RESTART.\n");
        } else {
            printf("[parent] SIGALRM did not fire (data arrived first).\n");
        }
    } else if (n == 0) {
        printf("[parent] read() returned 0 (EOF)\n");
    } else {
        if (errno == EINTR) {
            printf("[parent] read() returned EINTR (unexpected with SA_RESTART!)\n");
        } else {
            fprintf(stderr, "[parent] read() failed: %s\n", strerror(errno));
        }
    }

    close(pipe_fds[0]);
    alarm(0);  /* cancel any pending alarm */

    /* Wait for child to finish */
    int status;
    if (waitpid(pid, &status, 0) == -1) {
        perror("waitpid");
    }
}

/*
 * Phase 3: Show that select()/poll() are NOT auto-restarted by SA_RESTART.
 */
static void phase3_select_not_restarted(void)
{
    printf("\n=== Phase 3: select() ignores SA_RESTART ===\n\n");

    int pipe_fds[2];
    if (pipe(pipe_fds) == -1) {
        perror("pipe");
        exit(EXIT_FAILURE);
    }

    /* SA_RESTART is still set from phase 2 */
    setup_alarm_handler(1);
    alarm_fired = 0;

    printf("SA_RESTART is set, but select() will still return EINTR.\n");
    printf("Setting alarm for 1 second, then calling select()...\n\n");

    alarm(1);

    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(pipe_fds[0], &readfds);

    int ret = select(pipe_fds[0] + 1, &readfds, NULL, NULL, NULL);

    if (ret == -1) {
        if (errno == EINTR) {
            printf("[main] select() returned -1, errno = EINTR\n");
            printf("[main] Confirmed: SA_RESTART does NOT affect select()!\n");
            printf("[main] You MUST handle EINTR for select/poll/epoll.\n");
        } else {
            fprintf(stderr, "[main] select() failed: %s\n", strerror(errno));
        }
    } else {
        printf("[main] select() returned %d (unexpected)\n", ret);
    }

    close(pipe_fds[0]);
    close(pipe_fds[1]);
    alarm(0);
}

int main(void)
{
    printf("=== EINTR Demonstration ===\n");
    printf("PID: %d\n\n", getpid());

    phase1_without_sa_restart();
    phase2_with_sa_restart();
    phase3_select_not_restarted();

    printf("\n=== Summary ===\n");
    printf("1. Signals interrupt slow system calls, causing EINTR\n");
    printf("2. Use retry loops: while (ret == -1 && errno == EINTR)\n");
    printf("3. SA_RESTART auto-restarts read/write/accept/wait etc.\n");
    printf("4. SA_RESTART does NOT work for select/poll/epoll/sleep\n");
    printf("5. Always handle EINTR defensively, even with SA_RESTART\n");

    return EXIT_SUCCESS;
}
