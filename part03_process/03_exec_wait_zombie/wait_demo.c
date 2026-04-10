/*
 * wait_demo.c - Demonstrate wait/waitpid with multiple children
 *
 * Creates multiple child processes, each exiting with a different status.
 * The parent waits for each child using waitpid and collects/analyzes
 * the exit status using WIFEXITED, WEXITSTATUS, WIFSIGNALED, WTERMSIG.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o wait_demo wait_demo.c
 *
 * Usage:
 *   ./wait_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

#define NUM_CHILDREN 5

/*
 * child_work - Simulate work in a child process.
 *              Each child behaves differently to demonstrate various
 *              exit status scenarios.
 */
static void child_work(int child_index)
{
    printf("[Child %d] PID=%d, PPID=%d started\n",
           child_index, getpid(), getppid());

    switch (child_index) {
    case 0:
        /* Normal exit with status 0 */
        printf("[Child 0] Exiting normally with status 0\n");
        _exit(0);
        break;

    case 1:
        /* Normal exit with status 42 */
        printf("[Child 1] Exiting normally with status 42\n");
        _exit(42);
        break;

    case 2:
        /* Normal exit with status 255 (max single-byte value) */
        printf("[Child 2] Exiting with status 255\n");
        _exit(255);
        break;

    case 3:
        /* Kill self with SIGTERM */
        printf("[Child 3] Killing self with SIGTERM\n");
        kill(getpid(), SIGTERM);
        /* Should not reach here */
        _exit(EXIT_FAILURE);
        break;

    case 4:
        /* Simulate work, then exit */
        printf("[Child 4] Working for 500ms, then exiting with status 7\n");
        usleep(500000);
        _exit(7);
        break;

    default:
        _exit(EXIT_FAILURE);
    }
}

/*
 * analyze_status - Analyze and print child termination status.
 */
static void analyze_status(pid_t pid, int status)
{
    printf("  PID %d: ", pid);

    if (WIFEXITED(status)) {
        printf("exited normally, exit code = %d", WEXITSTATUS(status));
        if (WEXITSTATUS(status) == 0) {
            printf(" (success)");
        }
        printf("\n");
    } else if (WIFSIGNALED(status)) {
        printf("killed by signal %d", WTERMSIG(status));
#ifdef WCOREDUMP
        if (WCOREDUMP(status)) {
            printf(" (core dumped)");
        }
#endif
        printf("\n");
    } else if (WIFSTOPPED(status)) {
        printf("stopped by signal %d\n", WSTOPSIG(status));
    } else if (WIFCONTINUED(status)) {
        printf("continued\n");
    } else {
        printf("unknown status: 0x%04x\n", status);
    }
}

int main(void)
{
    printf("=== wait/waitpid Demo ===\n");
    printf("Parent PID: %d\n", getpid());

    pid_t child_pids[NUM_CHILDREN];

    /* --- Part 1: Create multiple children --- */
    printf("\n--- Creating %d children ---\n", NUM_CHILDREN);

    for (int i = 0; i < NUM_CHILDREN; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            /* Wait for already-created children before exiting */
            for (int j = 0; j < i; j++) {
                waitpid(child_pids[j], NULL, 0);
            }
            return EXIT_FAILURE;
        }

        if (pid == 0) {
            child_work(i);
            /* child_work calls _exit, should not return */
            _exit(EXIT_FAILURE);
        }

        child_pids[i] = pid;
        printf("[Parent] Created child %d with PID %d\n", i, pid);
    }

    /* --- Part 2: Wait for specific child (by PID) --- */
    printf("\n--- Waiting for child 0 specifically (waitpid with exact PID) ---\n");

    int status;
    pid_t waited = waitpid(child_pids[0], &status, 0);
    if (waited == -1) {
        perror("waitpid for child 0");
    } else {
        analyze_status(waited, status);
    }

    /* --- Part 3: Wait for remaining children in any order --- */
    printf("\n--- Waiting for remaining children (waitpid -1) ---\n");

    pid_t pid;
    while ((pid = waitpid(-1, &status, 0)) > 0) {
        analyze_status(pid, status);
    }

    if (pid == -1 && errno != ECHILD) {
        perror("waitpid");
    }

    /* --- Part 4: Demonstrate WNOHANG (non-blocking wait) --- */
    printf("\n--- Demonstrating WNOHANG (non-blocking wait) ---\n");

    pid_t wnohang_child = fork();
    if (wnohang_child < 0) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (wnohang_child == 0) {
        /* Child sleeps briefly then exits */
        printf("[Child] PID=%d sleeping 1 second...\n", getpid());
        sleep(1);
        printf("[Child] PID=%d exiting with status 99\n", getpid());
        _exit(99);
    }

    printf("[Parent] Child PID=%d created, trying WNOHANG immediately...\n",
           wnohang_child);

    /* First attempt: child hasn't exited yet */
    waited = waitpid(wnohang_child, &status, WNOHANG);
    if (waited == 0) {
        printf("[Parent] WNOHANG returned 0: child still running (expected)\n");
    } else if (waited > 0) {
        printf("[Parent] WNOHANG: child already exited!\n");
        analyze_status(waited, status);
    } else {
        perror("waitpid WNOHANG");
    }

    /* Now do a blocking wait */
    printf("[Parent] Now blocking until child finishes...\n");
    waited = waitpid(wnohang_child, &status, 0);
    if (waited == -1) {
        perror("waitpid");
    } else {
        analyze_status(waited, status);
    }

    printf("\n=== Summary ===\n");
    printf("  WIFEXITED(s)   + WEXITSTATUS(s)  -> normal exit code\n");
    printf("  WIFSIGNALED(s) + WTERMSIG(s)     -> killed by signal\n");
    printf("  WIFSTOPPED(s)  + WSTOPSIG(s)     -> stopped by signal\n");
    printf("  WIFCONTINUED(s)                   -> resumed by SIGCONT\n");
    printf("  waitpid(-1, ..., 0)               -> wait any child (blocking)\n");
    printf("  waitpid(pid, ..., 0)              -> wait specific child\n");
    printf("  waitpid(-1, ..., WNOHANG)         -> non-blocking check\n");

    return EXIT_SUCCESS;
}
