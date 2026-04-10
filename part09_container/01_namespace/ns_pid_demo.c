/*
 * ns_pid_demo.c - Demonstrate PID namespace isolation
 *
 * Creates a new PID namespace. The child process sees itself as PID 1
 * inside the namespace, while the parent sees the child's real PID in
 * the host namespace.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o ns_pid_demo ns_pid_demo.c
 *
 * Usage (requires root):
 *   sudo ./ns_pid_demo
 */

#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <unistd.h>

#define STACK_SIZE (1024 * 1024)

static char child_stack[STACK_SIZE];

/* ------------------------------------------------------------------
 * Child function: runs inside the new PID namespace
 * ------------------------------------------------------------------ */
static int child_fn(void *arg)
{
    (void)arg;

    printf("[Child ] getpid() = %d  (should be 1 in new PID namespace)\n",
           getpid());
    printf("[Child ] getppid() = %d (init's parent is 0 in PID ns)\n",
           getppid());

    /* Show PID namespace inode */
    char ns_link[256];
    ssize_t len = readlink("/proc/self/ns/pid", ns_link, sizeof(ns_link) - 1);
    if (len > 0) {
        ns_link[len] = '\0';
        printf("[Child ] PID namespace: %s\n", ns_link);
    }

    /* Mount a new /proc so that tools like ps work correctly
     * inside the PID namespace. We need CLONE_NEWNS for this
     * to not affect the parent. */
    if (mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC,
              NULL) == 0) {
        printf("[Child ] Mounted new /proc for this PID namespace\n");

        /* Read /proc/1/status to verify PID 1 is us */
        FILE *fp = fopen("/proc/1/status", "r");
        if (fp) {
            char line[256];
            printf("[Child ] /proc/1/status (first 5 lines):\n");
            for (int i = 0; i < 5 && fgets(line, sizeof(line), fp); i++) {
                printf("         %s", line);
            }
            fclose(fp);
        }

        /* List processes visible in this namespace */
        printf("[Child ] Processes visible in this PID namespace:\n");
        FILE *cmd = popen("ps -e --no-headers 2>/dev/null || "
                          "ls /proc/ 2>/dev/null | grep -E '^[0-9]+$'",
                          "r");
        if (cmd) {
            char buf[256];
            while (fgets(buf, sizeof(buf), cmd)) {
                printf("         %s", buf);
            }
            pclose(cmd);
        }
    } else {
        /* If mount fails (e.g., no CLONE_NEWNS), still show PID */
        perror("[Child ] mount /proc (non-fatal, may need CLONE_NEWNS)");
    }

    printf("[Child ] Exiting (PID 1 in namespace).\n");
    return EXIT_SUCCESS;
}

/* ------------------------------------------------------------------
 * Main (parent process)
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== PID Namespace Demo ===\n\n");

    printf("[Parent] PID=%d\n", getpid());

    /* Show parent's PID namespace */
    char ns_link[256];
    ssize_t len = readlink("/proc/self/ns/pid", ns_link, sizeof(ns_link) - 1);
    if (len > 0) {
        ns_link[len] = '\0';
        printf("[Parent] PID namespace: %s\n", ns_link);
    }

    printf("\n--- Creating child in new PID + Mount namespace ---\n\n");

    /* CLONE_NEWPID: child gets PID 1 in new PID namespace
     * CLONE_NEWNS:  child gets its own mount namespace (for /proc mount)
     * SIGCHLD:      needed so we can waitpid() on the child */
    pid_t child_pid = clone(
        child_fn,
        child_stack + STACK_SIZE,
        CLONE_NEWPID | CLONE_NEWNS | SIGCHLD,
        NULL
    );

    if (child_pid < 0) {
        perror("clone");
        if (errno == EPERM) {
            fprintf(stderr, "Hint: run with sudo or as root.\n");
        }
        return EXIT_FAILURE;
    }

    /* The child_pid seen here is in the PARENT's PID namespace */
    printf("[Parent] Child's PID in host namespace: %d\n", child_pid);
    printf("[Parent] (Child sees itself as PID 1 in its namespace)\n\n");

    /* Wait for child */
    int status;
    waitpid(child_pid, &status, 0);

    if (WIFEXITED(status)) {
        printf("\n[Parent] Child exited with status %d\n",
               WEXITSTATUS(status));
    }

    printf("\n=== PID Namespace Demo Complete ===\n");
    printf("Key takeaway: clone(CLONE_NEWPID) creates a new PID namespace.\n");
    printf("The first process in the new namespace becomes PID 1 (init).\n");
    printf("PID 1 in the namespace maps to a different PID in the parent.\n");

    return EXIT_SUCCESS;
}
