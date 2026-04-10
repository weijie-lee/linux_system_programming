/*
 * variadic_macro.c - Variadic macros for logging and utility
 *
 * Demonstrates:
 *   1. Basic variadic macros (__VA_ARGS__)
 *   2. LOG macro with file/line info and log levels
 *   3. GCC extension ##__VA_ARGS__ to handle empty variadic args
 *   4. Safe cleanup macros (goto-based error handling)
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o variadic_macro variadic_macro.c
 *
 * Build with debug logging:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -DLOG_LEVEL=0 -o variadic_macro variadic_macro.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>

/* ========================================================================
 * 1. Basic variadic macros
 *
 * The ... parameter captures zero or more extra arguments.
 * __VA_ARGS__ expands to whatever was captured.
 * ======================================================================== */

/* Simple wrapper that adds a newline */
#define PRINTLN(fmt, ...) printf(fmt "\n", ##__VA_ARGS__)

/* Print with a prefix */
#define INFO(fmt, ...)  printf("[INFO]  " fmt "\n", ##__VA_ARGS__)
#define WARN(fmt, ...)  printf("[WARN]  " fmt "\n", ##__VA_ARGS__)
#define ERROR(fmt, ...) fprintf(stderr, "[ERROR] " fmt "\n", ##__VA_ARGS__)

/*
 * Note on ##__VA_ARGS__ (GCC extension):
 *
 * When __VA_ARGS__ is empty, the comma before it would be a syntax error:
 *   printf("hello\n", )   <-- trailing comma is invalid
 *
 * The ## before __VA_ARGS__ tells GCC to remove the preceding comma
 * when the variadic arguments are empty:
 *   printf("hello\n")     <-- correct
 *
 * C23 introduces __VA_OPT__() as the standard way to handle this:
 *   #define PRINTLN(fmt, ...) printf(fmt "\n" __VA_OPT__(,) __VA_ARGS__)
 */

static void demo_basic_variadic(void)
{
    printf("[1] Basic variadic macros\n");

    /* With arguments */
    PRINTLN("  Hello, %s! You are %d years old.", "Alice", 30);

    /* Without variadic arguments (##__VA_ARGS__ removes trailing comma) */
    PRINTLN("  A message with no extra args.");

    /* Info/Warn/Error variants */
    INFO("  System started, PID = %d", 12345);
    WARN("  Memory usage at %d%%", 85);
    ERROR("  Failed to open file: %s", "config.txt");

    printf("\n");
}

/* ========================================================================
 * 2. LOG macro system with levels and file/line info
 *
 * A production-quality logging macro that includes:
 *   - Log level filtering (compile-time and run-time)
 *   - Source file, line number, function name
 *   - Color output (optional, via ANSI escape codes)
 * ======================================================================== */

/* Log levels */
#define LOG_LVL_DEBUG   0
#define LOG_LVL_INFO    1
#define LOG_LVL_WARN    2
#define LOG_LVL_ERROR   3
#define LOG_LVL_NONE    4

/* Default minimum log level (can be overridden with -DLOG_LEVEL=N) */
#ifndef LOG_LEVEL
    #define LOG_LEVEL LOG_LVL_INFO
#endif

/* ANSI color codes */
#define ANSI_RESET   "\033[0m"
#define ANSI_GRAY    "\033[90m"
#define ANSI_GREEN   "\033[32m"
#define ANSI_YELLOW  "\033[33m"
#define ANSI_RED     "\033[31m"

/* Core logging macro - only compiles if level meets threshold */
#define LOG(level, color, label, fmt, ...)                                 \
    do {                                                                   \
        if ((level) >= LOG_LEVEL) {                                        \
            fprintf(stderr,                                                \
                    color "[" label "] " ANSI_RESET                        \
                    ANSI_GRAY "%s:%d:%s(): " ANSI_RESET                    \
                    fmt "\n",                                              \
                    __FILE__, __LINE__, __func__,                           \
                    ##__VA_ARGS__);                                         \
        }                                                                  \
    } while (0)

/* Convenience macros for each log level */
#define LOG_DEBUG(fmt, ...) LOG(LOG_LVL_DEBUG, ANSI_GRAY,   "DEBUG", fmt, ##__VA_ARGS__)
#define LOG_INFO(fmt, ...)  LOG(LOG_LVL_INFO,  ANSI_GREEN,  "INFO ", fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  LOG(LOG_LVL_WARN,  ANSI_YELLOW, "WARN ", fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) LOG(LOG_LVL_ERROR, ANSI_RED,    "ERROR", fmt, ##__VA_ARGS__)

/* Log with errno information */
#define LOG_ERRNO(fmt, ...)                                                \
    LOG_ERROR(fmt ": %s (errno=%d)", ##__VA_ARGS__, strerror(errno), errno)

static void demo_log_system(void)
{
    printf("[2] LOG macro system with levels\n");
    printf("  Current LOG_LEVEL = %d\n", LOG_LEVEL);

    LOG_DEBUG("This is a debug message (x=%d)", 42);
    LOG_INFO("System initialized with %d workers", 4);
    LOG_WARN("Cache miss rate: %.1f%%", 15.3);
    LOG_ERROR("Connection refused to %s:%d", "localhost", 8080);

    /* Simulate an errno scenario */
    errno = ENOENT;
    LOG_ERRNO("Failed to open '%s'", "/etc/missing.conf");
    errno = 0;

    printf("\n");
}

/* ========================================================================
 * 3. Counted argument macros (advanced trick)
 *
 * Use macro overloading to select different implementations based on
 * the number of arguments.
 * ======================================================================== */

/* Count the number of variadic arguments (up to 5) */
#define COUNT_ARGS(...)       COUNT_ARGS_(__VA_ARGS__, 5, 4, 3, 2, 1, 0)
#define COUNT_ARGS_(a, b, c, d, e, N, ...) N

/* Dispatcher based on argument count */
#define DISPATCH(prefix, ...)                                              \
    DISPATCH_(prefix, COUNT_ARGS(__VA_ARGS__))(__VA_ARGS__)
#define DISPATCH_(prefix, n) DISPATCH__(prefix, n)
#define DISPATCH__(prefix, n) prefix##_##n

/* Example: a PRINT macro that handles 1, 2, or 3 arguments */
#define PRINT_1(a)       printf("  one arg:   %d\n", (a))
#define PRINT_2(a, b)    printf("  two args:  %d, %d\n", (a), (b))
#define PRINT_3(a, b, c) printf("  three args: %d, %d, %d\n", (a), (b), (c))
#define PRINT(...) DISPATCH(PRINT, __VA_ARGS__)

static void demo_counted_args(void)
{
    printf("[3] Counted argument macros\n");
    printf("  COUNT_ARGS(a)       = %d\n", COUNT_ARGS(a));
    printf("  COUNT_ARGS(a,b)     = %d\n", COUNT_ARGS(a, b));
    printf("  COUNT_ARGS(a,b,c)   = %d\n", COUNT_ARGS(a, b, c));

    PRINT(10);
    PRINT(10, 20);
    PRINT(10, 20, 30);

    printf("\n");
}

/* ========================================================================
 * 4. Safe cleanup macros (goto-based error handling)
 *
 * A pattern commonly used in C (especially in the Linux kernel)
 * for error handling with resource cleanup.
 * ======================================================================== */

/* Check a condition; if it fails, log the error and jump to a label */
#define CHECK_OR_GOTO(cond, label, fmt, ...)                               \
    do {                                                                   \
        if (!(cond)) {                                                     \
            fprintf(stderr, "[CLEANUP] %s:%d: CHECK FAILED: %s\n"          \
                            "  " fmt "\n",                                 \
                    __FILE__, __LINE__, #cond, ##__VA_ARGS__);             \
            goto label;                                                    \
        }                                                                  \
    } while (0)

/* Safe free: free and nullify pointer to prevent double-free */
#define SAFE_FREE(ptr)                                                     \
    do {                                                                   \
        free(ptr);                                                         \
        (ptr) = NULL;                                                      \
    } while (0)

/* Safe close: close file pointer and nullify */
#define SAFE_FCLOSE(fp)                                                    \
    do {                                                                   \
        if ((fp) != NULL) {                                                \
            fclose(fp);                                                    \
            (fp) = NULL;                                                   \
        }                                                                  \
    } while (0)

static int demo_cleanup_pattern(void)
{
    printf("[4] Safe cleanup macros\n");

    char *buf1 = NULL;
    char *buf2 = NULL;
    FILE *fp   = NULL;
    int   ret  = -1;

    /* Allocate resources */
    buf1 = malloc(1024);
    CHECK_OR_GOTO(buf1 != NULL, cleanup, "Failed to allocate buf1");
    printf("  Allocated buf1 at %p\n", (void *)buf1);

    buf2 = malloc(2048);
    CHECK_OR_GOTO(buf2 != NULL, cleanup, "Failed to allocate buf2");
    printf("  Allocated buf2 at %p\n", (void *)buf2);

    /* Try to open a file that probably doesn't exist (to test error path) */
    fp = fopen("/tmp/variadic_macro_test.txt", "w");
    CHECK_OR_GOTO(fp != NULL, cleanup, "Failed to open file");
    fprintf(fp, "Hello from variadic_macro demo!\n");
    printf("  Wrote to /tmp/variadic_macro_test.txt\n");

    /* If we get here, everything succeeded */
    ret = 0;
    printf("  All operations succeeded\n");

cleanup:
    /* Cleanup in reverse order of allocation */
    SAFE_FCLOSE(fp);
    SAFE_FREE(buf2);
    SAFE_FREE(buf1);

    /* Verify pointers are NULL after SAFE_FREE */
    printf("  After cleanup: buf1=%p, buf2=%p, fp=%p\n",
           (void *)buf1, (void *)buf2, (void *)fp);
    printf("  Return code: %d\n\n", ret);

    return ret;
}

/* ========================================================================
 * 5. Bonus: Compile-time format string checking (GCC attribute)
 *
 * While not a macro feature per se, this pairs well with variadic
 * macros to ensure format string correctness.
 * ======================================================================== */

/* A logging function with format checking */
__attribute__((format(printf, 3, 4)))
static void checked_log(const char *file, int line,
                         const char *fmt, ...)
{
    printf("  [CHECKED] %s:%d: ", file, line);
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    printf("\n");
}

/* Macro wrapper that passes file/line automatically */
#define CHECKED_LOG(fmt, ...) \
    checked_log(__FILE__, __LINE__, fmt, ##__VA_ARGS__)

static void demo_format_checking(void)
{
    printf("[5] Format-checked logging\n");
    CHECKED_LOG("User %s logged in from %s (attempt %d)", "bob", "192.168.1.1", 3);
    CHECKED_LOG("Simple message with no args");

    /*
     * Uncommenting this would produce a compile-time warning:
     *   CHECKED_LOG("Wrong type: %d", "not_an_int");
     *   warning: format '%d' expects argument of type 'int',
     *            but argument 4 has type 'char *'
     */
    printf("  (format errors caught at compile time by GCC attribute)\n\n");
}

/* ========================================================================
 * main
 * ======================================================================== */
int main(void)
{
    printf("=== variadic_macro demo ===\n\n");

    demo_basic_variadic();
    demo_log_system();
    demo_counted_args();
    demo_cleanup_pattern();
    demo_format_checking();

    printf("All variadic_macro demos completed.\n");
    return EXIT_SUCCESS;
}
