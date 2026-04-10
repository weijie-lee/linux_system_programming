/*
 * sigaction_demo.c - Demonstrate sigaction() with SA_SIGINFO and signal masking
 *
 * This program showcases the superiority of sigaction() over signal():
 *   1. SA_SIGINFO: get sender PID, UID, signal code via siginfo_t
 *   2. sa_mask: block specific signals during handler execution
 *   3. SA_RESTART: auto-restart interrupted system calls
 *   4. Predictable, portable behavior
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o sigaction_demo sigaction_demo.c
 *
 * Usage:
 *   ./sigaction_demo
 *   Then from another terminal:
 *     kill -USR1 <pid>
 *     kill -INT <pid>
 *     kill -TERM <pid>
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t terminate_flag = 0;

/*
 * Convert si_code to a human-readable string.
 */
static const char *si_code_to_str(int signo, int code)
{
    /* Generic codes (applicable to all signals) */
    switch (code) {
    case SI_USER:    return "SI_USER (kill/raise/abort)";
    case SI_KERNEL:  return "SI_KERNEL (sent by kernel)";
    case SI_QUEUE:   return "SI_QUEUE (sigqueue)";
    case SI_TIMER:   return "SI_TIMER (POSIX timer)";
    case SI_MESGQ:   return "SI_MESGQ (message queue)";
    case SI_ASYNCIO: return "SI_ASYNCIO (AIO completed)";
    case SI_SIGIO:   return "SI_SIGIO (queued SIGIO)";
    case SI_TKILL:   return "SI_TKILL (tkill/tgkill)";
    }

    /* Signal-specific codes */
    (void)signo;  /* could branch on signo for SEGV/FPE/etc. */
    return "unknown";
}

/*
 * SA_SIGINFO handler: receives detailed information about the signal.
 *
 * Parameters:
 *   signo    - the signal number
 *   info     - detailed information (sender PID, code, etc.)
 *   ucontext - machine-specific context (usually not used)
 */
static void detailed_handler(int signo, siginfo_t *info, void *ucontext)
{
    (void)ucontext;  /* unused */

    /*
     * NOTE: printf() is NOT async-signal-safe. We use it here for
     * demonstration purposes only. In production, use write() and
     * format strings manually (or set a flag and print in main loop).
     *
     * For this demo, the risk is acceptable because we're just learning.
     */

    /* Use write for the header (async-signal-safe) */
    const char *header = "\n--- Signal received (SA_SIGINFO handler) ---\n";
    (void)write(STDOUT_FILENO, header, strlen(header));

    /*
     * Display detailed signal information from siginfo_t.
     * In production code, use write() and manual formatting.
     * Here we use dprintf() which wraps write() and is safer than printf(),
     * though still not in the POSIX async-signal-safe list.
     */
    char buf[512];
    int n;

    /* Signal number and name */
    const char *name = "UNKNOWN";
    switch (signo) {
    case SIGINT:   name = "SIGINT";   break;
    case SIGUSR1:  name = "SIGUSR1";  break;
    case SIGUSR2:  name = "SIGUSR2";  break;
    case SIGTERM:  name = "SIGTERM";  break;
    }

    n = snprintf(buf, sizeof(buf),
                 "  Signal:     %s (%d)\n"
                 "  Sender PID: %d\n"
                 "  Sender UID: %d\n"
                 "  si_code:    %d (%s)\n",
                 name, signo,
                 (int)info->si_pid,
                 (int)info->si_uid,
                 info->si_code, si_code_to_str(signo, info->si_code));
    if (n > 0)
        (void)write(STDOUT_FILENO, buf, (size_t)n);

    /* Demonstrate that sa_mask is in effect:
     * During this handler, SIGUSR2 should be blocked (we configured it) */
    sigset_t current_mask;
    if (sigprocmask(SIG_BLOCK, NULL, &current_mask) == 0) {
        int usr2_blocked = sigismember(&current_mask, SIGUSR2);
        n = snprintf(buf, sizeof(buf),
                     "  SIGUSR2 blocked during handler? %s\n",
                     usr2_blocked ? "YES (sa_mask working)" : "no");
        if (n > 0)
            (void)write(STDOUT_FILENO, buf, (size_t)n);
    }

    const char *footer = "--- End of handler ---\n\n";
    (void)write(STDOUT_FILENO, footer, strlen(footer));

    if (signo == SIGTERM) {
        terminate_flag = 1;
    }
}

/*
 * Helper: register a signal handler using sigaction() with SA_SIGINFO.
 * Returns 0 on success, -1 on error (with errno set).
 */
static int register_handler(int signo, int flags)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));

    sa.sa_sigaction = detailed_handler;  /* use 3-arg handler */
    sa.sa_flags = SA_SIGINFO | flags;

    /*
     * sa_mask: signals to block ADDITIONALLY during handler execution.
     * The signal being caught is blocked automatically (unless SA_NODEFER).
     * Here we also block SIGUSR2 during any handler invocation.
     */
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGUSR2);

    if (sigaction(signo, &sa, NULL) == -1) {
        fprintf(stderr, "sigaction(%d) failed: %s\n", signo, strerror(errno));
        return -1;
    }
    return 0;
}

int main(void)
{
    printf("=== sigaction() Demonstration ===\n");
    printf("PID: %d\n\n", getpid());

    /*
     * Register handlers for SIGINT, SIGUSR1, SIGTERM.
     * All use SA_SIGINFO to get detailed signal information.
     * SIGINT also uses SA_RESTART to auto-restart interrupted syscalls.
     */
    printf("Registering handlers with sigaction():\n");

    if (register_handler(SIGINT, SA_RESTART) == -1)
        exit(EXIT_FAILURE);
    printf("  SIGINT  : SA_SIGINFO | SA_RESTART\n");

    if (register_handler(SIGUSR1, 0) == -1)
        exit(EXIT_FAILURE);
    printf("  SIGUSR1 : SA_SIGINFO\n");

    if (register_handler(SIGTERM, 0) == -1)
        exit(EXIT_FAILURE);
    printf("  SIGTERM : SA_SIGINFO\n");

    printf("\nAll handlers also block SIGUSR2 during execution (sa_mask).\n");

    /*
     * Demonstrate sending signals to self.
     */
    printf("\n--- Sending SIGUSR1 to self via kill() ---\n");
    if (kill(getpid(), SIGUSR1) == -1) {
        perror("kill(SIGUSR1)");
        exit(EXIT_FAILURE);
    }

    printf("--- Sending SIGINT to self via raise() ---\n");
    if (raise(SIGINT) != 0) {
        perror("raise(SIGINT)");
        exit(EXIT_FAILURE);
    }

    /*
     * Now wait for external signals.
     * SA_RESTART is set for SIGINT, so pause() behavior may vary:
     * - pause() always returns -1/EINTR regardless of SA_RESTART.
     * - But for other syscalls (read, write, etc.), SA_RESTART matters.
     */
    printf("Now waiting for external signals...\n");
    printf("Try from another terminal:\n");
    printf("  kill -USR1 %d\n", getpid());
    printf("  kill -INT  %d\n", getpid());
    printf("  kill -TERM %d   (to exit)\n", getpid());
    printf("\n");

    while (!terminate_flag) {
        /* pause() waits until a signal is delivered */
        pause();
        /* pause() always returns -1 with errno == EINTR */
    }

    printf("Received SIGTERM, shutting down gracefully.\n");
    printf("\nAdvantages demonstrated:\n");
    printf("  1. SA_SIGINFO gave us sender PID, UID, and signal code\n");
    printf("  2. sa_mask blocked SIGUSR2 during handler execution\n");
    printf("  3. Handler was NOT reset after invocation (reliable)\n");
    printf("  4. SA_RESTART would auto-restart read/write (not shown with pause)\n");

    return EXIT_SUCCESS;
}
