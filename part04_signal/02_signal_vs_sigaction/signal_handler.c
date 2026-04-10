/*
 * signal_handler.c - Demonstrate the signal() interface and its limitations
 *
 * This program uses the simple signal() API to register signal handlers
 * and shows the potential issues:
 *   1. No control over signal mask during handler execution
 *   2. Cannot get sender information
 *   3. Portability concerns (reset-on-delivery on some systems)
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o signal_handler signal_handler.c
 *
 * Usage:
 *   ./signal_handler
 *   Then press Ctrl+C multiple times, or send signals from another terminal:
 *     kill -SIGUSR1 <pid>
 *     kill -SIGTERM <pid>
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t got_signal = 0;
static volatile sig_atomic_t last_signo = 0;

/*
 * Simple signal handler registered via signal().
 *
 * Limitations demonstrated:
 *   - We only get the signal number, not who sent it
 *   - We cannot control which other signals are blocked
 *   - On System V systems, this handler would be reset to SIG_DFL
 *     after the first invocation (race condition!)
 */
static void simple_handler(int signo)
{
    got_signal = 1;
    last_signo = signo;

    /*
     * On System V style systems, we would need to re-register:
     *   signal(signo, simple_handler);
     * This creates a race window: if the same signal arrives between
     * the handler entry and the re-registration, SIG_DFL will be used,
     * potentially terminating the process.
     *
     * On Linux glibc, signal() uses BSD semantics (no reset), so this
     * is not strictly necessary. But we cannot rely on this for portable code.
     */

    /* Use write() for async-signal-safety */
    const char *msg;
    size_t len;
    switch (signo) {
    case SIGINT:
        msg = "[signal()] Caught SIGINT (Ctrl+C)\n";
        len = 35;
        break;
    case SIGUSR1:
        msg = "[signal()] Caught SIGUSR1\n";
        len = 26;
        break;
    case SIGTERM:
        msg = "[signal()] Caught SIGTERM\n";
        len = 26;
        break;
    default:
        msg = "[signal()] Caught unknown signal\n";
        len = 33;
        break;
    }
    (void)write(STDOUT_FILENO, msg, len);
}

int main(void)
{
    printf("=== signal() Demonstration ===\n");
    printf("PID: %d\n", getpid());
    printf("\n");

    /*
     * Register handlers using signal().
     * Note: signal() returns the previous handler, or SIG_ERR on failure.
     */
    printf("Registering handlers with signal()...\n");

    if (signal(SIGINT, simple_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGINT: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("  SIGINT  handler registered\n");

    if (signal(SIGUSR1, simple_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGUSR1: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("  SIGUSR1 handler registered\n");

    if (signal(SIGTERM, simple_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGTERM: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("  SIGTERM handler registered\n");

    printf("\n");
    printf("Limitations of signal():\n");
    printf("  1. Cannot know WHO sent the signal (no sender PID)\n");
    printf("  2. Cannot control which signals are blocked during handler\n");
    printf("  3. Cannot control SA_RESTART behavior\n");
    printf("  4. Portability: handler may be reset to SIG_DFL on some systems\n");
    printf("\n");
    printf("Waiting for signals... (press Ctrl+C, or send signals from another terminal)\n");
    printf("Send SIGTERM to exit: kill -TERM %d\n", getpid());
    printf("\n");

    /*
     * Main loop: pause() suspends the process until a signal is delivered.
     * After the signal handler returns, pause() returns -1 with errno=EINTR.
     */
    int count = 0;
    while (1) {
        pause();  /* wait for any signal */

        if (got_signal) {
            count++;
            printf("[main] Signal #%d handled (signo=%d). "
                   "Cannot determine sender PID with signal().\n",
                   count, (int)last_signo);
            got_signal = 0;

            if (last_signo == SIGTERM) {
                printf("[main] Received SIGTERM, exiting gracefully.\n");
                break;
            }
        }
    }

    printf("\nTotal signals handled: %d\n", count);
    printf("Use sigaction_demo for a better approach.\n");
    return EXIT_SUCCESS;
}
