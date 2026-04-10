/*
 * error_wrapper.c - Robust error-handling wrapper functions
 *
 * Implements a consistent error-handling pattern inspired by
 * W. Richard Stevens' APUE (Advanced Programming in the UNIX Environment).
 *
 * Provides:
 *   err_sys()  - Print error message with errno info, then exit
 *   err_quit() - Print error message (no errno), then exit
 *   err_warn() - Print warning with errno info, do NOT exit
 *   err_msg()  - Print warning (no errno), do NOT exit
 *
 * Also demonstrates using these wrappers in a realistic scenario:
 * opening files, reading, writing with proper error handling.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o error_wrapper error_wrapper.c
 * Usage: ./error_wrapper
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

/* Maximum length for error messages */
#define ERR_MAXLINE 4096

/* ================================================================
 * Error-handling wrapper functions
 * ================================================================ */

/*
 * err_output - internal helper for formatted error output
 *
 * @fmt:         printf-style format string
 * @ap:          va_list of arguments
 * @use_errno:   if non-zero, append ": <errno description>" to message
 * @do_exit:     if non-zero, call exit(1) after printing
 */
static void err_output(const char *fmt, va_list ap, int use_errno, int do_exit)
{
    int saved_errno = errno;     /* save errno before any output calls */
    char buf[ERR_MAXLINE];

    /* Format the user's message */
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);

    /* Append errno description if requested */
    if (use_errno && n >= 0 && (size_t)n < sizeof(buf) - 1) {
        snprintf(buf + n, sizeof(buf) - (size_t)n,
                 ": %s (errno=%d)", strerror(saved_errno), saved_errno);
    }

    /* Ensure newline at end */
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] != '\n') {
        if (len < sizeof(buf) - 1) {
            buf[len] = '\n';
            buf[len + 1] = '\0';
        }
    }

    /* Write to stderr using write() to avoid buffering issues */
    /* fflush first to ensure any buffered stdout is flushed */
    fflush(stdout);

    /* Use fprintf for simplicity; in a signal handler, use write() */
    fputs(buf, stderr);

    if (do_exit) {
        exit(EXIT_FAILURE);
    }
}

/*
 * err_sys - fatal error related to a system call
 *
 * Prints the formatted message followed by ": <errno description>",
 * then exits the program. Use when a syscall fails and recovery
 * is not possible.
 *
 * Example: err_sys("cannot open %s", filename);
 * Output:  cannot open data.txt: No such file or directory (errno=2)
 */
static void err_sys(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    err_output(fmt, ap, 1, 1);  /* use_errno=1, do_exit=1 */
    va_end(ap);
}

/*
 * err_quit - fatal error unrelated to a system call
 *
 * Prints the formatted message and exits. Does NOT include errno info.
 * Use for logic errors, invalid arguments, etc.
 *
 * Example: err_quit("invalid argument: count=%d", count);
 * Output:  invalid argument: count=-1
 */
static void err_quit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    err_output(fmt, ap, 0, 1);  /* use_errno=0, do_exit=1 */
    va_end(ap);
}

/*
 * err_warn - non-fatal warning related to a system call
 *
 * Like err_sys but does NOT exit. Use when you want to report
 * an error but continue execution.
 *
 * Example: err_warn("cannot stat %s", path);
 * Output:  cannot stat /tmp/foo: No such file or directory (errno=2)
 */
static void err_warn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    err_output(fmt, ap, 1, 0);  /* use_errno=1, do_exit=0 */
    va_end(ap);
}

/*
 * err_msg - non-fatal warning unrelated to a system call
 *
 * Like err_quit but does NOT exit. Use for informational warnings.
 *
 * Example: err_msg("skipping empty line at line %d", lineno);
 * Output:  skipping empty line at line 42
 */
static void err_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    err_output(fmt, ap, 0, 0);  /* use_errno=0, do_exit=0 */
    va_end(ap);
}

/* ================================================================
 * Safe syscall wrappers (another common pattern)
 * ================================================================ */

/*
 * safe_open - open() with automatic error handling
 *
 * Returns the file descriptor on success, or calls err_sys() and
 * exits on failure. Simplifies the caller's code.
 */
static int safe_open(const char *path, int flags, mode_t mode)
{
    int fd = open(path, flags, mode);
    if (fd < 0) {
        err_sys("open(\"%s\")", path);
    }
    return fd;
}

/*
 * safe_read - read() with EINTR retry and error handling
 *
 * Automatically retries on EINTR (interrupted by signal).
 * Returns the number of bytes read, or calls err_sys() on error.
 * Returns 0 on EOF.
 */
static ssize_t safe_read(int fd, void *buf, size_t count)
{
    ssize_t n;
    do {
        n = read(fd, buf, count);
    } while (n < 0 && errno == EINTR);

    if (n < 0) {
        err_sys("read(fd=%d)", fd);
    }
    return n;
}

/*
 * safe_write - write() with full-write guarantee and error handling
 *
 * Handles short writes by looping. Retries on EINTR.
 * Calls err_sys() on unrecoverable error.
 */
static void safe_write(int fd, const void *buf, size_t count)
{
    const char *ptr = (const char *)buf;
    size_t remaining = count;

    while (remaining > 0) {
        ssize_t n = write(fd, ptr, remaining);
        if (n < 0) {
            if (errno == EINTR) {
                continue;   /* retry on signal interruption */
            }
            err_sys("write(fd=%d)", fd);
        }
        ptr += n;
        remaining -= (size_t)n;
    }
}

/*
 * safe_close - close() with error handling
 */
static void safe_close(int fd)
{
    if (close(fd) < 0) {
        err_warn("close(fd=%d)", fd);  /* warn but don't exit */
    }
}

/* ================================================================
 * Demonstration
 * ================================================================ */

/*
 * demo_error_wrappers - show err_sys, err_warn, err_msg, err_quit in action
 */
static void demo_error_wrappers(void)
{
    printf("=== Demo 1: Error wrapper functions ===\n\n");

    /* err_warn: non-fatal, with errno */
    printf("[1] err_warn() - report error, continue execution:\n");
    int fd = open("/nonexistent_file_for_demo", O_RDONLY);
    if (fd < 0) {
        err_warn("cannot open /nonexistent_file_for_demo");
    }
    printf("    (execution continues after err_warn)\n\n");

    /* err_msg: non-fatal, without errno */
    printf("[2] err_msg() - informational warning:\n");
    err_msg("processing file: skipped 3 empty lines");
    printf("    (execution continues after err_msg)\n\n");

    /* We don't call err_sys or err_quit here since they exit */
    printf("[3] err_sys()  - would print error with errno, then EXIT\n");
    printf("[4] err_quit() - would print error (no errno), then EXIT\n\n");
}

/*
 * demo_safe_wrappers - demonstrate safe syscall wrapper pattern
 */
static void demo_safe_wrappers(void)
{
    printf("=== Demo 2: Safe syscall wrappers ===\n\n");

    const char *test_file = "/tmp/error_wrapper_demo.txt";
    const char *test_data = "Hello from error_wrapper demo!\n"
                            "This file was created with safe_write().\n"
                            "Line 3: error handling is important.\n";

    /* Write test data using safe wrappers */
    printf("[1] Writing to %s using safe_open/safe_write/safe_close...\n",
           test_file);
    int fd = safe_open(test_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    safe_write(fd, test_data, strlen(test_data));
    safe_close(fd);
    printf("    Written %zu bytes successfully.\n\n", strlen(test_data));

    /* Read it back using safe wrappers */
    printf("[2] Reading back using safe_open/safe_read/safe_close...\n");
    fd = safe_open(test_file, O_RDONLY, 0);

    char buf[256];
    ssize_t n = safe_read(fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("    Read %zd bytes:\n", n);
        /* Print each line with indentation */
        char *line = buf;
        while (line && *line) {
            char *next = strchr(line, '\n');
            if (next) {
                *next = '\0';
                printf("      %s\n", line);
                line = next + 1;
            } else {
                printf("      %s\n", line);
                break;
            }
        }
    }

    safe_close(fd);

    /* Cleanup */
    if (unlink(test_file) < 0) {
        err_warn("unlink %s", test_file);
    } else {
        printf("\n    Cleaned up %s\n\n", test_file);
    }
}

/*
 * demo_error_pattern_comparison - compare error handling patterns
 */
static void demo_error_pattern_comparison(void)
{
    printf("=== Demo 3: Error handling patterns compared ===\n\n");

    const char *path = "/nonexistent_file";

    /* Pattern 1: Raw error handling (verbose but explicit) */
    printf("[Pattern 1] Raw error handling:\n");
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        int saved = errno;
        fprintf(stderr, "    open(\"%s\"): %s (errno=%d)\n",
                path, strerror(saved), saved);
    }

    /* Pattern 2: perror (simple but limited formatting) */
    printf("[Pattern 2] Using perror():\n");
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        printf("    ");
        perror("    open");
    }

    /* Pattern 3: err_warn wrapper (clean, consistent) */
    printf("[Pattern 3] Using err_warn():\n");
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        err_warn("    open(\"%s\")", path);
    }

    /* Pattern 4: Safe wrapper (most concise - error handling is automatic) */
    printf("[Pattern 4] Safe wrapper (auto-exits on error):\n");
    printf("    safe_open() would print error and exit(1)\n");
    printf("    Best when failure is unrecoverable.\n\n");

    printf("  Recommendation:\n");
    printf("  - Use err_warn/err_sys for application-level code.\n");
    printf("  - Use safe_*() wrappers for prototyping and simple programs.\n");
    printf("  - Always prefer explicit error checking in library code.\n");
}

int main(void)
{
    printf("============================================\n");
    printf("  Error-Handling Wrapper Demo (APUE Style)\n");
    printf("============================================\n\n");

    demo_error_wrappers();
    demo_safe_wrappers();
    demo_error_pattern_comparison();

    printf("\n============================================\n");
    printf("  Summary: Error-Handling Best Practices\n");
    printf("============================================\n");
    printf("  1. ALWAYS check return values of system calls.\n");
    printf("  2. Save errno IMMEDIATELY after a failed call.\n");
    printf("  3. Use a consistent error-reporting pattern.\n");
    printf("  4. Use err_sys/err_warn for system call errors.\n");
    printf("  5. Use err_quit/err_msg for non-system errors.\n");
    printf("  6. Handle EINTR in read/write loops.\n");
    printf("  7. Remember: pthread functions don't use errno.\n");

    return EXIT_SUCCESS;
}
