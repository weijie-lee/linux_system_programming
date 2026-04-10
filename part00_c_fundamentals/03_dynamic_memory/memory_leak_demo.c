/*
 * memory_leak_demo.c  —  Intentionally demonstrates common memory errors
 *                         for educational purposes and valgrind practice.
 *
 * Demonstrates:
 *   1. Memory leak — forgetting to free allocated memory.
 *   2. Use-after-free — accessing memory after it has been freed.
 *   3. Double free — freeing the same pointer twice (commented out, shown only).
 *   4. Uninitialized read — reading malloc'd memory without writing first.
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o memory_leak_demo memory_leak_demo.c
 *
 * Run with valgrind:
 *   valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
 *       ./memory_leak_demo
 *
 * Expected valgrind output:
 *   - "definitely lost" for the leaked block in demo 1
 *   - "Invalid read" for the use-after-free in demo 2
 *   - "Conditional jump depends on uninitialised value" for demo 4
 *
 * NOTE: This program intentionally contains bugs. Do NOT use these patterns
 *       in production code!
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================
 * Demo 1: Memory leak — allocated memory never freed
 * ================================================================ */
static void demo_memory_leak(void)
{
    printf("=== Demo 1: Memory Leak ===\n\n");

    /*
     * BUG: We allocate 100 ints but never free them.
     * Valgrind will report "definitely lost: 400 bytes in 1 blocks".
     */
    int *leaked_array = malloc(100 * sizeof(int));
    if (leaked_array == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    /* Initialize and "use" the memory */
    for (int i = 0; i < 100; i++)
        leaked_array[i] = i;

    printf("  Allocated 100 ints (%zu bytes) at %p\n",
           100 * sizeof(int), (void *)leaked_array);
    printf("  Sum of first 10: ");
    int sum = 0;
    for (int i = 0; i < 10; i++)
        sum += leaked_array[i];
    printf("%d\n", sum);

    /*
     * BUG: function returns WITHOUT calling free(leaked_array).
     * This is a classic memory leak.
     *
     * The correct code would be:
     *   free(leaked_array);
     *   leaked_array = NULL;
     */
    printf("  WARNING: Returning without free()! This is a memory leak.\n\n");

    /* Intentionally NOT freeing leaked_array */
}

/* ================================================================
 * Demo 2: Use-after-free — accessing freed memory
 * ================================================================ */
static void demo_use_after_free(void)
{
    printf("=== Demo 2: Use-After-Free ===\n\n");

    char *name = malloc(32);
    if (name == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    snprintf(name, 32, "Alice");
    printf("  Before free: name = \"%s\" at %p\n", name, (void *)name);

    /* Free the memory */
    free(name);
    printf("  Memory freed.\n");

    /*
     * BUG: Accessing memory after free!
     * The memory may have been reused by another malloc call.
     * Valgrind will report: "Invalid read of size 1".
     *
     * This is undefined behavior. It might:
     *   - Print the old data (memory not yet reused)
     *   - Print garbage (memory reused by allocator metadata)
     *   - Crash (page unmapped)
     */
    printf("  After free (USE-AFTER-FREE BUG): name = \"%s\"\n", name);
    printf("  WARNING: The above read is undefined behavior!\n");

    /*
     * CORRECT practice: set pointer to NULL after free.
     * Then any accidental dereference causes an immediate SIGSEGV
     * instead of silent corruption.
     */
    name = NULL;
    printf("  Set pointer to NULL after free (good practice).\n\n");

    /* NOTE: We do NOT dereference name again since it's NULL */
}

/* ================================================================
 * Demo 3: Double Free — freeing the same pointer twice
 *
 * WARNING: Double free causes heap corruption and may crash the
 * program immediately or lead to exploitable security bugs.
 * This code is COMMENTED OUT to prevent actual crashes.
 * ================================================================ */
static void demo_double_free_explained(void)
{
    printf("=== Demo 3: Double Free (explained, not executed) ===\n\n");

    printf("  The following code would cause a double free:\n\n");
    printf("    int *p = malloc(sizeof(int));\n");
    printf("    *p = 42;\n");
    printf("    free(p);   // First free — correct\n");
    printf("    free(p);   // Second free — UNDEFINED BEHAVIOR!\n\n");

    printf("  What happens:\n");
    printf("    - glibc may detect it and abort: \"double free or corruption\"\n");
    printf("    - Or the allocator's internal data structures get corrupted\n");
    printf("    - Or a future malloc returns the same block twice\n\n");

    printf("  Prevention:\n");
    printf("    free(p);\n");
    printf("    p = NULL;   // free(NULL) is safe — does nothing\n");
    printf("    free(p);    // This is now free(NULL) — harmless\n\n");

    /*
     * Uncomment the following to see the actual double free error.
     * Valgrind will report: "Invalid free() / delete / delete[] / realloc()"
     *
     * int *p = malloc(sizeof(int));
     * if (p == NULL) { perror("malloc"); exit(EXIT_FAILURE); }
     * *p = 42;
     * free(p);
     * free(p);  // CRASH or heap corruption!
     */
}

/* ================================================================
 * Demo 4: Reading uninitialized heap memory
 * ================================================================ */
static void demo_uninitialized_read(void)
{
    printf("=== Demo 4: Uninitialized Memory Read ===\n\n");

    /*
     * malloc does NOT initialize memory (unlike calloc).
     * Reading it before writing is technically undefined behavior
     * and valgrind flags it as an error.
     */
    int *arr = malloc(5 * sizeof(int));
    if (arr == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    printf("  malloc'd 5 ints without initialization.\n");

    /*
     * BUG: Using uninitialized values in a conditional.
     * Valgrind: "Conditional jump or move depends on uninitialised value(s)"
     */
    int found_nonzero = 0;
    for (int i = 0; i < 5; i++) {
        if (arr[i] != 0) {    /* Reading uninitialized memory! */
            found_nonzero = 1;
        }
    }
    printf("  Found non-zero uninitialized value: %s\n",
           found_nonzero ? "yes" : "no");
    printf("  WARNING: The above read of uninitialized memory is a bug!\n");
    printf("  Use calloc() or memset() to initialize.\n\n");

    free(arr);
    arr = NULL;
}

/* ================================================================
 * Demo 5: The "goto cleanup" pattern — the RIGHT way
 *
 * Shows how to correctly manage multiple allocations in one function.
 * ================================================================ */
static int demo_goto_cleanup(void)
{
    printf("=== Demo 5: Correct cleanup with goto ===\n\n");

    int ret = -1;

    /* Allocate multiple resources */
    char *buf1 = malloc(64);
    if (buf1 == NULL) {
        perror("malloc buf1");
        return -1;
    }
    snprintf(buf1, 64, "Buffer One");

    char *buf2 = malloc(128);
    if (buf2 == NULL) {
        perror("malloc buf2");
        goto cleanup_buf1;   /* Free buf1 before returning */
    }
    snprintf(buf2, 128, "Buffer Two");

    char *buf3 = malloc(256);
    if (buf3 == NULL) {
        perror("malloc buf3");
        goto cleanup_buf2;   /* Free buf2 and buf1 before returning */
    }
    snprintf(buf3, 256, "Buffer Three");

    /* === Normal processing === */
    printf("  buf1 = \"%s\"\n", buf1);
    printf("  buf2 = \"%s\"\n", buf2);
    printf("  buf3 = \"%s\"\n", buf3);
    printf("  All resources allocated and used successfully.\n\n");

    ret = 0; /* Success */

    /* Cleanup in reverse order of allocation */
    free(buf3);
cleanup_buf2:
    free(buf2);
cleanup_buf1:
    free(buf1);

    if (ret == 0)
        printf("  All resources properly freed. No leaks.\n\n");

    return ret;
}

/* ================================================================
 * main
 * ================================================================ */
int main(void)
{
    printf("============================================\n");
    printf("  Memory Error Demo (for valgrind practice)\n");
    printf("============================================\n\n");

    printf("Run this program with valgrind to see error reports:\n");
    printf("  valgrind --leak-check=full --show-leak-kinds=all \\\n");
    printf("           --track-origins=yes ./memory_leak_demo\n\n");
    printf("--------------------------------------------\n\n");

    demo_memory_leak();          /* Leak: 400 bytes */
    demo_use_after_free();       /* Invalid read after free */
    demo_double_free_explained();/* Explained only, not executed */
    demo_uninitialized_read();   /* Conditional on uninitialized data */
    demo_goto_cleanup();         /* Correct pattern — no errors */

    printf("============================================\n");
    printf("  Summary of intentional bugs:\n");
    printf("    1. Memory leak: 400 bytes (100 ints) never freed\n");
    printf("    2. Use-after-free: read from freed pointer\n");
    printf("    3. Double free: explained but not executed\n");
    printf("    4. Uninitialized read: conditional on malloc'd data\n");
    printf("============================================\n");

    return 0;
}
