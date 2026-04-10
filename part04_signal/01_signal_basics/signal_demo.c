/*
 * signal_demo.c - Demonstrate signal generation, delivery, and handling
 *
 * This program registers handlers for multiple signals (SIGINT, SIGUSR1,
 * SIGTERM), sends signals to itself using raise() and kill(getpid()),
 * and demonstrates default vs caught behavior.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o signal_demo signal_demo.c
 *
 * Usage:
 *   ./signal_demo
 *
 * Expected behavior:
 *   1. Catches SIGUSR1 (sent via raise)
 *   2. Catches SIGINT  (sent via kill to self)
 *   3. Catches SIGTERM (sent via kill to self)
 *   4. Demonstrates SIG_IGN (ignores SIGUSR2)
 *   5. Restores SIGTERM to default and sends again (process terminates)
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Global counter to track how many signals we've handled */
static volatile sig_atomic_t signal_count = 0;

/*
 * Generic signal handler.
 * NOTE: In a real program, you should only call async-signal-safe functions
 * inside a signal handler. We use write() here (which IS async-signal-safe)
 * instead of printf() (which is NOT). For demonstration clarity, we also
 * show the printf approach but mark it as unsafe.
 */
static void signal_handler(int signo)
{
    signal_count++;

    /*
     * Safe approach: use write() which is async-signal-safe.
     * We format the message manually to avoid printf/sprintf.
     */
    const char *name = "UNKNOWN";
    switch (signo) {
    case SIGINT:   name = "SIGINT";   break;
    case SIGUSR1:  name = "SIGUSR1";  break;
    case SIGTERM:  name = "SIGTERM";  break;
    }

    /* Build message using only async-signal-safe operations */
    char buf[128];
    int len = 0;
    const char *prefix = "[handler] Caught signal: ";
    const char *suffix = "\n";

    /* Manual string concatenation (no snprintf in signal handler) */
    for (const char *p = prefix; *p; p++)
        buf[len++] = *p;
    for (const char *p = name; *p; p++)
        buf[len++] = *p;
    for (const char *p = suffix; *p; p++)
        buf[len++] = *p;

    /* write() is async-signal-safe */
    (void)write(STDOUT_FILENO, buf, (size_t)len);
}

int main(void)
{
    printf("=== Signal Demo ===\n");
    printf("PID: %d\n\n", getpid());

    /*
     * Step 1: Register signal handlers using signal().
     * NOTE: signal() has portability issues (see section 4.2).
     * We use it here for simplicity; prefer sigaction() in production.
     */
    printf("--- Step 1: Register handlers for SIGINT, SIGUSR1, SIGTERM ---\n");

    if (signal(SIGINT, signal_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGINT handler: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Registered handler for SIGINT (signal %d)\n", SIGINT);

    if (signal(SIGUSR1, signal_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGUSR1 handler: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Registered handler for SIGUSR1 (signal %d)\n", SIGUSR1);

    if (signal(SIGTERM, signal_handler) == SIG_ERR) {
        fprintf(stderr, "Failed to register SIGTERM handler: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Registered handler for SIGTERM (signal %d)\n", SIGTERM);

    /*
     * Step 2: Send SIGUSR1 to self using raise().
     * raise(sig) is equivalent to kill(getpid(), sig).
     */
    printf("\n--- Step 2: Send SIGUSR1 to self via raise() ---\n");
    if (raise(SIGUSR1) != 0) {
        fprintf(stderr, "raise(SIGUSR1) failed: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Returned from raise(SIGUSR1), signal_count = %d\n",
           (int)signal_count);

    /*
     * Step 3: Send SIGINT to self using kill(getpid(), ...).
     */
    printf("\n--- Step 3: Send SIGINT to self via kill(getpid(), SIGINT) ---\n");
    if (kill(getpid(), SIGINT) == -1) {
        fprintf(stderr, "kill(getpid(), SIGINT) failed: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Returned from kill(SIGINT), signal_count = %d\n",
           (int)signal_count);

    /*
     * Step 4: Send SIGTERM to self.
     */
    printf("\n--- Step 4: Send SIGTERM to self ---\n");
    if (kill(getpid(), SIGTERM) == -1) {
        fprintf(stderr, "kill(getpid(), SIGTERM) failed: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Returned from kill(SIGTERM), signal_count = %d\n",
           (int)signal_count);

    /*
     * Step 5: Demonstrate SIG_IGN - ignore SIGUSR2.
     */
    printf("\n--- Step 5: Set SIGUSR2 to SIG_IGN, then send it ---\n");
    if (signal(SIGUSR2, SIG_IGN) == SIG_ERR) {
        fprintf(stderr, "Failed to ignore SIGUSR2: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("SIGUSR2 set to SIG_IGN\n");

    if (kill(getpid(), SIGUSR2) == -1) {
        fprintf(stderr, "kill(getpid(), SIGUSR2) failed: %s\n",
                strerror(errno));
        exit(EXIT_FAILURE);
    }
    printf("Sent SIGUSR2 - process survived (signal was ignored)\n");
    printf("signal_count still = %d (SIGUSR2 was not counted)\n",
           (int)signal_count);

    /*
     * Step 6: Demonstrate signal mask - block SIGUSR1, send it, then unblock.
     */
    printf("\n--- Step 6: Block SIGUSR1, send it, then unblock ---\n");
    sigset_t block_set, old_set;
    sigemptyset(&block_set);
    sigaddset(&block_set, SIGUSR1);

    if (sigprocmask(SIG_BLOCK, &block_set, &old_set) == -1) {
        perror("sigprocmask(SIG_BLOCK)");
        exit(EXIT_FAILURE);
    }
    printf("SIGUSR1 is now blocked\n");

    /* Check pending signals before sending */
    sigset_t pending;
    sigpending(&pending);
    printf("SIGUSR1 pending before send? %s\n",
           sigismember(&pending, SIGUSR1) ? "yes" : "no");

    /* Send SIGUSR1 - it will be held in pending state */
    if (kill(getpid(), SIGUSR1) == -1) {
        perror("kill(SIGUSR1)");
        exit(EXIT_FAILURE);
    }
    printf("Sent SIGUSR1 while blocked\n");

    /* Check pending signals after sending */
    sigpending(&pending);
    printf("SIGUSR1 pending after send? %s\n",
           sigismember(&pending, SIGUSR1) ? "yes" : "no");

    int old_count = (int)signal_count;
    printf("signal_count before unblock = %d\n", old_count);

    /* Unblock SIGUSR1 - the pending signal will be delivered immediately */
    printf("Unblocking SIGUSR1...\n");
    if (sigprocmask(SIG_SETMASK, &old_set, NULL) == -1) {
        perror("sigprocmask(SIG_SETMASK)");
        exit(EXIT_FAILURE);
    }
    printf("signal_count after unblock = %d (should be %d)\n",
           (int)signal_count, old_count + 1);

    /*
     * Step 7: Restore SIGTERM to default, then send it.
     * This will terminate the process.
     */
    printf("\n--- Step 7: Restore SIGTERM to SIG_DFL and send it ---\n");
    printf("Total signals handled: %d\n", (int)signal_count);
    printf("Now restoring SIGTERM to default action (terminate)...\n");
    fflush(stdout);

    if (signal(SIGTERM, SIG_DFL) == SIG_ERR) {
        fprintf(stderr, "Failed to restore SIGTERM: %s\n", strerror(errno));
        exit(EXIT_FAILURE);
    }

    printf("Sending SIGTERM to self - process will terminate.\n");
    fflush(stdout);

    if (kill(getpid(), SIGTERM) == -1) {
        perror("kill(SIGTERM)");
        exit(EXIT_FAILURE);
    }

    /* Should not reach here */
    fprintf(stderr, "ERROR: should have been terminated by SIGTERM!\n");
    return EXIT_FAILURE;
}
