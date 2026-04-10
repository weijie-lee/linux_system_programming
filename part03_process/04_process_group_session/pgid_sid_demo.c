/*
 * pgid_sid_demo.c - Demonstrate process groups and sessions
 *
 * This program demonstrates:
 *   1. Printing PID, PPID, PGID, SID for parent and children
 *   2. Using setpgid() to change a child's process group
 *   3. Using setsid() to create a new session
 *   4. Showing how terminal control relates to session/group
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o pgid_sid_demo pgid_sid_demo.c
 *
 * Usage:
 *   ./pgid_sid_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

/*
 * print_ids - Print PID, PPID, PGID, and SID for the calling process.
 */
static void print_ids(const char *label)
{
    printf("  %-25s  PID=%-6d  PPID=%-6d  PGID=%-6d  SID=%-6d\n",
           label,
           getpid(),
           getppid(),
           getpgrp(),
           getsid(0));
}

/*
 * check_controlling_terminal - Check if the process has a controlling terminal.
 */
static void check_controlling_terminal(const char *label)
{
    int fd = open("/dev/tty", O_RDWR);
    if (fd >= 0) {
        char tty_name[256] = "(unknown)";
        if (ttyname_r(STDIN_FILENO, tty_name, sizeof(tty_name)) != 0) {
            /* If stdin isn't a tty, try /dev/tty fd */
            if (ttyname_r(fd, tty_name, sizeof(tty_name)) != 0) {
                strncpy(tty_name, "(could not determine)", sizeof(tty_name) - 1);
            }
        }
        printf("  %-25s  Controlling terminal: %s\n", label, tty_name);
        close(fd);
    } else {
        printf("  %-25s  No controlling terminal (open /dev/tty failed: %s)\n",
               label, strerror(errno));
    }
}

/*
 * demo_basic_ids - Show process IDs for parent and children.
 */
static void demo_basic_ids(void)
{
    printf("\n========== Demo 1: Basic Process IDs ==========\n\n");

    print_ids("[Parent]");
    check_controlling_terminal("[Parent]");

    /* Create two children in the same process group (default) */
    for (int i = 0; i < 2; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return;
        }

        if (pid == 0) {
            char label[32];
            snprintf(label, sizeof(label), "[Child %d]", i);
            print_ids(label);

            printf("  %-25s  Same PGID as parent: %s\n",
                   label,
                   (getpgrp() == getpgid(getppid())) ? "YES" : "NO");

            _exit(EXIT_SUCCESS);
        }
    }

    /* Wait for both children */
    for (int i = 0; i < 2; i++) {
        wait(NULL);
    }
}

/*
 * demo_setpgid - Create a new process group with setpgid.
 */
static void demo_setpgid(void)
{
    printf("\n========== Demo 2: setpgid() - New Process Group ==========\n\n");

    printf("Creating two children:\n");
    printf("  child_a: stays in parent's process group\n");
    printf("  child_b: creates its own process group (setpgid)\n\n");

    pid_t child_a = fork();
    if (child_a < 0) {
        perror("fork child_a");
        return;
    }

    if (child_a == 0) {
        /* Child A: stay in parent's group (default) */
        usleep(50000);  /* Let child_b set up first */
        print_ids("[Child A - same grp]");
        _exit(EXIT_SUCCESS);
    }

    pid_t child_b = fork();
    if (child_b < 0) {
        perror("fork child_b");
        waitpid(child_a, NULL, 0);
        return;
    }

    if (child_b == 0) {
        /*
         * Child B: create its own process group.
         * setpgid(0, 0) sets this process's PGID to its own PID,
         * making it a process group leader.
         */
        if (setpgid(0, 0) == -1) {
            perror("setpgid(0,0)");
            _exit(EXIT_FAILURE);
        }
        print_ids("[Child B - new grp]");
        printf("  [Child B - new grp]       PGID == PID: %s (is group leader)\n",
               (getpgrp() == getpid()) ? "YES" : "NO");
        _exit(EXIT_SUCCESS);
    }

    /* Parent can also set child's PGID (before child execs) */
    printf("[Parent] My IDs:\n");
    print_ids("[Parent]");

    waitpid(child_a, NULL, 0);
    waitpid(child_b, NULL, 0);

    printf("\nNote: Child B has PGID == its own PID (process group leader)\n");
    printf("      Child A has PGID == parent's PGID (same group)\n");
}

/*
 * demo_setsid - Create a new session with setsid.
 */
static void demo_setsid(void)
{
    printf("\n========== Demo 3: setsid() - New Session ==========\n\n");

    printf("A process group leader cannot call setsid().\n");
    printf("So we fork first, then call setsid() in the child.\n\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child before setsid]\n");
        print_ids("  before");
        check_controlling_terminal("  before");

        /*
         * setsid() creates a new session.
         * The calling process becomes:
         *   - session leader (SID == PID)
         *   - process group leader (PGID == PID)
         *   - has no controlling terminal
         */
        pid_t new_sid = setsid();
        if (new_sid == -1) {
            perror("setsid");
            _exit(EXIT_FAILURE);
        }

        printf("\n[Child after setsid]\n");
        print_ids("  after");
        check_controlling_terminal("  after");

        printf("\n  Observations:\n");
        printf("    - SID == PID == PGID (session + group leader)\n");
        printf("    - No controlling terminal (required for daemons)\n");
        printf("    - setsid returned: %d (== new SID)\n", new_sid);

        _exit(EXIT_SUCCESS);
    }

    waitpid(pid, NULL, 0);
}

/*
 * demo_process_group_signal - Show that signals can be sent to
 *                              an entire process group.
 */
static void demo_process_group_signal(void)
{
    printf("\n========== Demo 4: Signal to Process Group ==========\n\n");

    printf("Creating a new process group with 3 children.\n");
    printf("Then sending SIGUSR1 to the entire group.\n\n");

    pid_t group_leader_pid = 0;
    pid_t children[3];

    for (int i = 0; i < 3; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            /* Clean up already-created children */
            for (int j = 0; j < i; j++) {
                kill(children[j], SIGKILL);
                waitpid(children[j], NULL, 0);
            }
            return;
        }

        if (pid == 0) {
            /* First child becomes group leader */
            if (i == 0) {
                if (setpgid(0, 0) == -1) {
                    perror("setpgid(0,0)");
                    _exit(EXIT_FAILURE);
                }
            } else {
                /*
                 * Subsequent children join the first child's group.
                 * We need to use the group leader PID, which the parent
                 * communicates via the first child's PID.
                 * Since child processes share the memory snapshot at fork,
                 * we rely on parent setting pgid from outside.
                 */
                /* Parent will set our PGID */
                usleep(50000);  /* Give parent time to set our PGID */
            }

            /* Block waiting for SIGUSR1 */
            sigset_t set;
            sigemptyset(&set);
            sigaddset(&set, SIGUSR1);
            sigprocmask(SIG_BLOCK, &set, NULL);

            int sig;
            int ret = sigwait(&set, &sig);
            if (ret == 0) {
                char buf[128];
                int len = snprintf(buf, sizeof(buf),
                                   "  [Child %d, PID=%d, PGID=%d] Received SIGUSR1!\n",
                                   i, getpid(), getpgrp());
                if (len > 0) {
                    ssize_t w = write(STDOUT_FILENO, buf, (size_t)len);
                    (void)w;
                }
            }

            _exit(EXIT_SUCCESS);
        }

        children[i] = pid;

        if (i == 0) {
            group_leader_pid = pid;
            /* Set first child as its own group leader from parent side too */
            if (setpgid(pid, pid) == -1) {
                /* May fail if child already did it - that's OK */
                if (errno != EACCES && errno != ESRCH) {
                    perror("setpgid for group leader");
                }
            }
        } else {
            /* Move subsequent children into the new group */
            if (setpgid(pid, group_leader_pid) == -1) {
                if (errno != EACCES && errno != ESRCH) {
                    perror("setpgid for member");
                }
            }
        }
    }

    /* Let children set up */
    usleep(200000);

    printf("[Parent] Process group %d created with 3 children.\n",
           group_leader_pid);
    printf("[Parent] Sending SIGUSR1 to process group -%d...\n",
           group_leader_pid);

    /* Send signal to entire process group using negative PID */
    if (kill(-group_leader_pid, SIGUSR1) == -1) {
        perror("kill(-pgid, SIGUSR1)");
    }

    /* Wait for all children */
    for (int i = 0; i < 3; i++) {
        waitpid(children[i], NULL, 0);
    }

    printf("\n  kill(-pgid, signal) sends signal to ALL processes in the group.\n");
}

int main(void)
{
    printf("=== Process Group & Session Demo ===\n");
    printf("Parent PID: %d\n", getpid());

    demo_basic_ids();
    demo_setpgid();
    demo_setsid();
    demo_process_group_signal();

    printf("\n=== Summary ===\n");
    printf("  getpgrp()      - get current process group ID\n");
    printf("  setpgid(0,0)   - become a new process group leader\n");
    printf("  setsid()       - create new session (new SID, new PGID, no ctty)\n");
    printf("  getsid(0)      - get current session ID\n");
    printf("  kill(-pgid, s) - send signal to entire process group\n");
    printf("  tcsetpgrp()    - set foreground process group of terminal\n");

    return EXIT_SUCCESS;
}
