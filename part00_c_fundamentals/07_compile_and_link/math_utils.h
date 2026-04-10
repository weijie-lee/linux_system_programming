/*
 * math_utils.h - Header file for math utility functions
 *
 * Demonstrates:
 *   - Include guard (traditional #ifndef pattern)
 *   - Function declarations (prototypes)
 *   - Separation of interface from implementation
 *
 * Usage:
 *   #include "math_utils.h"
 */

#ifndef MATH_UTILS_H
#define MATH_UTILS_H

/*
 * add - Compute the sum of two integers.
 *
 * @a: first operand
 * @b: second operand
 *
 * Returns: a + b
 */
int add(int a, int b);

/*
 * multiply - Compute the product of two integers.
 *
 * @a: first operand
 * @b: second operand
 *
 * Returns: a * b
 */
int multiply(int a, int b);

#endif /* MATH_UTILS_H */
