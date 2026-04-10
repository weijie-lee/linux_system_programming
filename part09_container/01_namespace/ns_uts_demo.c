/*
 * ns_uts_demo.c - Demonstrate UTS namespace isolation
 *
 * Creates a new UTS namespace using clone(). Changes the hostname
 * inside the child namespace while verifying the host's hostname
 * remains unchanged.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o ns_uts_demo ns_uts_demo.c
 *
 * Usage (requires root):
 *   sudo ./ns_uts_demo
 */

#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define STACK_SIZE (1024 * 1024)  /* 1 MB child stack */

static char child_stack[STACK_SIZE];

/* ------------------------------------------------------------------
 * Child function: runs inside the new UTS namespace
 * ------------------------------------------------------------------ */
static int child_fn(void *arg)
{
    const char *new_hostname = (const char *)arg;
    char hostname[256];

    printf("[Child ] PID=%d, TID=%d\n", getpid(), gettid());

    /* Show current hostname (inherited from parent, but now in our own copy) */
    gethostname(hostname, sizeof(hostname));
    printf("[Child ] Hostname before change: %s\n", hostname);

    /* Change hostname - this only affects our UTS namespace */
    if (sethostname(new_hostname, strlen(new_hostname)) < 0) {
        perror("sethostname");
        return EXIT_FAILURE;
    }

    /* Verify the change */
    gethostname(hostname, sizeof(hostname));
    printf("[Child ] Hostname after change: %s\n", hostname);

    /* Read our namespace inode to prove we are in a different one */
    char ns_link[256];
    ssize_t len = readlink("/proc/self/ns/uts", ns_link, sizeof(ns_link) - 1);
    if (len > 0) {
        ns_link[len] = '\0';
        printf("[Child ] UTS namespace: %s\n", ns_link);
    }

    /* Keep running briefly so parent can verify its hostname is unchanged */
    printf("[Child ] Sleeping 1s so parent can check its hostname...\n");
    sleep(1);

    printf("[Child ] Exiting.\n");
    return EXIT_SUCCESS;
}

/* ------------------------------------------------------------------
 * Main (parent process)
 * ------------------------------------------------------------------ */
int main(void)
{
    char hostname[256];

    printf("=== UTS Namespace Demo ===\n\n");

    /* Show parent's current state */
    gethostname(hostname, sizeof(hostname));
    printf("[Parent] PID=%d\n", getpid());
    printf("[Parent] Hostname: %s\n", hostname);

    /* Show parent's UTS namespace inode */
    char ns_link[256];
    ssize_t len = readlink("/proc/self/ns/uts", ns_link, sizeof(ns_link) - 1);
    if (len > 0) {
        ns_link[len] = '\0';
        printf("[Parent] UTS namespace: %s\n", ns_link);
    }

    printf("\n--- Creating child in new UTS namespace ---\n\n");

    /* Create child process in a new UTS namespace.
     * CLONE_NEWUTS: create a new UTS namespace
     * SIGCHLD: send SIGCHLD to parent when child exits (needed for wait) */
    pid_t child_pid = clone(
        child_fn,
        child_stack + STACK_SIZE,   /* stack grows downward */
        CLONE_NEWUTS | SIGCHLD,
        (void *)"container-host"    /* new hostname for the child */
    );

    if (child_pid < 0) {
        perror("clone");
        if (errno == EPERM) {
            fprintf(stderr, "Hint: run with sudo or as root.\n");
        }
        return EXIT_FAILURE;
    }

    printf("[Parent] Child PID: %d\n", child_pid);

    /* Wait a bit, then verify our hostname is unchanged */
    usleep(500000);
    gethostname(hostname, sizeof(hostname));
    printf("[Parent] Hostname after child changed its hostname: %s\n", hostname);
    printf("[Parent] (Should be unchanged - namespace isolation works!)\n");

    /* Wait for child to exit */
    int status;
    waitpid(child_pid, &status, 0);

    if (WIFEXITED(status)) {
        printf("\n[Parent] Child exited with status %d\n", WEXITSTATUS(status));
    }

    printf("\n=== UTS Namespace Demo Complete ===\n");
    printf("Key takeaway: sethostname() in the child only affected its\n");
    printf("own UTS namespace. The parent's hostname was unchanged.\n");

    return EXIT_SUCCESS;
}
