/*
 * mini_container.c - A minimal container using namespaces and pivot_root
 *
 * Creates a minimal container environment with:
 *   - New PID namespace (child becomes PID 1)
 *   - New UTS namespace (isolated hostname)
 *   - New Mount namespace (isolated mount tree)
 *   - pivot_root to a new root filesystem
 *   - /proc mounted inside the container
 *   - Runs /bin/sh as the container init process
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o mini_container mini_container.c
 *
 * Usage (requires root):
 *   sudo ./mini_container <rootfs_path>
 *
 * Prepare rootfs:
 *   # Alpine Linux miniroot (recommended):
 *   mkdir -p /tmp/rootfs
 *   wget https://dl-cdn.alpinelinux.org/alpine/v3.18/releases/x86_64/alpine-minirootfs-3.18.0-x86_64.tar.gz
 *   tar xzf alpine-minirootfs-3.18.0-x86_64.tar.gz -C /tmp/rootfs
 *   sudo ./mini_container /tmp/rootfs
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#define STACK_SIZE     (2 * 1024 * 1024)  /* 2 MB child stack */
#define CONTAINER_HOST "mini-container"

/* pivot_root is not wrapped by glibc, use syscall directly */
static int pivot_root(const char *new_root, const char *put_old)
{
    return (int)syscall(SYS_pivot_root, new_root, put_old);
}

/* ------------------------------------------------------------------
 * Container init function (runs as PID 1 inside the container)
 * ------------------------------------------------------------------ */
static int container_init(void *arg)
{
    const char *rootfs = (const char *)arg;
    char old_root[256];

    printf("[Container] PID=%d (should be 1 in new PID namespace)\n",
           getpid());

    /* Step 1: Set hostname */
    if (sethostname(CONTAINER_HOST, strlen(CONTAINER_HOST)) < 0) {
        perror("sethostname");
        return EXIT_FAILURE;
    }
    printf("[Container] Hostname set to '%s'\n", CONTAINER_HOST);

    /* Step 2: Make all mounts in our namespace private.
     * This prevents mount events from propagating to the parent. */
    if (mount("", "/", NULL, MS_PRIVATE | MS_REC, NULL) < 0) {
        perror("mount / private");
        return EXIT_FAILURE;
    }

    /* Step 3: Bind-mount the rootfs onto itself.
     * pivot_root requires the new root to be a mount point. */
    if (mount(rootfs, rootfs, "bind", MS_BIND | MS_REC, NULL) < 0) {
        perror("mount bind rootfs");
        return EXIT_FAILURE;
    }
    printf("[Container] Bind-mounted rootfs: %s\n", rootfs);

    /* Step 4: Create the old_root directory inside the new root */
    snprintf(old_root, sizeof(old_root), "%s/.old_root", rootfs);
    if (mkdir(old_root, 0700) < 0 && errno != EEXIST) {
        perror("mkdir old_root");
        return EXIT_FAILURE;
    }

    /* Step 5: pivot_root - swap the root filesystem
     *
     * After this call:
     *   - rootfs becomes the new /
     *   - the old / is moved to /.old_root inside the new root
     */
    if (pivot_root(rootfs, old_root) < 0) {
        perror("pivot_root");
        fprintf(stderr, "Hint: ensure '%s' is a mount point and "
                "contains a valid rootfs.\n", rootfs);
        return EXIT_FAILURE;
    }
    printf("[Container] pivot_root succeeded\n");

    /* Step 6: Change to new root */
    if (chdir("/") < 0) {
        perror("chdir /");
        return EXIT_FAILURE;
    }

    /* Step 7: Unmount the old root filesystem */
    if (umount2("/.old_root", MNT_DETACH) < 0) {
        perror("umount old_root");
        /* Non-fatal: continue anyway */
    }
    rmdir("/.old_root");

    /* Step 8: Mount /proc for ps, top, etc. to work */
    if (mkdir("/proc", 0555) < 0 && errno != EEXIST) {
        perror("mkdir /proc");
    }
    if (mount("proc", "/proc", "proc",
              MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) < 0) {
        perror("mount /proc");
        /* Non-fatal */
    } else {
        printf("[Container] Mounted /proc\n");
    }

    /* Step 9: Mount /dev/pts for terminal support */
    if (mkdir("/dev", 0755) < 0 && errno != EEXIST) {
        /* Non-fatal */
    }
    if (mkdir("/dev/pts", 0755) < 0 && errno != EEXIST) {
        /* Non-fatal */
    }

    /* Step 10: Mount tmpfs on /tmp */
    if (mkdir("/tmp", 01777) < 0 && errno != EEXIST) {
        /* Non-fatal */
    }
    mount("tmpfs", "/tmp", "tmpfs", 0, "size=64m");

    printf("[Container] Container is ready!\n");
    printf("[Container] Type 'exit' to leave the container.\n\n");

    /* Step 11: Exec /bin/sh as the container init process */
    char *const argv[] = { "/bin/sh", NULL };
    char *const envp[] = {
        "PATH=/bin:/sbin:/usr/bin:/usr/sbin",
        "HOME=/root",
        "TERM=xterm",
        "PS1=[container]# ",
        NULL
    };

    execve("/bin/sh", argv, envp);

    /* If execve returns, it failed */
    perror("execve /bin/sh");
    fprintf(stderr, "Hint: ensure rootfs contains /bin/sh\n");
    return EXIT_FAILURE;
}

/* ------------------------------------------------------------------
 * Main (host process)
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <rootfs_path>\n", argv[0]);
        fprintf(stderr, "\nExample:\n");
        fprintf(stderr, "  # Prepare Alpine miniroot:\n");
        fprintf(stderr, "  mkdir -p /tmp/rootfs\n");
        fprintf(stderr, "  wget alpine-minirootfs-*.tar.gz\n");
        fprintf(stderr, "  tar xzf alpine-minirootfs-*.tar.gz -C /tmp/rootfs\n");
        fprintf(stderr, "  sudo %s /tmp/rootfs\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *rootfs = argv[1];

    /* Verify rootfs exists and has /bin/sh */
    struct stat st;
    if (stat(rootfs, &st) < 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "Error: '%s' is not a valid directory\n", rootfs);
        return EXIT_FAILURE;
    }

    char shell_path[512];
    snprintf(shell_path, sizeof(shell_path), "%s/bin/sh", rootfs);
    if (stat(shell_path, &st) < 0) {
        fprintf(stderr, "Warning: '%s' not found. Container may fail to start.\n",
                shell_path);
    }

    printf("=== Mini Container ===\n");
    printf("Rootfs: %s\n", rootfs);
    printf("Creating container with PID + UTS + Mount namespaces...\n\n");

    /* Allocate stack for child (clone requires explicit stack) */
    char *stack = malloc(STACK_SIZE);
    if (!stack) {
        perror("malloc stack");
        return EXIT_FAILURE;
    }

    /* Create the container process with new namespaces:
     *   CLONE_NEWPID:  new PID namespace (child is PID 1)
     *   CLONE_NEWUTS:  new UTS namespace (isolated hostname)
     *   CLONE_NEWNS:   new mount namespace (isolated mounts)
     *   SIGCHLD:       deliver SIGCHLD on child exit */
    int clone_flags = CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS | SIGCHLD;

    pid_t child_pid = clone(
        container_init,
        stack + STACK_SIZE,   /* stack top (grows down) */
        clone_flags,
        (void *)rootfs
    );

    if (child_pid < 0) {
        perror("clone");
        if (errno == EPERM) {
            fprintf(stderr, "Hint: run with sudo or as root.\n");
        }
        free(stack);
        return EXIT_FAILURE;
    }

    printf("[Host] Container PID (in host namespace): %d\n", child_pid);

    /* Wait for the container to exit */
    int status;
    waitpid(child_pid, &status, 0);

    if (WIFEXITED(status)) {
        printf("\n[Host] Container exited with status %d\n",
               WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("\n[Host] Container killed by signal %d\n",
               WTERMSIG(status));
    }

    free(stack);

    printf("[Host] Mini container demo complete.\n");
    return EXIT_SUCCESS;
}
