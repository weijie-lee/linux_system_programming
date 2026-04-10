/*
 * mem_limit_demo.c - Demonstrate cgroup memory limiting
 *
 * Creates a cgroup with a memory limit, then forks a child that
 * allocates memory until it gets OOM-killed by the kernel.
 *
 * Supports both cgroup v2 and v1 (auto-detected).
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o mem_limit_demo mem_limit_demo.c
 *
 * Usage (requires root):
 *   sudo ./mem_limit_demo
 *
 * What happens:
 *   1. Creates a cgroup with 32MB memory limit
 *   2. Forks a child that allocates memory in 1MB chunks
 *   3. Child gets SIGKILL from OOM killer when limit is exceeded
 *   4. Parent reports the OOM event and cleans up
 */

#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define CGROUP_NAME      "mem_limit_demo"
#define MEMORY_LIMIT_MB  32
#define ALLOC_CHUNK_MB   1

/* Paths for cgroup v2 */
#define CGROUPV2_BASE    "/sys/fs/cgroup"
#define CGROUPV2_PATH    CGROUPV2_BASE "/" CGROUP_NAME

/* Paths for cgroup v1 */
#define CGROUPV1_BASE    "/sys/fs/cgroup/memory"
#define CGROUPV1_PATH    CGROUPV1_BASE "/" CGROUP_NAME

/* ------------------------------------------------------------------
 * Helper: write a string to a file
 * ------------------------------------------------------------------ */
static int write_file(const char *path, const char *value)
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        fprintf(stderr, "Cannot write '%s' to %s: %s\n",
                value, path, strerror(errno));
        return -1;
    }
    fprintf(fp, "%s", value);
    fclose(fp);
    return 0;
}

/* ------------------------------------------------------------------
 * Helper: read a file into buffer
 * ------------------------------------------------------------------ */
static ssize_t read_file(const char *path, char *buf, size_t bufsz)
{
    FILE *fp = fopen(path, "r");
    if (!fp)
        return -1;
    size_t n = fread(buf, 1, bufsz - 1, fp);
    buf[n] = '\0';
    fclose(fp);
    return (ssize_t)n;
}

/* ------------------------------------------------------------------
 * Detect cgroup version
 * ------------------------------------------------------------------ */
static int detect_cgroup_version(void)
{
    struct stat st;

    /* Check if cgroup2 filesystem is mounted at the standard location */
    if (stat(CGROUPV2_BASE "/cgroup.controllers", &st) == 0)
        return 2;

    /* Check if cgroup v1 memory controller is available */
    if (stat(CGROUPV1_BASE, &st) == 0)
        return 1;

    return 0;
}

/* ------------------------------------------------------------------
 * Set up cgroup v2 memory limit
 * ------------------------------------------------------------------ */
static int setup_cgroupv2(pid_t child_pid)
{
    char buf[256];

    printf("Using cgroup v2\n");

    /* Create cgroup directory */
    if (mkdir(CGROUPV2_PATH, 0755) < 0 && errno != EEXIST) {
        perror("mkdir cgroup v2");
        return -1;
    }

    /* Set memory limit */
    long limit_bytes = (long)MEMORY_LIMIT_MB * 1024 * 1024;
    snprintf(buf, sizeof(buf), "%ld", limit_bytes);
    if (write_file(CGROUPV2_PATH "/memory.max", buf) < 0)
        return -1;
    printf("Set memory.max = %ld bytes (%d MB)\n", limit_bytes, MEMORY_LIMIT_MB);

    /* Disable swap to ensure OOM happens predictably */
    write_file(CGROUPV2_PATH "/memory.swap.max", "0");

    /* Add child process to the cgroup */
    snprintf(buf, sizeof(buf), "%d", child_pid);
    if (write_file(CGROUPV2_PATH "/cgroup.procs", buf) < 0)
        return -1;
    printf("Added PID %d to cgroup\n", child_pid);

    return 0;
}

/* ------------------------------------------------------------------
 * Set up cgroup v1 memory limit
 * ------------------------------------------------------------------ */
static int setup_cgroupv1(pid_t child_pid)
{
    char buf[256];

    printf("Using cgroup v1\n");

    /* Create cgroup directory */
    if (mkdir(CGROUPV1_PATH, 0755) < 0 && errno != EEXIST) {
        perror("mkdir cgroup v1");
        return -1;
    }

    /* Set memory limit */
    long limit_bytes = (long)MEMORY_LIMIT_MB * 1024 * 1024;
    snprintf(buf, sizeof(buf), "%ld", limit_bytes);
    if (write_file(CGROUPV1_PATH "/memory.limit_in_bytes", buf) < 0)
        return -1;
    printf("Set memory.limit_in_bytes = %ld bytes (%d MB)\n",
           limit_bytes, MEMORY_LIMIT_MB);

    /* Disable swap */
    write_file(CGROUPV1_PATH "/memory.memsw.limit_in_bytes", buf);

    /* Add child process */
    snprintf(buf, sizeof(buf), "%d", child_pid);
    if (write_file(CGROUPV1_PATH "/tasks", buf) < 0)
        return -1;
    printf("Added PID %d to cgroup\n", child_pid);

    return 0;
}

/* ------------------------------------------------------------------
 * Show memory stats after OOM
 * ------------------------------------------------------------------ */
static void show_memory_events(int version)
{
    char buf[4096];

    printf("\n--- Memory events after OOM ---\n");

    if (version == 2) {
        if (read_file(CGROUPV2_PATH "/memory.events", buf, sizeof(buf)) > 0) {
            printf("memory.events:\n%s", buf);
        }
        if (read_file(CGROUPV2_PATH "/memory.current", buf, sizeof(buf)) > 0) {
            printf("memory.current: %s", buf);
        }
    } else {
        if (read_file(CGROUPV1_PATH "/memory.failcnt", buf, sizeof(buf)) > 0) {
            printf("memory.failcnt: %s", buf);
        }
        if (read_file(CGROUPV1_PATH "/memory.usage_in_bytes", buf, sizeof(buf)) > 0) {
            printf("memory.usage_in_bytes: %s", buf);
        }
    }
}

/* ------------------------------------------------------------------
 * Cleanup: remove the cgroup
 * ------------------------------------------------------------------ */
static void cleanup_cgroup(int version)
{
    const char *path = (version == 2) ? CGROUPV2_PATH : CGROUPV1_PATH;
    if (rmdir(path) == 0) {
        printf("Removed cgroup: %s\n", path);
    } else {
        /* This is expected if cgroup still has processes */
        fprintf(stderr, "Cannot remove %s: %s (may need manual cleanup)\n",
                path, strerror(errno));
    }
}

/* ------------------------------------------------------------------
 * Child: allocate memory until killed
 * ------------------------------------------------------------------ */
static void child_allocate(void)
{
    printf("[Child  PID=%d] Starting memory allocation...\n", getpid());
    printf("[Child ] Will allocate %d MB chunks until OOM-killed\n",
           ALLOC_CHUNK_MB);
    printf("[Child ] Memory limit is %d MB\n\n", MEMORY_LIMIT_MB);

    /* Pause briefly to let parent set up cgroup */
    usleep(200000);

    int chunk = 0;
    size_t chunk_bytes = (size_t)ALLOC_CHUNK_MB * 1024 * 1024;

    while (1) {
        /* Allocate 1MB chunk */
        char *ptr = malloc(chunk_bytes);
        if (!ptr) {
            fprintf(stderr, "[Child ] malloc failed at chunk %d\n", chunk);
            break;
        }

        /* Touch every page to ensure physical memory is allocated.
         * Without this, the kernel may defer allocation (lazy allocation)
         * and the process might not actually use memory. */
        memset(ptr, 'A', chunk_bytes);

        chunk++;
        printf("[Child ] Allocated chunk %d (%d MB total)\n",
               chunk, chunk * ALLOC_CHUNK_MB);

        /* Don't free - we want memory to grow until OOM */
        usleep(50000);  /* 50ms delay to see progress */
    }

    /* If we reach here, something went wrong */
    printf("[Child ] Exiting (should have been OOM-killed)\n");
    _exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Cgroup Memory Limit Demo ===\n\n");

    if (geteuid() != 0) {
        fprintf(stderr, "Error: this program requires root privileges.\n");
        fprintf(stderr, "Run with: sudo %s\n", "mem_limit_demo");
        return EXIT_FAILURE;
    }

    /* Detect cgroup version */
    int version = detect_cgroup_version();
    if (version == 0) {
        fprintf(stderr, "Error: no supported cgroup filesystem found.\n");
        return EXIT_FAILURE;
    }

    /* Fork child that will be put into the cgroup */
    pid_t child_pid = fork();
    if (child_pid < 0) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (child_pid == 0) {
        /* Child process */
        child_allocate();
        _exit(EXIT_FAILURE);  /* should not reach here */
    }

    /* Parent: set up cgroup and add child to it */
    printf("[Parent PID=%d] Child PID=%d\n", getpid(), child_pid);

    int ret;
    if (version == 2) {
        ret = setup_cgroupv2(child_pid);
    } else {
        ret = setup_cgroupv1(child_pid);
    }

    if (ret < 0) {
        fprintf(stderr, "Failed to set up cgroup. Killing child.\n");
        kill(child_pid, SIGKILL);
        waitpid(child_pid, NULL, 0);
        return EXIT_FAILURE;
    }

    /* Signal child that cgroup is ready (child is already running
     * but has a small delay before heavy allocation) */
    printf("\n[Parent] Waiting for child to be OOM-killed...\n\n");

    /* Wait for child */
    int status;
    waitpid(child_pid, &status, 0);

    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        printf("\n[Parent] Child was killed by signal %d (%s)\n",
               sig, strsignal(sig));
        if (sig == SIGKILL) {
            printf("[Parent] This is the OOM killer in action!\n");
        }
    } else if (WIFEXITED(status)) {
        printf("\n[Parent] Child exited with status %d\n",
               WEXITSTATUS(status));
    }

    /* Show memory events */
    show_memory_events(version);

    /* Cleanup */
    printf("\n--- Cleanup ---\n");
    cleanup_cgroup(version);

    printf("\n=== Demo Complete ===\n");
    printf("The child process was limited to %d MB of memory.\n",
           MEMORY_LIMIT_MB);
    printf("When it exceeded the limit, the kernel OOM-killed it (SIGKILL).\n");

    return EXIT_SUCCESS;
}
