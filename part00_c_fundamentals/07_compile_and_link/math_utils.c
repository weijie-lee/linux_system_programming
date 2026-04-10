/*
 * math_utils.c - Implementation of math utility functions
 *
 * This file provides the definitions (implementations) for the functions
 * declared in math_utils.h. It will be compiled into a separate .o file
 * and linked with main.o to form the final executable.
 *
 * Build (as a standalone object file):
 *   gcc -Wall -Wextra -std=c11 -O0 -g -c math_utils.c -o math_utils.o
 *
 * Examine symbols:
 *   nm math_utils.o
 *   # Expected: T add, T multiply (both globally visible in .text)
 */

#include "math_utils.h"

/*
 * add - Compute the sum of two integers.
 */
int add(int a, int b)
{
    return a + b;
}

/*
 * multiply - Compute the product of two integers.
 */
int multiply(int a, int b)
{
    return a * b;
}
