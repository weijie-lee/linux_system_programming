/*
 * pointer_arithmetic.c - Demonstrate pointer arithmetic fundamentals
 *
 * Shows how pointer arithmetic works with different types, including:
 *   - Step size depends on pointed-to type (sizeof)
 *   - Pointer increment/decrement through arrays
 *   - Pointer subtraction yields element count, not byte count
 *   - Comparison between char*, int*, double* step sizes
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o pointer_arithmetic pointer_arithmetic.c
 * Usage:   ./pointer_arithmetic
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ---------- helpers ---------- */

static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/* ---------- demo functions ---------- */

/*
 * Demo 1: Show that pointer +1 advances by sizeof(*p) bytes,
 *         not by 1 byte.
 */
static void demo_step_sizes(void)
{
    print_separator("Step Sizes for Different Pointer Types");

    char    c_arr[4] = {'A', 'B', 'C', 'D'};
    int     i_arr[4] = {10, 20, 30, 40};
    double  d_arr[4] = {1.1, 2.2, 3.3, 4.4};

    char   *cp = c_arr;
    int    *ip = i_arr;
    double *dp = d_arr;

    printf("Type       sizeof  ptr         ptr+1       diff(bytes)\n");
    printf("-------    ------  ----------  ----------  -----------\n");

    printf("char       %zu       %p  %p  %tu\n",
           sizeof(char),
           (void *)cp, (void *)(cp + 1),
           (char *)(cp + 1) - (char *)cp);

    printf("int        %zu       %p  %p  %tu\n",
           sizeof(int),
           (void *)ip, (void *)(ip + 1),
           (char *)(ip + 1) - (char *)ip);

    printf("double     %zu       %p  %p  %tu\n",
           sizeof(double),
           (void *)dp, (void *)(dp + 1),
           (char *)(dp + 1) - (char *)dp);

    printf("\nKey insight: ptr+1 advances by sizeof(*ptr) bytes.\n");
    printf("  char*  +1 = +%zu byte(s)\n", sizeof(char));
    printf("  int*   +1 = +%zu byte(s)\n", sizeof(int));
    printf("  double*+1 = +%zu byte(s)\n", sizeof(double));
}

/*
 * Demo 2: Walk through an array using pointer increment,
 *         showing the address at each step.
 */
static void demo_array_traversal(void)
{
    print_separator("Array Traversal via Pointer Increment");

    int arr[] = {10, 20, 30, 40, 50};
    size_t len = sizeof(arr) / sizeof(arr[0]);

    printf("Array base address: %p\n", (void *)arr);
    printf("Array length: %zu elements, %zu bytes total\n\n",
           len, sizeof(arr));

    /* Method 1: index-based */
    printf("--- Index-based access ---\n");
    for (size_t i = 0; i < len; i++) {
        printf("  arr[%zu] at %p = %d\n", i, (void *)&arr[i], arr[i]);
    }

    /* Method 2: pointer-based */
    printf("\n--- Pointer-based access ---\n");
    int *p = arr;
    for (size_t i = 0; i < len; i++, p++) {
        printf("  *p     at %p = %d   (p == arr + %zu)\n",
               (void *)p, *p, i);
    }

    /* Method 3: pointer range [begin, end) */
    printf("\n--- Pointer range [begin, end) ---\n");
    int *begin = arr;
    int *end   = arr + len;   /* one past the last element */
    for (int *cur = begin; cur != end; cur++) {
        printf("  *cur   at %p = %d\n", (void *)cur, *cur);
    }
}

/*
 * Demo 3: Pointer subtraction gives element count,
 *         not byte distance.
 */
static void demo_pointer_subtraction(void)
{
    print_separator("Pointer Subtraction");

    int arr[] = {100, 200, 300, 400, 500};
    int *p1 = &arr[1];
    int *p2 = &arr[4];

    printf("arr[1] at %p, value = %d\n", (void *)p1, *p1);
    printf("arr[4] at %p, value = %d\n", (void *)p2, *p2);
    printf("\n");

    ptrdiff_t elem_diff = p2 - p1;
    ptrdiff_t byte_diff = (char *)p2 - (char *)p1;

    printf("p2 - p1 = %td (element count)\n", elem_diff);
    printf("(char*)p2 - (char*)p1 = %td (byte distance)\n", byte_diff);
    printf("Relationship: byte_diff == elem_diff * sizeof(int)\n");
    printf("              %td == %td * %zu = %td  ✓\n",
           byte_diff, elem_diff, sizeof(int),
           elem_diff * (ptrdiff_t)sizeof(int));
}

/*
 * Demo 4: Demonstrate pre/post increment with pointer dereference.
 *         Shows the precedence of * and ++ operators.
 */
static void demo_increment_patterns(void)
{
    print_separator("Dereference + Increment Patterns");

    int arr[] = {10, 20, 30, 40, 50};
    int *p;

    printf("Array: {10, 20, 30, 40, 50}\n\n");

    /* *p++   : dereference p, THEN advance p */
    p = arr;
    printf("Expression: *p++\n");
    printf("  Before: p -> arr[0], *p = %d\n", *p);
    int val1 = *p++;
    printf("  Result: val = %d, now p -> arr[%td]\n\n", val1, p - arr);

    /* *++p   : advance p, THEN dereference */
    p = arr;
    printf("Expression: *++p\n");
    printf("  Before: p -> arr[0], *p = %d\n", *p);
    int val2 = *++p;
    printf("  Result: val = %d, now p -> arr[%td]\n\n", val2, p - arr);

    /* (*p)++ : dereference, increment THE VALUE (not the pointer) */
    int temp_arr[] = {10, 20, 30, 40, 50};
    p = temp_arr;
    printf("Expression: (*p)++\n");
    printf("  Before: p -> arr[0], *p = %d\n", *p);
    int val3 = (*p)++;
    printf("  Result: val = %d, *p now = %d, p still -> arr[%td]\n\n",
           val3, *p, p - temp_arr);

    printf("Summary:\n");
    printf("  *p++   : read *p, then p = p + 1    (most common in loops)\n");
    printf("  *++p   : p = p + 1, then read *p\n");
    printf("  (*p)++ : read *p, then (*p) = (*p) + 1\n");
}

/*
 * Demo 5: Use pointer arithmetic to implement a simple memcpy-like
 *         function, illustrating byte-level access via char*.
 */
static void my_memcpy(void *dst, const void *src, size_t n)
{
    char       *d = (char *)dst;
    const char *s = (const char *)src;
    while (n-- > 0) {
        *d++ = *s++;
    }
}

static void demo_byte_level_access(void)
{
    print_separator("Byte-Level Access via char*");

    int original[] = {(int)0xDEADBEEFu, (int)0xCAFEBABEu};
    int copy[2] = {0, 0};

    printf("Before copy:\n");
    printf("  original[0] = 0x%X\n", (unsigned)original[0]);
    printf("  original[1] = 0x%X\n", (unsigned)original[1]);
    printf("  copy[0]     = 0x%X\n", (unsigned)copy[0]);
    printf("  copy[1]     = 0x%X\n", (unsigned)copy[1]);

    my_memcpy(copy, original, sizeof(original));

    printf("\nAfter my_memcpy (byte-by-byte via char*):\n");
    printf("  copy[0] = 0x%X\n", (unsigned)copy[0]);
    printf("  copy[1] = 0x%X\n", (unsigned)copy[1]);

    /* Show the individual bytes */
    printf("\nByte-level view of original[0] = 0xDEADBEEF:\n");
    unsigned char *bp = (unsigned char *)&original[0];
    for (size_t i = 0; i < sizeof(int); i++) {
        printf("  byte[%zu] at %p = 0x%02X\n", i, (void *)bp, *bp);
        bp++;
    }
    printf("(This reveals the system's byte order / endianness)\n");
}

/* ---------- main ---------- */

int main(void)
{
    printf("=== Pointer Arithmetic Demonstrations ===\n");
    printf("System info: sizeof(char)=%zu, sizeof(int)=%zu, "
           "sizeof(double)=%zu, sizeof(void*)=%zu\n",
           sizeof(char), sizeof(int), sizeof(double), sizeof(void *));

    demo_step_sizes();
    demo_array_traversal();
    demo_pointer_subtraction();
    demo_increment_patterns();
    demo_byte_level_access();

    printf("\n=== All demos completed ===\n");
    return 0;
}
