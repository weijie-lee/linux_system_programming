/*
 * daemon_demo.c - Classic daemon process creation
 *
 * Implements the traditional daemon creation procedure:
 *   1. fork and parent exits
 *   2. setsid to create new session
 *   3. second fork to prevent controlling terminal acquisition
 *   4. chdir to "/"
 *   5. reset umask
 *   6. close/redirect standard file descriptors
 *   7. write periodic timestamps to a log file
 *
 * The daemon writes a timestamp to /tmp/daemon_demo.log every 5 seconds
 * and stores its PID in /tmp/daemon_demo.pid.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o daemon_demo daemon_demo.c
 *
 * Usage:
 *   ./daemon_demo                          # start the daemon
 *   tail -f /tmp/daemon_demo.log           # watch log output
 *   kill $(cat /tmp/daemon_demo.pid)       # stop the daemon
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <errno.h>

#define PID_FILE  "/tmp/daemon_demo.pid"
#define LOG_FILE  "/tmp/daemon_demo.log"
#define INTERVAL  5   /* seconds between log writes */

/* Global flag for graceful shutdown */
static volatile sig_atomic_t g_running = 1;

/*
 * signal_handler - Handle termination signals for graceful shutdown.
 */
static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/*
 * write_pid_file - Write the current PID to the PID file.
 *                  Returns 0 on success, -1 on failure.
 */
static int write_pid_file(const char *path)
{
    FILE *fp = fopen(path, "w");
    if (fp == NULL) {
        return -1;
    }

    fprintf(fp, "%d\n", getpid());
    fclose(fp);
    return 0;
}

/*
 * check_pid_file - Check if another instance is already running.
 *                  Returns 0 if no other instance, -1 if already running.
 */
static int check_pid_file(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        return 0;  /* No PID file - no other instance */
    }

    pid_t old_pid = 0;
    if (fscanf(fp, "%d", &old_pid) == 1 && old_pid > 0) {
        /* Check if the process is still running */
        if (kill(old_pid, 0) == 0) {
            fprintf(stderr, "Daemon already running with PID %d\n", old_pid);
            fclose(fp);
            return -1;
        }
        /* Process doesn't exist - stale PID file */
    }

    fclose(fp);
    return 0;
}

/*
 * daemonize - Perform the classic daemon creation procedure.
 *             Returns 0 on success (in the daemon process),
 *             or exits/returns -1 on failure.
 */
static int daemonize(void)
{
    pid_t pid;

    /*
     * Step 1: First fork.
     * The parent exits, and the child continues.
     * This ensures the child is not a process group leader
     * (required for setsid to succeed).
     */
    pid = fork();
    if (pid < 0) {
        perror("fork (first)");
        return -1;
    }
    if (pid > 0) {
        /* Parent: print info and exit */
        printf("Daemon starting... first child PID=%d\n", pid);
        _exit(EXIT_SUCCESS);
    }

    /* --- First child continues --- */

    /*
     * Step 2: Create a new session.
     * - Becomes session leader (SID == PID)
     * - Becomes process group leader (PGID == PID)
     * - Loses controlling terminal
     */
    if (setsid() == -1) {
        perror("setsid");
        return -1;
    }

    /*
     * Step 3: Second fork (recommended but optional).
     * The first child (session leader) exits.
     * The grandchild is NOT a session leader, so it can never
     * accidentally acquire a controlling terminal by opening
     * a terminal device.
     */
    pid = fork();
    if (pid < 0) {
        perror("fork (second)");
        return -1;
    }
    if (pid > 0) {
        /* First child exits */
        _exit(EXIT_SUCCESS);
    }

    /* --- Grandchild (the actual daemon) continues --- */

    /*
     * Step 4: Change working directory to root.
     * This prevents the daemon from holding a reference to
     * a mounted filesystem, which would prevent unmounting.
     */
    if (chdir("/") == -1) {
        perror("chdir");
        return -1;
    }

    /*
     * Step 5: Reset file creation mask.
     * Clear any inherited umask so the daemon has full control
     * over file permissions it creates.
     */
    umask(0);

    /*
     * Step 6: Close standard file descriptors and redirect to /dev/null.
     * The daemon has no terminal, so stdin/stdout/stderr are useless.
     * Redirecting to /dev/null prevents errors if code accidentally
     * reads/writes to these file descriptors.
     */
    close(STDIN_FILENO);
    close(STDOUT_FILENO);
    close(STDERR_FILENO);

    /* Open /dev/null for fd 0 (stdin) */
    int fd0 = open("/dev/null", O_RDONLY);
    if (fd0 == -1) {
        /* Can't even report this error - no stderr! */
        return -1;
    }

    /* Open /dev/null for fd 1 (stdout) */
    int fd1 = open("/dev/null", O_WRONLY);
    if (fd1 == -1) {
        return -1;
    }

    /* Open /dev/null for fd 2 (stderr) */
    int fd2 = open("/dev/null", O_WRONLY);
    if (fd2 == -1) {
        return -1;
    }

    /*
     * Verify we got the expected file descriptor numbers.
     * Since we closed 0, 1, 2 first, the opens should assign them
     * in order. This is a safety check.
     */
    if (fd0 != STDIN_FILENO || fd1 != STDOUT_FILENO || fd2 != STDERR_FILENO) {
        /* Unexpected fd assignment - something is wrong */
        return -1;
    }

    return 0;
}

/*
 * daemon_main_loop - The daemon's main work loop.
 *                    Writes periodic timestamps to a log file.
 */
static void daemon_main_loop(void)
{
    /* Install signal handlers for graceful shutdown */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGHUP,  &sa, NULL);

    /* Ignore SIGPIPE */
    signal(SIGPIPE, SIG_IGN);

    /* Write PID file */
    if (write_pid_file(PID_FILE) == -1) {
        /* Can't write to log either since stdout is /dev/null */
        _exit(EXIT_FAILURE);
    }

    /* Open log file */
    FILE *log_fp = fopen(LOG_FILE, "a");
    if (log_fp == NULL) {
        unlink(PID_FILE);
        _exit(EXIT_FAILURE);
    }

    /* Log startup */
    time_t now = time(NULL);
    char time_buf[64];
    struct tm tm_buf;
    localtime_r(&now, &tm_buf);
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_buf);
    fprintf(log_fp, "[%s] Daemon started (PID=%d, SID=%d, PGID=%d)\n",
            time_buf, getpid(), getsid(0), getpgrp());
    fflush(log_fp);

    /* Main loop: write timestamp every INTERVAL seconds */
    unsigned long iteration = 0;
    while (g_running) {
        sleep(INTERVAL);

        if (!g_running) {
            break;
        }

        iteration++;
        now = time(NULL);
        localtime_r(&now, &tm_buf);
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_buf);

        fprintf(log_fp, "[%s] Heartbeat #%lu (PID=%d)\n",
                time_buf, iteration, getpid());
        fflush(log_fp);
    }

    /* Graceful shutdown */
    now = time(NULL);
    localtime_r(&now, &tm_buf);
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_buf);
    fprintf(log_fp, "[%s] Daemon shutting down gracefully (PID=%d)\n",
            time_buf, getpid());
    fclose(log_fp);

    /* Remove PID file */
    unlink(PID_FILE);
}

int main(int argc, char *argv[])
{
    /* Simple argument handling */
    if (argc > 1 && strcmp(argv[1], "--help") == 0) {
        printf("Usage: %s [--foreground]\n", argv[0]);
        printf("\n");
        printf("Options:\n");
        printf("  --foreground  Run in foreground (skip daemonization)\n");
        printf("  --help        Show this help message\n");
        printf("\n");
        printf("Files:\n");
        printf("  PID file: %s\n", PID_FILE);
        printf("  Log file: %s\n", LOG_FILE);
        printf("\n");
        printf("Stop the daemon:\n");
        printf("  kill $(cat %s)\n", PID_FILE);
        return EXIT_SUCCESS;
    }

    /* Check for existing instance */
    if (check_pid_file(PID_FILE) == -1) {
        return EXIT_FAILURE;
    }

    int foreground = 0;
    if (argc > 1 && strcmp(argv[1], "--foreground") == 0) {
        foreground = 1;
    }

    if (foreground) {
        printf("Running in foreground mode (PID=%d)\n", getpid());
        printf("Press Ctrl+C to stop.\n");
        printf("Log file: %s\n", LOG_FILE);

        /* In foreground mode, we still write to the log file
         * but we can also see output on the terminal */
        daemon_main_loop();
    } else {
        printf("Daemonizing...\n");
        printf("PID file: %s\n", PID_FILE);
        printf("Log file: %s\n", LOG_FILE);
        printf("Stop with: kill $(cat %s)\n", PID_FILE);

        /*
         * Daemonize - after this call, we're in the daemon process.
         * The original parent has already exited.
         * stdout/stderr are now /dev/null.
         */
        if (daemonize() == -1) {
            fprintf(stderr, "Failed to daemonize\n");
            return EXIT_FAILURE;
        }

        /* We're now the daemon - enter main loop */
        daemon_main_loop();
    }

    return EXIT_SUCCESS;
}
