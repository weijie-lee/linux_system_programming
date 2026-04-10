/*
 * main.c - Multi-file compilation demo: uses math_utils functions
 *
 * Demonstrates:
 *   - Including a project header ("math_utils.h")
 *   - Calling functions defined in another translation unit
 *   - Multi-file compilation and linking process
 *
 * Build (step by step):
 *   gcc -Wall -Wextra -std=c11 -O0 -g -c math_utils.c -o math_utils.o
 *   gcc -Wall -Wextra -std=c11 -O0 -g -c main.c -o main.o
 *   gcc main.o math_utils.o -o main
 *
 * Build (one command):
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o main main.c math_utils.c
 *
 * Examine symbols before and after linking:
 *   nm main.o          # 'U add', 'U multiply' (undefined)
 *   nm math_utils.o    # 'T add', 'T multiply' (defined in .text)
 *   nm main            # both resolved with addresses
 */

#include <stdio.h>
#include <stdlib.h>
#include "math_utils.h"

int main(void)
{
    printf("=== Multi-file compilation demo ===\n\n");

    int a = 12, b = 8;

    printf("Calling functions from math_utils:\n");
    printf("  add(%d, %d)      = %d\n", a, b, add(a, b));
    printf("  multiply(%d, %d) = %d\n", a, b, multiply(a, b));

    /* More test cases */
    printf("\nAdditional tests:\n");
    printf("  add(0, 0)        = %d\n", add(0, 0));
    printf("  add(-5, 5)       = %d\n", add(-5, 5));
    printf("  multiply(0, 100) = %d\n", multiply(0, 100));
    printf("  multiply(-3, 7)  = %d\n", multiply(-3, 7));

    /* Show that we can use results in expressions */
    int sum = add(a, b);
    int product = multiply(a, b);
    printf("\nUsing results in expressions:\n");
    printf("  sum + product     = %d + %d = %d\n", sum, product, sum + product);
    printf("  add(multiply(2,3), multiply(4,5)) = add(%d, %d) = %d\n",
           multiply(2, 3), multiply(4, 5),
           add(multiply(2, 3), multiply(4, 5)));

    printf("\n--- Symbol analysis hints ---\n");
    printf("Run these commands to explore the compilation process:\n");
    printf("  gcc -E main.c | wc -l              # preprocessed lines\n");
    printf("  gcc -S main.c && cat main.s         # assembly output\n");
    printf("  gcc -c main.c && nm main.o          # symbols in object file\n");
    printf("  nm main                             # symbols in executable\n");
    printf("  ldd main                            # shared library deps\n");
    printf("  readelf -h main                     # ELF header\n");

    return EXIT_SUCCESS;
}
