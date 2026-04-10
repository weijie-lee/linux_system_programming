/*
 * fork_basic.c - Basic fork() demonstration
 *
 * Demonstrates:
 *   - fork() return value convention (>0 parent, ==0 child, <0 error)
 *   - Parent and child have different PIDs
 *   - Both processes execute independently after fork
 *   - Variables are independent copies (not shared)
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o fork_basic fork_basic.c
 *
 * Usage:
 *   ./fork_basic
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

int main(void)
{
    printf("=== Basic fork() Demo ===\n");
    printf("Before fork: PID=%d, PPID=%d\n\n", getpid(), getppid());

    /* A variable that both parent and child will modify independently */
    int shared_before_fork = 100;

    pid_t pid = fork();

    if (pid < 0) {
        /* fork failed */
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        /*
         * Child process
         * fork() returned 0 to the child
         */
        printf("[Child]  fork() returned: %d (I am the child)\n", pid);
        printf("[Child]  My PID:  %d\n", getpid());
        printf("[Child]  My PPID: %d (should be parent's PID)\n", getppid());

        /* Modify the variable - this only affects the child's copy */
        shared_before_fork += 50;
        printf("[Child]  shared_before_fork = %d (was 100, added 50)\n",
               shared_before_fork);
        printf("[Child]  &shared_before_fork = %p\n",
               (void *)&shared_before_fork);

        /* Simulate some work */
        printf("[Child]  Doing child work...\n");
        for (int i = 0; i < 3; i++) {
            printf("[Child]  Step %d\n", i + 1);
            usleep(100000);  /* 100ms */
        }

        printf("[Child]  Exiting with status 42\n");
        _exit(42);  /* Use _exit() in child after fork, not exit() */
    }

    /*
     * Parent process
     * fork() returned the child's PID to the parent
     */
    printf("[Parent] fork() returned: %d (child's PID)\n", pid);
    printf("[Parent] My PID:  %d\n", getpid());
    printf("[Parent] My PPID: %d\n", getppid());

    /* Modify the variable - this only affects the parent's copy */
    shared_before_fork -= 50;
    printf("[Parent] shared_before_fork = %d (was 100, subtracted 50)\n",
           shared_before_fork);
    printf("[Parent] &shared_before_fork = %p (same virtual addr, different physical page)\n",
           (void *)&shared_before_fork);

    /* Wait for child to finish and collect its exit status */
    printf("\n[Parent] Waiting for child (PID %d) to finish...\n", pid);

    int status;
    pid_t waited_pid = waitpid(pid, &status, 0);
    if (waited_pid == -1) {
        perror("waitpid");
        return EXIT_FAILURE;
    }

    printf("[Parent] Child (PID %d) finished.\n", waited_pid);

    if (WIFEXITED(status)) {
        printf("[Parent] Child exited normally with status: %d\n",
               WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[Parent] Child killed by signal: %d\n",
               WTERMSIG(status));
    }

    printf("\n=== Key observations ===\n");
    printf("1. Parent's shared_before_fork = %d (parent modified its copy)\n",
           shared_before_fork);
    printf("2. Child's copy was independent (it had value 150)\n");
    printf("3. Same virtual address, but different physical memory (COW)\n");
    printf("4. Parent received child's PID from fork(), child received 0\n");

    return EXIT_SUCCESS;
}
