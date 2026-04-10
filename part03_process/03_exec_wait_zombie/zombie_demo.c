/*
 * zombie_demo.c - Demonstrate zombie and orphan processes
 *
 * Part 1: Creates a zombie process (child exits, parent doesn't wait),
 *          shows it in ps output, then cleans it up with waitpid.
 *
 * Part 2: Creates an orphan process (parent exits before child),
 *          child observes PPID change to init (PID 1).
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o zombie_demo zombie_demo.c
 *
 * Usage:
 *   ./zombie_demo
 *
 * You can also observe the zombie in another terminal:
 *   ps aux | grep Z
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

/*
 * show_process_state - Run ps to show the state of a given PID.
 */
static void show_process_state(pid_t target_pid)
{
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
             "ps -o pid,ppid,stat,cmd -p %d 2>/dev/null || "
             "echo '  (process %d not found)'",
             target_pid, target_pid);
    printf("  $ %s\n", cmd);

    FILE *fp = popen(cmd, "r");
    if (fp == NULL) {
        perror("popen");
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("  %s", line);
    }

    pclose(fp);
}

/*
 * demo_zombie - Create a zombie process and demonstrate cleanup.
 */
static void demo_zombie(void)
{
    printf("\n========== Part 1: Zombie Process ==========\n\n");
    printf("A zombie is a child that has exited but whose parent\n");
    printf("hasn't called wait() to collect its exit status.\n\n");

    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        return;
    }

    if (child == 0) {
        /* Child: exit immediately to become a zombie */
        printf("[Child PID=%d] Exiting immediately (will become zombie)...\n",
               getpid());
        _exit(0);
    }

    /* Parent: intentionally DON'T call wait */
    printf("[Parent PID=%d] Child PID=%d created.\n", getpid(), child);
    printf("[Parent] Sleeping 2 seconds WITHOUT calling wait()...\n");
    printf("[Parent] The child should be a zombie (state 'Z') now.\n\n");

    /* Give child time to exit */
    sleep(1);

    /* Show the zombie in ps output */
    printf("--- Checking process state (expect zombie 'Z') ---\n");
    show_process_state(child);

    /* Also show via /proc/PID/status */
    char status_path[64];
    snprintf(status_path, sizeof(status_path), "/proc/%d/status", child);
    FILE *fp = fopen(status_path, "r");
    if (fp != NULL) {
        char line[256];
        printf("\n--- /proc/%d/status (relevant fields) ---\n", child);
        while (fgets(line, sizeof(line), fp) != NULL) {
            if (strncmp(line, "Name:", 5) == 0 ||
                strncmp(line, "State:", 6) == 0 ||
                strncmp(line, "Pid:", 4) == 0 ||
                strncmp(line, "PPid:", 5) == 0) {
                printf("  %s", line);
            }
        }
        fclose(fp);
    }

    /* Now clean up the zombie */
    printf("\n--- Cleaning up zombie with waitpid() ---\n");
    int status;
    pid_t waited = waitpid(child, &status, 0);
    if (waited == -1) {
        perror("waitpid");
    } else {
        printf("[Parent] Reaped zombie child PID=%d", waited);
        if (WIFEXITED(status)) {
            printf(", exit status=%d", WEXITSTATUS(status));
        }
        printf("\n");
    }

    /* Verify zombie is gone */
    printf("\n--- Checking process state after waitpid (should be gone) ---\n");
    show_process_state(child);
}

/*
 * demo_orphan - Create an orphan process and show PPID change.
 */
static void demo_orphan(void)
{
    printf("\n========== Part 2: Orphan Process ==========\n\n");
    printf("An orphan is a child whose parent has exited.\n");
    printf("It gets adopted by init (PID 1) or a subreaper.\n\n");

    /*
     * We use a double-fork pattern:
     * - The "middle" process is the parent that exits early.
     * - The grandchild becomes the orphan.
     * - We (the original process) observe from outside.
     */

    pid_t middle = fork();
    if (middle < 0) {
        perror("fork (middle)");
        return;
    }

    if (middle == 0) {
        /* Middle process: create the orphan child, then exit */
        printf("[Middle PID=%d] Creating a child that will become orphan...\n",
               getpid());

        pid_t orphan = fork();
        if (orphan < 0) {
            perror("fork (orphan)");
            _exit(EXIT_FAILURE);
        }

        if (orphan == 0) {
            /* Grandchild: will become orphan when middle exits */
            printf("[Orphan PID=%d] Born, PPID=%d (middle process)\n",
                   getpid(), getppid());

            /* Wait a bit for middle to exit */
            sleep(1);

            printf("[Orphan PID=%d] After middle exits, PPID=%d "
                   "(should be 1 or subreaper)\n",
                   getpid(), getppid());

            /* Do some "work" as orphan */
            printf("[Orphan PID=%d] I'm an orphan now, still running fine.\n",
                   getpid());

            _exit(0);
        }

        /* Middle: exit immediately, orphaning the grandchild */
        printf("[Middle PID=%d] Exiting, orphaning child PID=%d\n",
               getpid(), orphan);
        _exit(0);
    }

    /* Original process: wait for middle, then wait for orphan indirectly */
    int status;
    waitpid(middle, &status, 0);
    printf("[Original PID=%d] Middle process exited.\n", getpid());
    printf("[Original] Waiting 2 seconds for orphan to run...\n");
    sleep(2);

    printf("[Original] Orphan has been adopted by init and will be auto-reaped.\n");
}

/*
 * demo_sigchld_cleanup - Demonstrate using SIGCHLD to avoid zombies.
 */
static void sigchld_handler(int sig)
{
    (void)sig;
    int saved_errno = errno;

    /* Reap all available zombie children (non-blocking) */
    pid_t pid;
    int status;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        /* Note: using printf in signal handler is not async-signal-safe.
         * This is for demonstration only. In production, use write(). */
        char buf[128];
        int len = snprintf(buf, sizeof(buf),
                           "  [SIGCHLD handler] Reaped child PID=%d\n", pid);
        if (len > 0) {
            ssize_t ret = write(STDOUT_FILENO, buf, (size_t)len);
            (void)ret;
        }
    }

    errno = saved_errno;
}

static void demo_sigchld(void)
{
    printf("\n========== Part 3: SIGCHLD-based Cleanup ==========\n\n");
    printf("Install a SIGCHLD handler to automatically reap children.\n\n");

    /* Install SIGCHLD handler */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld_handler;
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGCHLD, &sa, NULL) == -1) {
        perror("sigaction");
        return;
    }

    printf("[Parent] SIGCHLD handler installed.\n");

    /* Create a few children that exit at different times */
    for (int i = 0; i < 3; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return;
        }
        if (pid == 0) {
            printf("[Child %d, PID=%d] Sleeping %d seconds...\n",
                   i, getpid(), i + 1);
            sleep((unsigned int)(i + 1));
            printf("[Child %d, PID=%d] Exiting.\n", i, getpid());
            _exit(i * 10);
        }
        printf("[Parent] Created child %d with PID %d\n", i, pid);
    }

    /* Parent does other work while children exit and get auto-reaped */
    printf("[Parent] Doing other work while children run...\n");
    sleep(5);

    printf("[Parent] Done. Children were reaped automatically by SIGCHLD handler.\n");

    /* Restore default SIGCHLD handling */
    signal(SIGCHLD, SIG_DFL);
}

int main(void)
{
    printf("=== Zombie and Orphan Process Demo ===\n");
    printf("Original process PID: %d\n", getpid());

    demo_zombie();
    demo_orphan();
    demo_sigchld();

    printf("\n=== Key Takeaways ===\n");
    printf("1. Zombie: child exited, parent hasn't wait()'d -> 'Z' state\n");
    printf("2. Orphan: parent exited first -> child adopted by init (PID 1)\n");
    printf("3. Use waitpid() to clean up zombies\n");
    printf("4. Use SIGCHLD handler with waitpid(WNOHANG) for async cleanup\n");
    printf("5. signal(SIGCHLD, SIG_IGN) also prevents zombies (Linux-specific)\n");

    return EXIT_SUCCESS;
}
