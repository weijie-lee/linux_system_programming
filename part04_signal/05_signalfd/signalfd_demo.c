/*
 * signalfd_demo.c - Synchronous signal handling via signalfd
 *
 * This program demonstrates signalfd():
 *   1. Block target signals with sigprocmask
 *   2. Create a signalfd for SIGINT and SIGUSR1
 *   3. Read signals synchronously from the fd in a loop
 *   4. Print detailed signal information (sender PID, code, etc.)
 *
 * Since signals are handled synchronously, we can safely use printf,
 * malloc, and any other function — no reentrancy concerns!
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o signalfd_demo signalfd_demo.c
 *
 * Usage:
 *   ./signalfd_demo
 *   From another terminal:
 *     kill -USR1 <pid>   (repeat several times)
 *     kill -INT <pid>    (or press Ctrl+C to exit)
 *
 * The program handles SIGUSR1 by printing info and continuing,
 * and exits gracefully on SIGINT.
 */

#define _GNU_SOURCE  /* for signalfd */

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <unistd.h>

/*
 * Convert si_code to a human-readable string.
 */
static const char *code_to_str(int code)
{
    switch (code) {
    case SI_USER:    return "SI_USER (kill/raise)";
    case SI_KERNEL:  return "SI_KERNEL (kernel)";
    case SI_QUEUE:   return "SI_QUEUE (sigqueue)";
    case SI_TIMER:   return "SI_TIMER (timer)";
    case SI_TKILL:   return "SI_TKILL (tkill/tgkill)";
    default:         return "other";
    }
}

/*
 * Convert signal number to name.
 */
static const char *sig_to_str(uint32_t signo)
{
    switch ((int)signo) {
    case SIGINT:   return "SIGINT";
    case SIGUSR1:  return "SIGUSR1";
    case SIGUSR2:  return "SIGUSR2";
    case SIGTERM:  return "SIGTERM";
    case SIGQUIT:  return "SIGQUIT";
    default:       return "UNKNOWN";
    }
}

int main(void)
{
    printf("=== signalfd Demonstration ===\n");
    printf("PID: %d\n\n", getpid());

    /*
     * Step 1: Define which signals we want to handle via signalfd.
     */
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);   /* Ctrl+C */
    sigaddset(&mask, SIGUSR1);  /* user-defined */

    /*
     * Step 2: Block these signals so they don't get delivered via
     * the default disposition (which would terminate the process).
     *
     * CRITICAL: If you forget this step, SIGINT will kill the process
     * before signalfd has a chance to read it!
     */
    if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {
        perror("sigprocmask");
        exit(EXIT_FAILURE);
    }
    printf("Step 1: Blocked SIGINT and SIGUSR1 (they won't kill us now)\n");

    /*
     * Step 3: Create the signalfd.
     * fd = -1 means "create a new file descriptor"
     * flags = 0 (could use SFD_NONBLOCK | SFD_CLOEXEC)
     */
    int sfd = signalfd(-1, &mask, 0);
    if (sfd == -1) {
        perror("signalfd");
        exit(EXIT_FAILURE);
    }
    printf("Step 2: Created signalfd (fd=%d) for SIGINT and SIGUSR1\n", sfd);

    printf("\nReady to receive signals synchronously.\n");
    printf("From another terminal, try:\n");
    printf("  kill -USR1 %d     (handled, continues)\n", getpid());
    printf("  kill -INT  %d     (or Ctrl+C to exit)\n", getpid());
    printf("\n");

    /*
     * Step 4: Read signals synchronously in a loop.
     *
     * Each read() returns one or more signalfd_siginfo structures.
     * The read blocks until a signal is pending (like reading from a socket).
     *
     * No signal handler needed! No reentrancy issues! No EINTR!
     * We can call printf, malloc, or any function we want.
     */
    int signal_count = 0;
    int running = 1;

    while (running) {
        struct signalfd_siginfo info;
        ssize_t n = read(sfd, &info, sizeof(info));

        if (n != (ssize_t)sizeof(info)) {
            if (n == -1) {
                perror("read(signalfd)");
            } else {
                fprintf(stderr, "read(signalfd): unexpected size %zd "
                        "(expected %zu)\n", n, sizeof(info));
            }
            break;
        }

        signal_count++;

        /*
         * Process the signal synchronously.
         * We can safely use printf, allocate memory, etc.
         */
        printf("━━━ Signal #%d ━━━━━━━━━━━━━━━━━━━━━━━━━━━\n", signal_count);
        printf("  Signal:     %s (%u)\n",
               sig_to_str(info.ssi_signo), info.ssi_signo);
        printf("  Sender PID: %u\n", info.ssi_pid);
        printf("  Sender UID: %u\n", info.ssi_uid);
        printf("  Code:       %d (%s)\n",
               info.ssi_code, code_to_str(info.ssi_code));

        /* Demonstrate we can safely use printf/malloc here */
        char *dynamic_msg = malloc(128);
        if (dynamic_msg) {
            snprintf(dynamic_msg, 128,
                     "  (malloc works fine in synchronous context!)\n");
            printf("%s", dynamic_msg);
            free(dynamic_msg);
        }

        printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n\n");

        /* Exit on SIGINT */
        if (info.ssi_signo == SIGINT) {
            printf("Received SIGINT, shutting down gracefully.\n");
            running = 0;
        }
    }

    /*
     * Cleanup: close the signalfd.
     * Optionally restore the signal mask (not strictly necessary at exit).
     */
    if (close(sfd) == -1) {
        perror("close(signalfd)");
    }

    printf("\nTotal signals handled: %d\n", signal_count);
    printf("\nAdvantages demonstrated:\n");
    printf("  1. Synchronous handling — no async callbacks\n");
    printf("  2. No reentrancy restrictions — used printf and malloc freely\n");
    printf("  3. No EINTR — read(signalfd) is not interrupted by these signals\n");
    printf("  4. Rich signal info — sender PID, UID, code\n");
    printf("  5. Can integrate with epoll for unified event loop\n");

    return EXIT_SUCCESS;
}
