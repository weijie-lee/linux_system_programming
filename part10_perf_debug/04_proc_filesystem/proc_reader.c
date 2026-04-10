/*
 * proc_reader.c - Read and parse various /proc files
 *
 * Demonstrates how to extract system and process information from
 * the /proc pseudo-filesystem. This is how tools like top, ps,
 * free, and vmstat get their data.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o proc_reader proc_reader.c
 *
 * Usage:
 *   ./proc_reader
 *   ./proc_reader <PID>    # Show info for a specific process
 */

#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define BUF_SIZE 8192

/* ------------------------------------------------------------------
 * Helper: read a file into buffer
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
 * Parse and display /proc/meminfo
 * ------------------------------------------------------------------ */
static void show_meminfo(void)
{
    char buf[BUF_SIZE];

    printf("=== Memory Information (/proc/meminfo) ===\n");

    if (read_file("/proc/meminfo", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/meminfo\n\n");
        return;
    }

    /* Extract key fields */
    const char *fields[] = {
        "MemTotal:", "MemFree:", "MemAvailable:", "Buffers:",
        "Cached:", "SwapTotal:", "SwapFree:", "Dirty:",
        "Shmem:", "Slab:", NULL
    };

    for (int i = 0; fields[i]; i++) {
        char *line = strstr(buf, fields[i]);
        if (line) {
            char *end = strchr(line, '\n');
            if (end) *end = '\0';
            printf("  %s\n", line);
            if (end) *end = '\n';
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Parse and display /proc/cpuinfo (summary)
 * ------------------------------------------------------------------ */
static void show_cpuinfo(void)
{
    char buf[BUF_SIZE * 4];  /* cpuinfo can be large */

    printf("=== CPU Information (/proc/cpuinfo) ===\n");

    if (read_file("/proc/cpuinfo", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/cpuinfo\n\n");
        return;
    }

    /* Count processors */
    int cpu_count = 0;
    char *pos = buf;
    while ((pos = strstr(pos, "processor")) != NULL) {
        cpu_count++;
        pos++;
    }
    printf("  CPU count: %d\n", cpu_count);

    /* Extract model name (from first processor entry) */
    char *model = strstr(buf, "model name");
    if (model) {
        char *colon = strchr(model, ':');
        if (colon) {
            colon++;
            while (*colon == ' ' || *colon == '\t') colon++;
            char *end = strchr(colon, '\n');
            if (end) *end = '\0';
            printf("  Model: %s\n", colon);
            if (end) *end = '\n';
        }
    }

    /* Extract cache size */
    char *cache = strstr(buf, "cache size");
    if (cache) {
        char *colon = strchr(cache, ':');
        if (colon) {
            colon++;
            while (*colon == ' ') colon++;
            char *end = strchr(colon, '\n');
            if (end) *end = '\0';
            printf("  Cache: %s\n", colon);
            if (end) *end = '\n';
        }
    }

    printf("\n");
}

/* ------------------------------------------------------------------
 * Parse and display /proc/loadavg
 * ------------------------------------------------------------------ */
static void show_loadavg(void)
{
    char buf[256];

    printf("=== Load Average (/proc/loadavg) ===\n");

    if (read_file("/proc/loadavg", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/loadavg\n\n");
        return;
    }

    float load1, load5, load15;
    int running, total;
    int last_pid;

    if (sscanf(buf, "%f %f %f %d/%d %d",
               &load1, &load5, &load15, &running, &total, &last_pid) == 6) {
        printf("  1-min:  %.2f\n", load1);
        printf("  5-min:  %.2f\n", load5);
        printf("  15-min: %.2f\n", load15);
        printf("  Running/Total: %d/%d\n", running, total);
        printf("  Last PID: %d\n", last_pid);
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Parse and display /proc/PID/status
 * ------------------------------------------------------------------ */
static void show_process_status(pid_t pid)
{
    char path[256], buf[BUF_SIZE];

    printf("=== Process Status (/proc/%d/status) ===\n", pid);

    snprintf(path, sizeof(path), "/proc/%d/status", pid);
    if (read_file(path, buf, sizeof(buf)) <= 0) {
        printf("  Cannot read %s\n\n", path);
        return;
    }

    /* Display selected fields */
    const char *fields[] = {
        "Name:", "Umask:", "State:", "Tgid:", "Pid:", "PPid:",
        "Uid:", "Gid:", "VmPeak:", "VmSize:", "VmRSS:", "VmData:",
        "VmStk:", "VmExe:", "VmLib:", "Threads:", "voluntary_ctxt_switches:",
        "nonvoluntary_ctxt_switches:", NULL
    };

    for (int i = 0; fields[i]; i++) {
        char *line = strstr(buf, fields[i]);
        if (line) {
            /* Check it's at the start of a line */
            if (line != buf && *(line - 1) != '\n')
                continue;
            char *end = strchr(line, '\n');
            if (end) *end = '\0';
            printf("  %s\n", line);
            if (end) *end = '\n';
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show /proc/PID/maps (memory layout)
 * ------------------------------------------------------------------ */
static void show_process_maps(pid_t pid)
{
    char path[256], buf[BUF_SIZE * 4];

    printf("=== Memory Maps (/proc/%d/maps) ===\n", pid);

    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    if (read_file(path, buf, sizeof(buf)) <= 0) {
        printf("  Cannot read %s\n\n", path);
        return;
    }

    /* Print first 15 lines */
    int lines = 0;
    char *line = strtok(buf, "\n");
    while (line && lines < 15) {
        printf("  %s\n", line);
        line = strtok(NULL, "\n");
        lines++;
    }
    if (line) {
        printf("  ... (truncated, more entries follow)\n");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show /proc/PID/fd (open file descriptors)
 * ------------------------------------------------------------------ */
static void show_process_fds(pid_t pid)
{
    char path[256];

    printf("=== Open File Descriptors (/proc/%d/fd/) ===\n", pid);

    snprintf(path, sizeof(path), "/proc/%d/fd", pid);
    DIR *dir = opendir(path);
    if (!dir) {
        printf("  Cannot read %s (may need root)\n\n", path);
        return;
    }

    struct dirent *entry;
    int count = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;

        char link_path[512], target[512];
        snprintf(link_path, sizeof(link_path), "%s/%s", path, entry->d_name);

        ssize_t len = readlink(link_path, target, sizeof(target) - 1);
        if (len > 0) {
            target[len] = '\0';
            printf("  fd %s -> %s\n", entry->d_name, target);
        }
        count++;
    }
    closedir(dir);

    printf("  Total open FDs: %d\n\n", count);
}

/* ------------------------------------------------------------------
 * Show network statistics (/proc/net/dev)
 * ------------------------------------------------------------------ */
static void show_network_stats(void)
{
    char buf[BUF_SIZE];

    printf("=== Network Interface Statistics (/proc/net/dev) ===\n");

    if (read_file("/proc/net/dev", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/net/dev\n\n");
        return;
    }

    /* Skip first two header lines */
    char *line = strtok(buf, "\n");
    line = strtok(NULL, "\n");  /* second header */

    printf("  %-12s %15s %15s %10s %10s\n",
           "Interface", "RX bytes", "TX bytes", "RX pkts", "TX pkts");
    printf("  %-12s %15s %15s %10s %10s\n",
           "----------", "--------", "--------", "-------", "-------");

    while ((line = strtok(NULL, "\n")) != NULL) {
        char iface[32];
        unsigned long long rx_bytes, rx_pkts, rx_errs, rx_drop;
        unsigned long long rx_fifo, rx_frame, rx_comp, rx_multi;
        unsigned long long tx_bytes, tx_pkts;

        /* Parse the line: interface: rx_bytes rx_packets ... tx_bytes tx_packets ... */
        while (*line == ' ') line++;
        char *colon = strchr(line, ':');
        if (!colon) continue;

        size_t iface_len = (size_t)(colon - line);
        if (iface_len >= sizeof(iface)) iface_len = sizeof(iface) - 1;
        memcpy(iface, line, iface_len);
        iface[iface_len] = '\0';

        if (sscanf(colon + 1, "%llu %llu %llu %llu %llu %llu %llu %llu %llu %llu",
                   &rx_bytes, &rx_pkts, &rx_errs, &rx_drop,
                   &rx_fifo, &rx_frame, &rx_comp, &rx_multi,
                   &tx_bytes, &tx_pkts) >= 10) {
            printf("  %-12s %15llu %15llu %10llu %10llu\n",
                   iface, rx_bytes, tx_bytes, rx_pkts, tx_pkts);
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show /proc/net/tcp (TCP connections summary)
 * ------------------------------------------------------------------ */
static void show_tcp_connections(void)
{
    char buf[BUF_SIZE * 4];

    printf("=== TCP Connections (/proc/net/tcp) ===\n");

    if (read_file("/proc/net/tcp", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/net/tcp\n\n");
        return;
    }

    /* Count connections by state */
    int states[16] = {0};
    const char *state_names[] = {
        [1]  = "ESTABLISHED",
        [2]  = "SYN_SENT",
        [3]  = "SYN_RECV",
        [4]  = "FIN_WAIT1",
        [5]  = "FIN_WAIT2",
        [6]  = "TIME_WAIT",
        [7]  = "CLOSE",
        [8]  = "CLOSE_WAIT",
        [9]  = "LAST_ACK",
        [10] = "LISTEN",
        [11] = "CLOSING",
    };

    char *line = strtok(buf, "\n");  /* skip header */
    int total = 0;

    while ((line = strtok(NULL, "\n")) != NULL) {
        /* Format: sl local_addr rem_addr st ... */
        unsigned int state;
        char local[64], remote[64];
        if (sscanf(line, "%*d: %63s %63s %X", local, remote, &state) == 3) {
            if (state < 16) {
                states[state]++;
            }
            total++;
        }
    }

    printf("  Total connections: %d\n", total);
    for (int i = 1; i < 12; i++) {
        if (states[i] > 0) {
            printf("  %-15s: %d\n",
                   state_names[i] ? state_names[i] : "UNKNOWN",
                   states[i]);
        }
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show /proc/uptime
 * ------------------------------------------------------------------ */
static void show_uptime(void)
{
    char buf[128];

    printf("=== System Uptime (/proc/uptime) ===\n");

    if (read_file("/proc/uptime", buf, sizeof(buf)) <= 0) {
        printf("  Cannot read /proc/uptime\n\n");
        return;
    }

    double uptime, idle;
    if (sscanf(buf, "%lf %lf", &uptime, &idle) == 2) {
        int days    = (int)(uptime / 86400);
        int hours   = (int)((uptime - days * 86400) / 3600);
        int minutes = (int)((uptime - days * 86400 - hours * 3600) / 60);

        printf("  Uptime: %d days, %d hours, %d minutes (%.0f seconds)\n",
               days, hours, minutes, uptime);
        printf("  Idle:   %.0f seconds (%.1f%%)\n",
               idle, (idle / uptime) * 100.0);
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    pid_t target_pid;

    if (argc > 1) {
        target_pid = (pid_t)atoi(argv[1]);
        printf("=== /proc Reader (target PID: %d) ===\n\n", target_pid);
    } else {
        target_pid = getpid();
        printf("=== /proc Reader (self PID: %d) ===\n\n", target_pid);
    }

    /* System-level information */
    show_uptime();
    show_loadavg();
    show_meminfo();
    show_cpuinfo();
    show_network_stats();
    show_tcp_connections();

    /* Process-level information */
    show_process_status(target_pid);
    show_process_maps(target_pid);
    show_process_fds(target_pid);

    printf("=== Done ===\n");
    printf("The /proc filesystem is the data source for:\n");
    printf("  ps, top, htop, free, vmstat, iostat, netstat, ss, ...\n");

    return EXIT_SUCCESS;
}
