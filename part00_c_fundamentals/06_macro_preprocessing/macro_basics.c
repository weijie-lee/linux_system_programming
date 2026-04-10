/*
 * macro_basics.c - Fundamental macro techniques in C
 *
 * Demonstrates:
 *   - Object-like macros (constants)
 *   - Function-like macros with proper parenthesization
 *   - Stringification (#) and the two-level macro trick
 *   - Token pasting (##)
 *   - Predefined macros (__FILE__, __LINE__, __func__, __DATE__, etc.)
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o macro_basics macro_basics.c
 *
 * Preprocessor exploration:
 *   gcc -E macro_basics.c | tail -80      # see expanded output
 *   gcc -E -dM macro_basics.c | head -30  # list all defined macros
 */

#include <stdio.h>
#include <stdlib.h>

/* ========================================================================
 * 1. Object-like macros: simple text substitution for constants
 * ======================================================================== */
#define BUFFER_SIZE     1024
#define PI              3.14159265358979323846
#define PROJECT_NAME    "MacroDemo"
#define VERSION_MAJOR   2
#define VERSION_MINOR   1
#define VERSION_PATCH   0

/* ========================================================================
 * 2. Function-like macros: note the parenthesization rules
 *    - Every parameter reference is parenthesized: (x)
 *    - The entire expression is parenthesized: ((x) * (x))
 * ======================================================================== */
#define SQUARE(x)       ((x) * (x))
#define MAX(a, b)       ((a) > (b) ? (a) : (b))
#define MIN(a, b)       ((a) < (b) ? (a) : (b))
#define ABS(x)          ((x) >= 0 ? (x) : -(x))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/* Multi-statement macro wrapped in do-while(0) for safety in if-else */
#define SWAP(a, b, T)   do { T _tmp = (a); (a) = (b); (b) = _tmp; } while (0)

/* Array element count - works for true arrays, not pointers */
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

/* ========================================================================
 * 3. Stringification (#) - converts macro argument to a string literal
 * ======================================================================== */
#define STRINGIFY(x)    #x
#define TOSTRING(x)     STRINGIFY(x)    /* two-level trick for macro expansion */

/* Useful for printing variable name and value together */
#define PRINT_INT(var)  printf("  %-20s = %d\n", #var, (var))
#define PRINT_DBL(var)  printf("  %-20s = %.6f\n", #var, (var))
#define PRINT_STR(var)  printf("  %-20s = \"%s\"\n", #var, (var))

/* ========================================================================
 * 4. Token pasting (##) - concatenates two tokens into one
 * ======================================================================== */
#define MAKE_GETTER(type, field)                                 \
    static inline type get_##field(const struct config *c) {     \
        return c->field;                                         \
    }

struct config {
    int     width;
    int     height;
    double  scale;
};

/* Generate getter functions: get_width(), get_height(), get_scale() */
MAKE_GETTER(int, width)
MAKE_GETTER(int, height)
MAKE_GETTER(double, scale)

/* Another token pasting example: prefixed enum values */
#define STATUS_ENUM(name) STATUS_##name

/* ========================================================================
 * 5. Predefined macros
 * ======================================================================== */
static void show_predefined_macros(void)
{
    printf("[5] Predefined macros:\n");
    printf("  __FILE__          = %s\n", __FILE__);
    printf("  __LINE__          = %d\n", __LINE__);
    printf("  __func__          = %s\n", __func__);
    printf("  __DATE__          = %s\n", __DATE__);
    printf("  __TIME__          = %s\n", __TIME__);
    printf("  __STDC__          = %d\n", __STDC__);
#ifdef __STDC_VERSION__
    printf("  __STDC_VERSION__  = %ldL\n", __STDC_VERSION__);
#endif
#ifdef __GNUC__
    printf("  __GNUC__          = %d\n", __GNUC__);
    printf("  __GNUC_MINOR__    = %d\n", __GNUC_MINOR__);
#endif
    printf("\n");
}

/* ========================================================================
 * main
 * ======================================================================== */
int main(void)
{
    printf("=== macro_basics demo ===\n\n");

    /* --- Object-like macros --- */
    printf("[1] Object-like macros:\n");
    PRINT_INT(BUFFER_SIZE);
    PRINT_DBL(PI);
    PRINT_STR(PROJECT_NAME);
    printf("  Version: %d.%d.%d\n\n", VERSION_MAJOR, VERSION_MINOR, VERSION_PATCH);

    /* --- Function-like macros --- */
    printf("[2] Function-like macros:\n");
    int a = 7, b = 3;
    PRINT_INT(SQUARE(a));
    PRINT_INT(MAX(a, b));
    PRINT_INT(MIN(a, b));
    PRINT_INT(ABS(-42));
    PRINT_INT(CLAMP(15, 0, 10));

    /* SWAP demo */
    printf("  Before swap: a=%d, b=%d\n", a, b);
    SWAP(a, b, int);
    printf("  After  swap: a=%d, b=%d\n", a, b);

    /* ARRAY_SIZE demo */
    int nums[] = {10, 20, 30, 40, 50};
    printf("  ARRAY_SIZE(nums)  = %zu\n\n", ARRAY_SIZE(nums));

    /* --- Stringification --- */
    printf("[3] Stringification (#):\n");
    printf("  STRINGIFY(hello)       = %s\n", STRINGIFY(hello));
    printf("  STRINGIFY(3 + 4)       = %s\n", STRINGIFY(3 + 4));

    /* Two-level macro trick: TOSTRING expands macro, then stringifies */
    printf("  STRINGIFY(VERSION_MAJOR) = %s   (macro name, NOT value)\n",
           STRINGIFY(VERSION_MAJOR));
    printf("  TOSTRING(VERSION_MAJOR)  = %s      (macro VALUE as string)\n",
           TOSTRING(VERSION_MAJOR));

    /* Build version string at compile time */
    #define VERSION_STRING TOSTRING(VERSION_MAJOR) "." \
                           TOSTRING(VERSION_MINOR) "." \
                           TOSTRING(VERSION_PATCH)
    printf("  VERSION_STRING           = %s\n\n", VERSION_STRING);

    /* --- Token pasting --- */
    printf("[4] Token pasting (##):\n");
    struct config cfg = { .width = 1920, .height = 1080, .scale = 1.5 };
    printf("  get_width(&cfg)  = %d\n", get_width(&cfg));
    printf("  get_height(&cfg) = %d\n", get_height(&cfg));
    printf("  get_scale(&cfg)  = %.1f\n", get_scale(&cfg));

    /* Prefixed enum demo */
    enum { STATUS_ENUM(OK) = 0, STATUS_ENUM(ERROR) = 1, STATUS_ENUM(BUSY) = 2 };
    printf("  STATUS_OK    = %d\n", STATUS_OK);
    printf("  STATUS_ERROR = %d\n", STATUS_ERROR);
    printf("  STATUS_BUSY  = %d\n\n", STATUS_BUSY);

    /* --- Predefined macros --- */
    show_predefined_macros();

    printf("All macro_basics demos passed.\n");
    return EXIT_SUCCESS;
}
