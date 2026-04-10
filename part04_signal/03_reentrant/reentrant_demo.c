/*
 * reentrant_demo.c - Demonstrate signal safety and reentrant function issues
 *
 * This program demonstrates:
 *   1. The danger of calling non-reentrant functions in signal handlers
 *      (strtok - uses internal static state)
 *   2. The safe pattern using volatile sig_atomic_t flags
 *   3. Safe output in signal handlers using write()
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o reentrant_demo reentrant_demo.c
 *
 * Usage:
 *   ./reentrant_demo
 *
 * Experiment:
 *   Try compiling without volatile (comment out the volatile keyword)
 *   and compile with -O2. The flag-based loop may never exit because
 *   the compiler optimizes away the memory read.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* =========================================================================
 * Part 1: Demonstrating the danger of non-reentrant functions
 * ========================================================================= */

/*
 * WARNING: This is intentionally dangerous code to demonstrate the problem.
 * DO NOT use strtok() in signal handlers in real programs.
 *
 * strtok() maintains internal static state. If the main program is in the
 * middle of a strtok() sequence when a signal arrives, and the handler also
 * calls strtok(), the main program's parsing state is destroyed.
 */

static volatile sig_atomic_t alarm_count = 0;

static void unsafe_handler(int signo)
{
    (void)signo;
    alarm_count++;

    /*
     * DANGEROUS: strtok() is NOT reentrant!
     * It uses a static internal pointer. Calling it here will corrupt
     * any strtok() sequence in progress in the main program.
     *
     * We do this intentionally to demonstrate the problem.
     */
    char buf[] = "SIGNAL:HANDLER:CORRUPTS:STRTOK";
    char *token = strtok(buf, ":");

    /* Use write() to output (async-signal-safe) */
    const char *msg = "  [handler] strtok in handler got: ";
    (void)write(STDOUT_FILENO, msg, strlen(msg));
    if (token) {
        (void)write(STDOUT_FILENO, token, strlen(token));
    }
    (void)write(STDOUT_FILENO, "\n", 1);
}

static void demonstrate_non_reentrant(void)
{
    printf("\n=== Part 1: Non-Reentrant Function Danger (strtok) ===\n\n");

    /* Register unsafe handler for SIGALRM */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = unsafe_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGALRM, &sa, NULL) == -1) {
        perror("sigaction(SIGALRM)");
        exit(EXIT_FAILURE);
    }

    /*
     * Parse a string using strtok() in the main program.
     * We'll trigger SIGALRM during parsing to show corruption.
     */
    char data[] = "one:two:three:four:five";
    printf("Main: parsing \"%s\" with strtok()...\n", data);

    char *token = strtok(data, ":");
    int token_num = 0;

    while (token != NULL) {
        token_num++;
        printf("  Main token #%d: \"%s\"\n", token_num, token);

        if (token_num == 2) {
            /*
             * After getting the 2nd token, send ourselves SIGALRM.
             * The handler will call strtok() and corrupt our state.
             */
            printf("\n  >>> Sending SIGALRM to self (handler will call strtok)...\n\n");
            raise(SIGALRM);
        }

        /*
         * After the handler corrupted strtok's state, subsequent calls
         * to strtok(NULL, ":") may return unexpected results or NULL.
         */
        token = strtok(NULL, ":");
    }

    printf("\n  Main: got %d tokens (expected 5)\n", token_num);
    if (token_num < 5) {
        printf("  *** strtok state was corrupted by signal handler! ***\n");
    }

    printf("\n  Fix: use strtok_r() which takes an explicit state pointer:\n");
    char data2[] = "one:two:three:four:five";
    char *saveptr = NULL;
    token = strtok_r(data2, ":", &saveptr);
    token_num = 0;
    while (token != NULL) {
        token_num++;
        token = strtok_r(NULL, ":", &saveptr);
    }
    printf("  strtok_r() correctly found %d tokens\n", token_num);
}

/* =========================================================================
 * Part 2: Safe pattern using volatile sig_atomic_t
 * ========================================================================= */

/*
 * This flag uses volatile sig_atomic_t, the correct type for
 * communication between signal handlers and the main program.
 *
 * - volatile: prevents compiler from caching the value in a register
 * - sig_atomic_t: guarantees atomic read/write (no torn reads/writes)
 */
static volatile sig_atomic_t got_usr1 = 0;
static volatile sig_atomic_t got_usr2 = 0;
static volatile sig_atomic_t got_term = 0;

/*
 * Safe signal handler: only sets a flag and uses write() for output.
 * This is the recommended pattern for signal handlers.
 */
static void safe_handler(int signo)
{
    /* Save and restore errno (handler might change it) */
    int saved_errno = errno;

    switch (signo) {
    case SIGUSR1:
        got_usr1 = 1;
        break;
    case SIGUSR2:
        got_usr2 = 1;
        break;
    case SIGTERM:
        got_term = 1;
        break;
    default:
        break;
    }

    /* Only use write() for output in handler (async-signal-safe) */
    const char *msg = "[safe_handler] Flag set for signal\n";
    (void)write(STDOUT_FILENO, msg, strlen(msg));

    errno = saved_errno;  /* restore errno */
}

static void demonstrate_safe_pattern(void)
{
    printf("\n=== Part 2: Safe Pattern (volatile sig_atomic_t) ===\n\n");

    /* Register safe handler for SIGUSR1, SIGUSR2, SIGTERM */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = safe_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    int signals[] = {SIGUSR1, SIGUSR2, SIGTERM};
    const char *names[] = {"SIGUSR1", "SIGUSR2", "SIGTERM"};

    for (int i = 0; i < 3; i++) {
        if (sigaction(signals[i], &sa, NULL) == -1) {
            fprintf(stderr, "sigaction(%s) failed: %s\n",
                    names[i], strerror(errno));
            exit(EXIT_FAILURE);
        }
    }

    printf("Safe handler registered for SIGUSR1, SIGUSR2, SIGTERM.\n");
    printf("Pattern: handler ONLY sets a volatile sig_atomic_t flag.\n");
    printf("         Main loop checks flag and performs actual work.\n\n");

    /* Send signals to self and check flags in main context */
    printf("Sending SIGUSR1...\n");
    raise(SIGUSR1);

    /* Now check and process in main context where all functions are safe */
    if (got_usr1) {
        printf("[main] SIGUSR1 flag detected! Processing in main context.\n");
        printf("[main] Here we can safely use printf, malloc, etc.\n");
        got_usr1 = 0;  /* reset flag */
    }

    printf("\nSending SIGUSR2...\n");
    raise(SIGUSR2);

    if (got_usr2) {
        printf("[main] SIGUSR2 flag detected! Processing in main context.\n");
        got_usr2 = 0;
    }

    printf("\nSending SIGTERM...\n");
    raise(SIGTERM);

    if (got_term) {
        printf("[main] SIGTERM flag detected! Initiating graceful shutdown.\n");
        got_term = 0;
    }
}

/* =========================================================================
 * Part 3: Demonstrate the need for volatile
 * ========================================================================= */

/*
 * NOTE: We use volatile here for correctness. To observe the bug,
 * try removing 'volatile' and compiling with -O2:
 *
 *   gcc -std=c11 -Wall -Wextra -O2 -o reentrant_demo reentrant_demo.c
 *
 * Without volatile and with optimization, the compiler may assume
 * the_flag never changes in the loop body and optimize the check away,
 * resulting in an infinite loop.
 */
static volatile sig_atomic_t the_flag = 0;

static void flag_handler(int signo)
{
    (void)signo;
    the_flag = 1;

    const char *msg = "[flag_handler] Set the_flag = 1\n";
    (void)write(STDOUT_FILENO, msg, strlen(msg));
}

static void demonstrate_volatile_importance(void)
{
    printf("\n=== Part 3: Why 'volatile' Matters ===\n\n");

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = flag_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGALRM, &sa, NULL) == -1) {
        perror("sigaction(SIGALRM)");
        exit(EXIT_FAILURE);
    }

    the_flag = 0;

    printf("Setting alarm for 1 second...\n");
    printf("Waiting in loop: while (!the_flag) { ... }\n");
    printf("With 'volatile', the loop will exit when SIGALRM sets the flag.\n");
    printf("Without 'volatile' and -O2, the compiler might optimize this\n");
    printf("into an infinite loop because it doesn't see the_flag changing.\n\n");

    alarm(1);  /* SIGALRM in 1 second */

    /* Busy-wait loop. volatile ensures we re-read the_flag each iteration. */
    unsigned long iterations = 0;
    while (!the_flag) {
        iterations++;
        /*
         * Without volatile, the compiler could turn this into:
         *   if (!the_flag) { while(1) { iterations++; } }
         * because it doesn't know the_flag can change asynchronously.
         */
    }

    printf("Loop exited after approximately %lu iterations.\n", iterations);
    printf("'volatile' ensured the compiler didn't cache the_flag.\n");
}

/* =========================================================================
 * Main
 * ========================================================================= */

int main(void)
{
    printf("=== Reentrant Functions and Signal Safety Demo ===\n");
    printf("PID: %d\n", getpid());

    /* Part 1: Show the danger of non-reentrant functions in handlers */
    demonstrate_non_reentrant();

    /* Part 2: Show the safe volatile sig_atomic_t flag pattern */
    demonstrate_safe_pattern();

    /* Part 3: Show why volatile is critical */
    demonstrate_volatile_importance();

    /* Summary */
    printf("\n=== Summary ===\n");
    printf("1. Never call non-reentrant functions (printf, malloc, strtok) "
           "in signal handlers\n");
    printf("2. Use 'volatile sig_atomic_t' flags for handler-to-main "
           "communication\n");
    printf("3. Use write() instead of printf() if you must output in a handler\n");
    printf("4. Save/restore errno in signal handlers\n");
    printf("5. Consider signalfd() (section 4.5) to avoid handlers entirely\n");

    return EXIT_SUCCESS;
}
