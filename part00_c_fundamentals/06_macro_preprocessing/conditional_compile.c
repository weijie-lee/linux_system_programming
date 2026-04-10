/*
 * conditional_compile.c - Conditional compilation techniques
 *
 * Demonstrates:
 *   1. #ifdef DEBUG for debug/release builds
 *   2. Platform-specific code (#if defined(__linux__) etc.)
 *   3. Feature toggles with custom macros
 *   4. Include guards pattern
 *   5. Compile-time assertions with _Static_assert (C11)
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o conditional_compile conditional_compile.c
 *
 * Build with DEBUG enabled:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -DDEBUG -o conditional_compile conditional_compile.c
 *
 * Build with feature flags:
 *   gcc -DDEBUG -DFEATURE_LOGGING -DFEATURE_METRICS -o conditional_compile conditional_compile.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>

/* ========================================================================
 * 1. DEBUG conditional compilation
 *
 * The classic pattern: use -DDEBUG on the command line to enable
 * debug output without changing source code.
 * ======================================================================== */

#ifdef DEBUG
    #define DEBUG_PRINT(fmt, ...)                                           \
        fprintf(stderr, "[DEBUG] %s:%d:%s(): " fmt "\n",                    \
                __FILE__, __LINE__, __func__, ##__VA_ARGS__)
    #define DEBUG_LEVEL 1
#else
    #define DEBUG_PRINT(fmt, ...) ((void)0)  /* compiles to nothing */
    #define DEBUG_LEVEL 0
#endif

/* Assert macro that only exists in debug builds */
#ifdef DEBUG
    #define DEBUG_ASSERT(cond)                                             \
        do {                                                               \
            if (!(cond)) {                                                 \
                fprintf(stderr, "ASSERTION FAILED: %s\n"                   \
                        "  File: %s, Line: %d, Func: %s\n",               \
                        #cond, __FILE__, __LINE__, __func__);              \
                abort();                                                   \
            }                                                              \
        } while (0)
#else
    #define DEBUG_ASSERT(cond) ((void)0)
#endif

static void demo_debug_mode(void)
{
    printf("[1] DEBUG conditional compilation\n");
    printf("  DEBUG_LEVEL = %d\n", DEBUG_LEVEL);

#ifdef DEBUG
    printf("  DEBUG is ENABLED (compiled with -DDEBUG)\n");
#else
    printf("  DEBUG is DISABLED (compile with -DDEBUG to enable)\n");
#endif

    int x = 42;
    DEBUG_PRINT("variable x = %d", x);
    DEBUG_ASSERT(x > 0);

    printf("  DEBUG_PRINT and DEBUG_ASSERT called (no-op if DEBUG off)\n\n");
}

/* ========================================================================
 * 2. Platform-specific code
 *
 * Use predefined compiler/OS macros to write portable code that
 * adapts to different platforms at compile time.
 * ======================================================================== */

static const char *get_platform_name(void)
{
#if defined(__linux__)
    return "Linux";
#elif defined(_WIN32) || defined(_WIN64)
    return "Windows";
#elif defined(__APPLE__) && defined(__MACH__)
    return "macOS";
#elif defined(__FreeBSD__)
    return "FreeBSD";
#elif defined(__unix__)
    return "Unix (generic)";
#else
    return "Unknown";
#endif
}

static const char *get_compiler_name(void)
{
#if defined(__clang__)
    return "Clang";
#elif defined(__GNUC__)
    return "GCC";
#elif defined(_MSC_VER)
    return "MSVC";
#else
    return "Unknown compiler";
#endif
}

static const char *get_arch_name(void)
{
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86 (32-bit)";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "ARM64 (AArch64)";
#elif defined(__arm__) || defined(_M_ARM)
    return "ARM (32-bit)";
#elif defined(__riscv)
    return "RISC-V";
#else
    return "Unknown architecture";
#endif
}

static void demo_platform_detection(void)
{
    printf("[2] Platform-specific code\n");
    printf("  Platform:     %s\n", get_platform_name());
    printf("  Compiler:     %s\n", get_compiler_name());
    printf("  Architecture: %s\n", get_arch_name());
    printf("  sizeof(void*) = %zu bytes (%zu-bit pointers)\n",
           sizeof(void *), sizeof(void *) * 8);

#ifdef __STDC_VERSION__
    printf("  C standard:   ");
    #if __STDC_VERSION__ >= 202311L
        printf("C23");
    #elif __STDC_VERSION__ >= 201710L
        printf("C17");
    #elif __STDC_VERSION__ >= 201112L
        printf("C11");
    #elif __STDC_VERSION__ >= 199901L
        printf("C99");
    #else
        printf("C89/C90");
    #endif
    printf(" (__STDC_VERSION__ = %ldL)\n", __STDC_VERSION__);
#endif
    printf("\n");
}

/* ========================================================================
 * 3. Feature toggles
 *
 * Use custom macros to enable/disable features independently.
 * This is common in large projects (like the Linux kernel's Kconfig).
 * ======================================================================== */

/* Default feature configuration (can be overridden via -D flags) */
#ifndef FEATURE_LOGGING
    /* #define FEATURE_LOGGING */  /* disabled by default */
#endif

#ifndef FEATURE_METRICS
    /* #define FEATURE_METRICS */  /* disabled by default */
#endif

/* Always-on features */
#define FEATURE_CORE    1

#ifdef FEATURE_LOGGING
static void logging_init(void)
{
    printf("    [logging] Logging subsystem initialized\n");
}
#endif

#ifdef FEATURE_METRICS
static void metrics_init(void)
{
    printf("    [metrics] Metrics collection initialized\n");
}
#endif

static void demo_feature_toggles(void)
{
    printf("[3] Feature toggles\n");
    printf("  Feature status:\n");

#if FEATURE_CORE
    printf("    FEATURE_CORE     = ON  (always enabled)\n");
#endif

#ifdef FEATURE_LOGGING
    printf("    FEATURE_LOGGING  = ON\n");
    logging_init();
#else
    printf("    FEATURE_LOGGING  = OFF (use -DFEATURE_LOGGING to enable)\n");
#endif

#ifdef FEATURE_METRICS
    printf("    FEATURE_METRICS  = ON\n");
    metrics_init();
#else
    printf("    FEATURE_METRICS  = OFF (use -DFEATURE_METRICS to enable)\n");
#endif

    printf("\n");
}

/* ========================================================================
 * 4. Include guard pattern
 *
 * Shown here as documentation - normally this lives in header files.
 * Two approaches: traditional #ifndef and the non-standard #pragma once.
 * ======================================================================== */

/*
 * Traditional include guard:
 *
 *   #ifndef MY_MODULE_H
 *   #define MY_MODULE_H
 *
 *   // declarations here...
 *
 *   #endif // MY_MODULE_H
 *
 * Modern alternative (widely supported but non-standard):
 *
 *   #pragma once
 *
 *   // declarations here...
 */

/* Simulated include guard demo using a macro */
#ifndef DEMO_CONFIG_DEFINED
#define DEMO_CONFIG_DEFINED

struct demo_config {
    int  max_connections;
    int  timeout_ms;
    char name[64];
};

#endif /* DEMO_CONFIG_DEFINED */

/* Second "include" of the same guard - this block is skipped */
#ifndef DEMO_CONFIG_DEFINED
#error "This should never trigger - include guard working correctly"
#endif

static void demo_include_guards(void)
{
    printf("[4] Include guards\n");
    printf("  DEMO_CONFIG_DEFINED is set: include guard works\n");
    printf("  sizeof(struct demo_config) = %zu\n", sizeof(struct demo_config));
    printf("  (Second #ifndef block was correctly skipped)\n\n");
}

/* ========================================================================
 * 5. Compile-time assertions (_Static_assert, C11)
 *
 * _Static_assert checks conditions at compile time. If the condition
 * is false, compilation fails with the specified error message.
 * This is invaluable for catching configuration errors early.
 * ======================================================================== */

/* Verify fundamental type assumptions */
_Static_assert(sizeof(int) >= 4,
               "int must be at least 32 bits");

_Static_assert(sizeof(void *) == 4 || sizeof(void *) == 8,
               "pointer size must be 32 or 64 bits");

_Static_assert(CHAR_BIT == 8,
               "byte must be 8 bits");

_Static_assert(sizeof(int64_t) == 8,
               "int64_t must be exactly 8 bytes");

/* Verify struct layout assumptions */
struct packet_header {
    uint8_t  version;
    uint8_t  type;
    uint16_t length;
    uint32_t sequence;
};
_Static_assert(sizeof(struct packet_header) == 8,
               "packet_header must be exactly 8 bytes for network protocol");

/* Verify enum range fits in expected type */
enum error_code {
    ERR_NONE       = 0,
    ERR_NOMEM      = 1,
    ERR_IO         = 2,
    ERR_INVALID    = 3,
    ERR_MAX        = 255
};
_Static_assert(ERR_MAX <= UINT8_MAX,
               "error_code must fit in a uint8_t");

/* Verify configuration values */
#define MAX_BUFFER_SIZE 65536
#define MIN_BUFFER_SIZE 64
_Static_assert(MAX_BUFFER_SIZE > MIN_BUFFER_SIZE,
               "MAX_BUFFER_SIZE must be greater than MIN_BUFFER_SIZE");
_Static_assert((MAX_BUFFER_SIZE & (MAX_BUFFER_SIZE - 1)) == 0,
               "MAX_BUFFER_SIZE must be a power of 2");

static void demo_static_assert(void)
{
    printf("[5] Compile-time assertions (_Static_assert)\n");
    printf("  All _Static_assert checks passed at compile time!\n");
    printf("  Verified:\n");
    printf("    - sizeof(int) >= 4:              %zu bytes\n", sizeof(int));
    printf("    - sizeof(void*) is 4 or 8:       %zu bytes\n", sizeof(void *));
    printf("    - CHAR_BIT == 8:                 %d bits\n", CHAR_BIT);
    printf("    - sizeof(int64_t) == 8:          %zu bytes\n", sizeof(int64_t));
    printf("    - sizeof(packet_header) == 8:    %zu bytes\n",
           sizeof(struct packet_header));
    printf("    - ERR_MAX <= 255:                %d\n", ERR_MAX);
    printf("    - MAX_BUFFER_SIZE is power of 2: %d\n", MAX_BUFFER_SIZE);

    /* _Static_assert inside a function (C11 allows this) */
    _Static_assert(sizeof(struct demo_config) > 0,
                   "demo_config must have non-zero size");
    printf("    - demo_config size > 0:          %zu bytes\n\n",
           sizeof(struct demo_config));
}

/* ========================================================================
 * main
 * ======================================================================== */
int main(void)
{
    printf("=== conditional_compile demo ===\n\n");

    demo_debug_mode();
    demo_platform_detection();
    demo_feature_toggles();
    demo_include_guards();
    demo_static_assert();

    printf("All conditional_compile demos completed.\n");
    printf("Try recompiling with: gcc -DDEBUG -DFEATURE_LOGGING -DFEATURE_METRICS ...\n");
    return EXIT_SUCCESS;
}
