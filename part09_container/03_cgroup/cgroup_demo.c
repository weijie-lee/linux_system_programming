/*
 * cgroup_demo.c - Read and display cgroup information
 *
 * Reads /proc/self/cgroup, detects v1 vs v2, lists available
 * controllers, and shows the current cgroup hierarchy.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o cgroup_demo cgroup_demo.c
 *
 * Usage:
 *   ./cgroup_demo
 */

#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BUF_SIZE 4096

/* ------------------------------------------------------------------
 * Helper: read a file into a buffer (returns bytes read, or -1)
 * ------------------------------------------------------------------ */
static ssize_t read_file(const char *path, char *buf, size_t bufsz)
{
    FILE *fp = fopen(path, "r");
    if (!fp)
        return -1;

    size_t total = 0;
    while (total < bufsz - 1) {
        size_t n = fread(buf + total, 1, bufsz - 1 - total, fp);
        if (n == 0) break;
        total += n;
    }
    buf[total] = '\0';
    fclose(fp);
    return (ssize_t)total;
}

/* ------------------------------------------------------------------
 * Detect cgroup version
 * ------------------------------------------------------------------ */
static int detect_cgroup_version(void)
{
    char buf[BUF_SIZE];

    /* Read /proc/self/cgroup to detect version.
     * v1: multiple lines like "12:memory:/docker/abc123"
     * v2: single line "0::/path" */
    if (read_file("/proc/self/cgroup", buf, sizeof(buf)) <= 0) {
        fprintf(stderr, "Cannot read /proc/self/cgroup\n");
        return -1;
    }

    /* Count lines and check for v2 indicator */
    int lines = 0;
    int has_v2 = 0;
    char *line = strtok(buf, "\n");
    while (line) {
        lines++;
        if (strncmp(line, "0::", 3) == 0) {
            has_v2 = 1;
        }
        line = strtok(NULL, "\n");
    }

    if (has_v2 && lines == 1) {
        return 2;  /* Pure cgroup v2 */
    } else if (has_v2) {
        return 3;  /* Hybrid (v1 + v2) */
    }
    return 1;      /* Pure cgroup v1 */
}

/* ------------------------------------------------------------------
 * Display /proc/self/cgroup contents
 * ------------------------------------------------------------------ */
static void show_proc_cgroup(void)
{
    char buf[BUF_SIZE];

    printf("--- /proc/self/cgroup ---\n");
    if (read_file("/proc/self/cgroup", buf, sizeof(buf)) > 0) {
        printf("%s", buf);
        if (buf[strlen(buf) - 1] != '\n')
            printf("\n");
    } else {
        printf("  (cannot read)\n");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * List cgroup v2 controllers
 * ------------------------------------------------------------------ */
static void show_v2_controllers(void)
{
    char buf[BUF_SIZE];
    const char *ctrl_file = "/sys/fs/cgroup/cgroup.controllers";

    printf("--- Available cgroup v2 controllers ---\n");
    if (read_file(ctrl_file, buf, sizeof(buf)) > 0) {
        /* Controllers are space-separated on a single line */
        char *token = strtok(buf, " \n");
        int count = 0;
        while (token) {
            printf("  [%d] %s\n", ++count, token);
            token = strtok(NULL, " \n");
        }
        if (count == 0) {
            printf("  (none found)\n");
        }
    } else {
        printf("  (cannot read %s - maybe cgroup v1 only)\n", ctrl_file);
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show cgroup v1 controller mount points
 * ------------------------------------------------------------------ */
static void show_v1_mounts(void)
{
    char buf[BUF_SIZE];

    printf("--- Cgroup v1 mount points ---\n");

    FILE *fp = fopen("/proc/mounts", "r");
    if (!fp) {
        printf("  (cannot read /proc/mounts)\n\n");
        return;
    }

    int count = 0;
    while (fgets(buf, sizeof(buf), fp)) {
        if (strstr(buf, "type cgroup ") || strstr(buf, " cgroup ")) {
            /* Filter for cgroup (v1) mounts, not cgroup2 */
            if (!strstr(buf, "cgroup2")) {
                char *mountpoint = NULL;
                /* Parse: device mountpoint type options ... */
                char *p = strchr(buf, ' ');
                if (p) {
                    p++;  /* skip space */
                    char *end = strchr(p, ' ');
                    if (end) {
                        *end = '\0';
                        mountpoint = p;
                    }
                }
                if (mountpoint) {
                    printf("  [%d] %s\n", ++count, mountpoint);
                }
            }
        }
    }
    fclose(fp);

    if (count == 0) {
        printf("  (no cgroup v1 mounts found)\n");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show current cgroup resource limits (v2)
 * ------------------------------------------------------------------ */
static void show_v2_limits(void)
{
    char cgroup_path[512];
    char buf[BUF_SIZE];
    char full_path[1024];

    /* Get our cgroup path from /proc/self/cgroup */
    if (read_file("/proc/self/cgroup", buf, sizeof(buf)) <= 0)
        return;

    /* Parse "0::/path" format */
    char *path_start = strstr(buf, "0::");
    if (!path_start)
        return;

    path_start += 3;  /* skip "0::" */
    char *newline = strchr(path_start, '\n');
    if (newline)
        *newline = '\0';

    snprintf(cgroup_path, sizeof(cgroup_path),
             "/sys/fs/cgroup%s", path_start);

    printf("--- Current cgroup v2 path: %s ---\n", cgroup_path);

    /* Check various resource files */
    const char *resource_files[] = {
        "cpu.max",
        "memory.max",
        "memory.current",
        "pids.max",
        "pids.current",
        "io.max",
        "cpu.stat",
        "memory.stat",
        NULL
    };

    for (int i = 0; resource_files[i]; i++) {
        snprintf(full_path, sizeof(full_path), "%s/%s",
                 cgroup_path, resource_files[i]);
        if (read_file(full_path, buf, sizeof(buf)) > 0) {
            /* Truncate long output */
            char *nl = strchr(buf, '\n');
            if (nl && strchr(nl + 1, '\n')) {
                /* Multi-line: show only first line + count */
                *nl = '\0';
                int extra_lines = 0;
                char *p = nl + 1;
                while (*p) {
                    if (*p == '\n') extra_lines++;
                    p++;
                }
                printf("  %-20s = %s (+ %d more lines)\n",
                       resource_files[i], buf, extra_lines);
            } else {
                /* Single line */
                if (nl) *nl = '\0';
                printf("  %-20s = %s\n", resource_files[i], buf);
            }
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * List child cgroups
 * ------------------------------------------------------------------ */
static void show_child_cgroups(const char *base_path)
{
    DIR *dir = opendir(base_path);
    if (!dir) return;

    printf("--- Child cgroups under %s ---\n", base_path);

    struct dirent *entry;
    int count = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;

        char full_path[1024];
        snprintf(full_path, sizeof(full_path), "%s/%s",
                 base_path, entry->d_name);

        struct stat st;
        if (stat(full_path, &st) == 0 && S_ISDIR(st.st_mode)) {
            /* Check if it has cgroup.procs (indicating it's a cgroup) */
            char procs_path[1080];
            snprintf(procs_path, sizeof(procs_path),
                     "%s/cgroup.procs", full_path);
            if (access(procs_path, R_OK) == 0) {
                printf("  [%d] %s/\n", ++count, entry->d_name);
            }
        }
    }
    closedir(dir);

    if (count == 0) {
        printf("  (no child cgroups)\n");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Cgroup Information Demo ===\n");
    printf("PID: %d\n\n", getpid());

    /* Show /proc/self/cgroup */
    show_proc_cgroup();

    /* Detect version */
    int version = detect_cgroup_version();
    switch (version) {
    case 1:
        printf("Detected: cgroup v1 (legacy hierarchy)\n\n");
        show_v1_mounts();
        break;
    case 2:
        printf("Detected: cgroup v2 (unified hierarchy)\n\n");
        show_v2_controllers();
        show_v2_limits();
        show_child_cgroups("/sys/fs/cgroup");
        break;
    case 3:
        printf("Detected: hybrid mode (cgroup v1 + v2)\n\n");
        show_v1_mounts();
        show_v2_controllers();
        break;
    default:
        printf("Could not detect cgroup version.\n\n");
        break;
    }

    printf("=== Done ===\n");
    return EXIT_SUCCESS;
}
