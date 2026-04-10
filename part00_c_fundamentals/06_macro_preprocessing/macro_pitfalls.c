/*
 * macro_pitfalls.c - Common macro dangers and how to avoid them
 *
 * Demonstrates:
 *   1. Double evaluation bug (MAX with side-effect arguments)
 *   2. Missing parentheses leading to incorrect operator precedence
 *   3. Multi-statement macros without do-while(0)
 *   4. Comparison: macros vs inline functions
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o macro_pitfalls macro_pitfalls.c
 */

#include <stdio.h>
#include <stdlib.h>

/* ========================================================================
 * Pitfall 1: Double evaluation
 *
 * When a macro parameter appears multiple times in the replacement text,
 * an argument with side effects gets evaluated multiple times.
 * ======================================================================== */

/* DANGER: naive MAX macro - evaluates arguments twice */
#define MAX_UNSAFE(a, b) ((a) > (b) ? (a) : (b))

/* SAFE: GCC extension using typeof and statement expressions */
#define MAX_SAFE(a, b) ({      \
    __typeof__(a) _a = (a);    \
    __typeof__(b) _b = (b);    \
    _a > _b ? _a : _b;         \
})

static void demo_double_evaluation(void)
{
    printf("[Pitfall 1] Double evaluation\n");

    /* Test with side-effect arguments: i++ and j++ */
    int i, j, result;

    /* --- Unsafe version --- */
    i = 3; j = 5;
    printf("  Before MAX_UNSAFE: i=%d, j=%d\n", i, j);
    result = MAX_UNSAFE(i++, j++);
    /* Expansion: ((i++) > (j++) ? (i++) : (j++))
     * Step 1: compare i++(3) > j++(5) -> false, now i=4, j=6
     * Step 2: take false branch -> j++(6), now j=7
     * Result: 6, i=4, j=7  (j was incremented TWICE!) */
    printf("  After  MAX_UNSAFE(i++, j++): result=%d, i=%d, j=%d\n",
           result, i, j);
    printf("  BUG: j should be 6 but is %d (incremented twice!)\n\n", j);

    /* --- Safe version with GCC statement expression --- */
    i = 3; j = 5;
    printf("  Before MAX_SAFE:   i=%d, j=%d\n", i, j);
    result = MAX_SAFE(i++, j++);
    /* Each argument evaluated exactly once into _a and _b */
    printf("  After  MAX_SAFE(i++, j++):   result=%d, i=%d, j=%d\n",
           result, i, j);
    printf("  CORRECT: j=%d (incremented exactly once)\n\n", j);
}

/* ========================================================================
 * Pitfall 2: Missing parentheses
 *
 * Without parentheses around parameters and the whole expression,
 * operator precedence can produce wrong results.
 * ======================================================================== */

/* DANGER: no parentheses around parameters */
#define SQUARE_BAD(x)  x * x

/* BETTER: parenthesized parameters, but outer parens missing */
#define SQUARE_MID(x)  (x) * (x)

/* CORRECT: fully parenthesized */
#define SQUARE_GOOD(x) ((x) * (x))

/* DANGER: no parentheses around parameters in a more complex expression */
#define DOUBLE_BAD(x)  x + x

/* CORRECT */
#define DOUBLE_GOOD(x) ((x) + (x))

static void demo_missing_parens(void)
{
    printf("[Pitfall 2] Missing parentheses\n");

    /* SQUARE_BAD(2 + 3) expands to: 2 + 3 * 2 + 3 = 2 + 6 + 3 = 11 */
    printf("  SQUARE_BAD(2 + 3)  = %d  (expected 25, got 11!)\n",
           SQUARE_BAD(2 + 3));

    /* SQUARE_MID(2 + 3) expands to: (2 + 3) * (2 + 3) = 25 */
    printf("  SQUARE_MID(2 + 3)  = %d  (correct for this case)\n",
           SQUARE_MID(2 + 3));

    /* SQUARE_GOOD(2 + 3) expands to: ((2 + 3) * (2 + 3)) = 25 */
    printf("  SQUARE_GOOD(2 + 3) = %d  (always correct)\n\n",
           SQUARE_GOOD(2 + 3));

    /* Show how missing outer parens can cause problems */
    /* 100 / SQUARE_MID(5) expands to: 100 / (5) * (5) = 20 * 5 = 100 */
    /* 100 / SQUARE_GOOD(5) expands to: 100 / ((5) * (5)) = 100 / 25 = 4 */
    printf("  100 / SQUARE_MID(5)  = %d  (expected 4, got 100!)\n",
           100 / SQUARE_MID(5));
    printf("  100 / SQUARE_GOOD(5) = %d  (correct)\n\n",
           100 / SQUARE_GOOD(5));

    /* Another example with DOUBLE */
    /* 3 * DOUBLE_BAD(4) expands to: 3 * 4 + 4 = 12 + 4 = 16 */
    printf("  3 * DOUBLE_BAD(4)  = %d  (expected 24, got 16!)\n",
           3 * DOUBLE_BAD(4));
    printf("  3 * DOUBLE_GOOD(4) = %d  (correct)\n\n",
           3 * DOUBLE_GOOD(4));
}

/* ========================================================================
 * Pitfall 3: Multi-statement macros without do-while(0)
 *
 * A bare brace-wrapped macro breaks if-else chains because the semicolon
 * after the macro invocation terminates the if-body prematurely.
 * ======================================================================== */

/* DANGER: bare braces - semicolon after invocation breaks if-else */
#define LOG_AND_INC_BAD(var, msg) { printf("  [LOG] %s\n", msg); (var)++; }

/* CORRECT: do-while(0) absorbs the trailing semicolon */
#define LOG_AND_INC_GOOD(var, msg) \
    do { printf("  [LOG] %s\n", msg); (var)++; } while (0)

static void demo_multi_statement(void)
{
    printf("[Pitfall 3] Multi-statement macros\n");

    int counter = 0;
    int use_logging = 1;

    /*
     * With the BAD macro, this code:
     *
     *   if (use_logging)
     *       LOG_AND_INC_BAD(counter, "event");
     *   else
     *       printf("no logging\n");
     *
     * Expands to:
     *
     *   if (use_logging)
     *       { printf("[LOG] event\n"); (counter)++; };   <-- ; ends the if
     *   else                                              <-- dangling else!
     *       printf("no logging\n");
     *
     * This causes a compile error with -Werror, or unexpected behavior.
     * We demonstrate the GOOD version here to show it works correctly.
     */

    /* GOOD version works perfectly in if-else */
    if (use_logging)
        LOG_AND_INC_GOOD(counter, "event happened");
    else
        printf("  logging disabled\n");

    printf("  counter after LOG_AND_INC_GOOD = %d (expected 1)\n\n", counter);

    /*
     * Note: We can't demonstrate the compile error from LOG_AND_INC_BAD
     * directly in this file without causing a build failure. To see it:
     *
     *   // Uncomment to see the error:
     *   // if (use_logging)
     *   //     LOG_AND_INC_BAD(counter, "event");
     *   // else
     *   //     printf("no logging\n");
     */
    printf("  (Uncomment code in source to see LOG_AND_INC_BAD compile error)\n\n");
}

/* ========================================================================
 * Pitfall 4: Macros vs inline functions
 *
 * inline functions are almost always better than function-like macros:
 * they have type checking, evaluate arguments once, and are debuggable.
 * ======================================================================== */

/* Macro version */
#define MACRO_MAX(a, b) ((a) > (b) ? (a) : (b))

/* Inline function version */
static inline int inline_max(int a, int b)
{
    return a > b ? a : b;
}

/* Macro version for absolute value */
#define MACRO_ABS(x) ((x) >= 0 ? (x) : -(x))

/* Inline function version */
static inline int inline_abs(int x)
{
    return x >= 0 ? x : -x;
}

static void demo_macro_vs_inline(void)
{
    printf("[Pitfall 4] Macro vs inline function\n");

    /* Both produce the same result for simple cases */
    printf("  MACRO_MAX(10, 20)   = %d\n", MACRO_MAX(10, 20));
    printf("  inline_max(10, 20)  = %d\n", inline_max(10, 20));

    /* But inline functions are type-safe */
    printf("\n  Type safety comparison:\n");
    /* Macro silently works with any type (no checking) */
    printf("  MACRO_MAX(3.14, 2.71)  = %f (no type check)\n",
           MACRO_MAX(3.14, 2.71));
    /* Inline function enforces int type (compiler warns on float->int) */
    printf("  inline_max(3, 2)       = %d (type enforced to int)\n",
           inline_max(3, 2));

    /* Double evaluation difference */
    printf("\n  Double evaluation test:\n");
    int val = 5;
    printf("  val=%d, MACRO_ABS(val--) = %d, val after = %d (BUG: val decremented twice)\n",
           5, MACRO_ABS(val--), val);

    val = 5;
    printf("  val=%d, inline_abs(val--) = %d, val after = %d (correct)\n",
           5, inline_abs(val--), val);

    /* Summary table */
    printf("\n  Summary: When to use macros vs inline functions:\n");
    printf("  +-----------------+---------------------+----------------------+\n");
    printf("  | Feature         | Macro               | inline function      |\n");
    printf("  +-----------------+---------------------+----------------------+\n");
    printf("  | Type safety     | None                | Full                 |\n");
    printf("  | Arg evaluation  | May evaluate >1x    | Exactly once         |\n");
    printf("  | Debugging       | Hard (no symbol)    | Easy (has symbol)    |\n");
    printf("  | Token ops (#/##)| Yes                 | No                   |\n");
    printf("  | Generic types   | Yes (type-agnostic) | No (fixed types)     |\n");
    printf("  +-----------------+---------------------+----------------------+\n\n");
}

/* ========================================================================
 * main
 * ======================================================================== */
int main(void)
{
    printf("=== macro_pitfalls demo ===\n\n");

    demo_double_evaluation();
    demo_missing_parens();
    demo_multi_statement();
    demo_macro_vs_inline();

    printf("All macro_pitfalls demos completed.\n");
    printf("Key takeaway: prefer 'static inline' functions over macros\n");
    printf("              unless you need #, ##, or type-generic behavior.\n");
    return EXIT_SUCCESS;
}
