/*
 * debug_demo.c - A program designed for gdb practice
 *
 * This program contains:
 *   - Multiple nested function calls (good for backtrace practice)
 *   - Pointer operations (good for print/examine practice)
 *   - Loops with changing variables (good for watchpoint practice)
 *   - A deliberate bug: off-by-one array access in process_data()
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o debug_demo debug_demo.c
 * Debug: gdb ./debug_demo
 *
 * Suggested gdb exercises:
 *   1. Set breakpoints at main, compute_sum, find_max
 *   2. Step through the code, inspect variables
 *   3. Use 'backtrace' to see the call stack
 *   4. Use 'watch' on the sum variable in compute_sum
 *   5. Find the bug in process_data (off-by-one error)
 *   6. Use 'print *arr@10' to inspect array contents
 *
 * The bug: process_data() accesses arr[size] which is one past the end.
 * This corrupts the 'result' variable on the stack.
 * Use gdb to observe this corruption and understand the root cause.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAY_SIZE 10

/*
 * fill_array - populate an array with computed values
 *
 * Good for: stepping through a loop, watching values change.
 */
static void fill_array(int *arr, int size)
{
    for (int i = 0; i < size; i++) {
        arr[i] = (i + 1) * 10;   /* 10, 20, 30, ..., 100 */
    }
}

/*
 * compute_sum - calculate the sum of array elements
 *
 * Good for: setting a watchpoint on 'sum' to see it accumulate.
 * Try: (gdb) watch sum
 */
static long compute_sum(const int *arr, int size)
{
    long sum = 0;

    for (int i = 0; i < size; i++) {
        sum += arr[i];
    }

    return sum;
}

/*
 * find_max - find the maximum value and its index
 *
 * Good for: inspecting pointer parameters and local variables.
 * Try: (gdb) print *max_val
 *      (gdb) print *max_idx
 */
static void find_max(const int *arr, int size, int *max_val, int *max_idx)
{
    *max_val = arr[0];
    *max_idx = 0;

    for (int i = 1; i < size; i++) {
        if (arr[i] > *max_val) {
            *max_val = arr[i];
            *max_idx = i;
        }
    }
}

/*
 * reverse_array - reverse an array in-place
 *
 * Good for: watching array contents change with:
 *   (gdb) print *arr@size
 */
static void reverse_array(int *arr, int size)
{
    for (int left = 0, right = size - 1; left < right; left++, right--) {
        int temp = arr[left];
        arr[left] = arr[right];
        arr[right] = temp;
    }
}

/*
 * process_data - process array data (CONTAINS A DELIBERATE BUG!)
 *
 * BUG: The loop iterates to i <= size instead of i < size.
 * This causes an off-by-one error: arr[size] reads one element
 * past the end of the array, which is undefined behavior.
 *
 * In practice, this may read garbage from the stack, corrupting
 * the computed result. Use gdb to observe this:
 *
 *   (gdb) break process_data
 *   (gdb) run
 *   (gdb) print size          -> 10
 *   (gdb) watch i
 *   (gdb) continue            -> stop when i changes
 *   (gdb) ... continue until i == 10
 *   (gdb) print arr[10]       -> garbage value (out of bounds!)
 */
static long process_data(const int *arr, int size)
{
    long result = 0;

    /* BUG: should be i < size, not i <= size */
    for (int i = 0; i <= size; i++) {
        result += arr[i] * 2;   /* arr[size] is out of bounds! */
    }

    return result;
}

/*
 * print_array - display array contents
 */
static void print_array(const char *label, const int *arr, int size)
{
    printf("  %s: [", label);
    for (int i = 0; i < size; i++) {
        if (i > 0) printf(", ");
        printf("%d", arr[i]);
    }
    printf("]\n");
}

/*
 * demonstrate_pointers - show various pointer operations
 *
 * Good for gdb practice:
 *   (gdb) print ptr
 *   (gdb) print *ptr
 *   (gdb) print ptr[3]
 *   (gdb) x/10dw arr     (examine 10 decimal words)
 */
static void demonstrate_pointers(int *arr, int size)
{
    printf("\n--- Pointer Demonstration ---\n");

    int *ptr = arr;
    int *end = arr + size;

    printf("  arr starts at: %p\n", (void *)arr);
    printf("  arr ends at:   %p\n", (void *)end);
    printf("  Array spans %ld bytes\n", (long)((char *)end - (char *)arr));

    /* Pointer arithmetic */
    printf("  ptr[0] = %d, ptr[5] = %d\n", ptr[0], ptr[5]);
    printf("  *(ptr+3) = %d\n", *(ptr + 3));

    /* Walk through array with pointer */
    long sum = 0;
    while (ptr < end) {
        sum += *ptr;
        ptr++;
    }
    printf("  Sum via pointer walk: %ld\n", sum);
}

/*
 * create_dynamic_array - allocate and populate a dynamic array
 *
 * Good for gdb practice:
 *   (gdb) print *dyn_arr@count
 *   (gdb) x/5dw dyn_arr      (examine memory)
 */
static int *create_dynamic_array(int count)
{
    int *dyn_arr = malloc((size_t)count * sizeof(int));
    if (!dyn_arr) {
        perror("malloc");
        return NULL;
    }

    for (int i = 0; i < count; i++) {
        dyn_arr[i] = i * i;   /* 0, 1, 4, 9, 16, ... */
    }

    return dyn_arr;
}

int main(void)
{
    printf("=== GDB Debug Practice Program ===\n\n");

    /* Step 1: Create and fill an array */
    int arr[ARRAY_SIZE];
    fill_array(arr, ARRAY_SIZE);
    print_array("Initial array", arr, ARRAY_SIZE);

    /* Step 2: Compute sum */
    long sum = compute_sum(arr, ARRAY_SIZE);
    printf("  Sum: %ld (expected: 550)\n", sum);

    /* Step 3: Find maximum */
    int max_val, max_idx;
    find_max(arr, ARRAY_SIZE, &max_val, &max_idx);
    printf("  Max: %d at index %d (expected: 100 at index 9)\n",
           max_val, max_idx);

    /* Step 4: Reverse the array */
    reverse_array(arr, ARRAY_SIZE);
    print_array("Reversed array", arr, ARRAY_SIZE);

    /* Step 5: Pointer demonstrations */
    demonstrate_pointers(arr, ARRAY_SIZE);

    /* Step 6: Dynamic memory */
    printf("\n--- Dynamic Array ---\n");
    int *dyn = create_dynamic_array(5);
    if (dyn) {
        print_array("Dynamic array (i^2)", dyn, 5);
        free(dyn);
    }

    /* Step 7: The buggy function (off-by-one error) */
    printf("\n--- Buggy Function (process_data) ---\n");

    /* Restore original order for predictable testing */
    fill_array(arr, ARRAY_SIZE);

    long correct_result = compute_sum(arr, ARRAY_SIZE) * 2;
    long buggy_result = process_data(arr, ARRAY_SIZE);

    printf("  Expected result (sum*2): %ld\n", correct_result);
    printf("  Buggy result:            %ld\n", buggy_result);

    if (correct_result != buggy_result) {
        printf("  *** BUG DETECTED! Results don't match! ***\n");
        printf("  Difference: %ld\n", buggy_result - correct_result);
        printf("  Hint: process_data() reads one element past the array.\n");
        printf("  Use gdb to find and fix the off-by-one error.\n");
    } else {
        printf("  (Results match by coincidence - undefined behavior!)\n");
    }

    printf("\n=== Program Complete ===\n");
    printf("Try: gdb ./debug_demo\n");
    printf("     (gdb) break process_data\n");
    printf("     (gdb) run\n");
    printf("     (gdb) print size\n");
    printf("     (gdb) step through the loop to find the bug\n");

    return EXIT_SUCCESS;
}
