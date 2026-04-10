/*
 * stack_vs_heap.c - Demonstrate differences between stack and heap memory
 *
 * This program covers:
 *   1. Allocation speed comparison (stack vs heap benchmark)
 *   2. Stack frame structure (recursive function showing stack growth)
 *   3. Heap allocation patterns (sequential malloc addresses)
 *   4. Danger of returning stack-local addresses (with safe alternative)
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o stack_vs_heap stack_vs_heap.c
 * Usage:   ./stack_vs_heap
 *
 * IMPORTANT: Compiled with -O0 to prevent the compiler from optimizing away
 *            stack allocations and benchmark loops.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>

/* Number of iterations for allocation speed benchmark */
#define BENCH_ITERATIONS  1000000
#define ALLOC_SIZE        256

/* Maximum recursion depth for stack growth demo */
#define MAX_RECURSION_DEPTH 20

/* Number of heap allocations to observe patterns */
#define HEAP_ALLOC_COUNT 10

/* ============================================================
 * Utility: high-resolution timer using clock_gettime
 * ============================================================ */
static double get_time_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        return 0.0;
    }
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static void print_separator(const char *title)
{
    printf("\n");
    printf("═══════════════════════════════════════════════════════════\n");
    printf("  %s\n", title);
    printf("═══════════════════════════════════════════════════════════\n");
}

/* ============================================================
 * Demo 1: Allocation Speed Comparison
 *
 * Stack allocation = just moving RSP (sub rsp, N)
 * Heap allocation  = malloc() → ptmalloc2 algorithm + possible brk()/mmap()
 * ============================================================ */

/*
 * Use volatile to prevent the compiler from optimizing away the
 * stack array. The asm volatile("" ...) acts as a compiler barrier
 * ensuring the memory is actually touched.
 */
static void benchmark_stack_allocation(void)
{
    double start = get_time_ns();

    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        volatile char buf[ALLOC_SIZE];
        buf[0] = (char)i;          /* touch the memory */
        buf[ALLOC_SIZE - 1] = (char)i;
        /* Compiler barrier: prevent dead-store elimination */
        __asm__ volatile("" ::: "memory");
    }

    double end = get_time_ns();
    double per_op = (end - start) / BENCH_ITERATIONS;

    printf("  Stack allocation (%d bytes x %d iterations):\n",
           ALLOC_SIZE, BENCH_ITERATIONS);
    printf("    Total:  %.2f ms\n", (end - start) / 1e6);
    printf("    Per-op: %.1f ns\n", per_op);
}

static void benchmark_heap_allocation(void)
{
    double start = get_time_ns();

    for (int i = 0; i < BENCH_ITERATIONS; i++) {
        char *buf = malloc(ALLOC_SIZE);
        if (buf == NULL) {
            perror("malloc in benchmark");
            return;
        }
        buf[0] = (char)i;          /* touch the memory */
        buf[ALLOC_SIZE - 1] = (char)i;
        free(buf);
    }

    double end = get_time_ns();
    double per_op = (end - start) / BENCH_ITERATIONS;

    printf("  Heap allocation (%d bytes x %d iterations):\n",
           ALLOC_SIZE, BENCH_ITERATIONS);
    printf("    Total:  %.2f ms\n", (end - start) / 1e6);
    printf("    Per-op: %.1f ns\n", per_op);
}

/* ============================================================
 * Demo 2: Stack Growth Observation via Recursion
 *
 * Each recursive call creates a new stack frame. By printing
 * the address of a local variable at each level, we can see
 * the stack growing downward (toward lower addresses).
 * ============================================================ */
static void show_stack_growth(int depth, uintptr_t prev_frame_addr)
{
    /* A local variable to mark this stack frame's position */
    volatile int frame_marker = depth;
    (void)frame_marker;

    uintptr_t current = (uintptr_t)&frame_marker;
    long diff = 0;

    if (prev_frame_addr != 0) {
        diff = (long)current - (long)prev_frame_addr;
    }

    printf("  Depth %2d: frame_marker @ %p", depth, (void *)&frame_marker);
    if (prev_frame_addr != 0) {
        printf("  (delta: %+ld bytes)", diff);
    }
    printf("\n");

    if (depth < MAX_RECURSION_DEPTH) {
        show_stack_growth(depth + 1, current);
    }
}

/* ============================================================
 * Demo 3: Heap Allocation Patterns
 *
 * Shows how malloc() allocates memory:
 * - Sequential small allocations tend to be adjacent
 * - Each chunk has metadata overhead (typically 16 bytes on x86-64)
 * - Large allocations may jump to a different region (mmap)
 * ============================================================ */
static void show_heap_patterns(void)
{
    void *ptrs[HEAP_ALLOC_COUNT];

    printf("  --- Small allocations (64 bytes each) ---\n");
    printf("  %-6s  %-18s  %s\n", "INDEX", "ADDRESS", "GAP FROM PREV");
    printf("  ────── ────────────────── ──────────────────\n");

    for (int i = 0; i < HEAP_ALLOC_COUNT; i++) {
        ptrs[i] = malloc(64);
        if (ptrs[i] == NULL) {
            perror("malloc in heap_patterns");
            /* free previously allocated */
            for (int j = 0; j < i; j++) {
                free(ptrs[j]);
            }
            return;
        }
        if (i == 0) {
            printf("  [%2d]   %p  (first)\n", i, ptrs[i]);
        } else {
            long gap = (long)((uintptr_t)ptrs[i] - (uintptr_t)ptrs[i - 1]);
            printf("  [%2d]   %p  (%+ld bytes = 64 data + %ld overhead)\n",
                   i, ptrs[i], gap, gap - 64);
        }
    }

    /* Free all small allocations */
    for (int i = 0; i < HEAP_ALLOC_COUNT; i++) {
        free(ptrs[i]);
    }

    printf("\n  --- Mixed size allocations ---\n");
    printf("  %-12s  %-18s  %s\n", "SIZE", "ADDRESS", "NOTE");
    printf("  ──────────── ────────────────── ──────────────────\n");

    size_t sizes[] = {16, 128, 1024, 4096, 64 * 1024, 256 * 1024};
    int nsizes = (int)(sizeof(sizes) / sizeof(sizes[0]));
    void *mixed[6];

    for (int i = 0; i < nsizes; i++) {
        mixed[i] = malloc(sizes[i]);
        if (mixed[i] == NULL) {
            perror("malloc mixed");
            for (int j = 0; j < i; j++) {
                free(mixed[j]);
            }
            return;
        }
        const char *note = "";
        if (sizes[i] >= 128 * 1024) {
            note = "<-- likely mmap'd (>= MMAP_THRESHOLD)";
        }
        printf("  %-12zu  %p  %s\n", sizes[i], mixed[i], note);
    }

    for (int i = 0; i < nsizes; i++) {
        free(mixed[i]);
    }
}

/* ============================================================
 * Demo 4: Danger of Returning Stack Addresses
 *
 * This section demonstrates WHY returning a pointer to a local
 * variable is dangerous (undefined behavior).
 * ============================================================ */

/*
 * BAD: Returns pointer to a local variable.
 *
 * The compiler should warn: "function returns address of local variable"
 * We use a wrapper to suppress this specific warning for demonstration.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreturn-local-addr"
static int *bad_return_stack_address(void)
{
    int local_value = 42;
    printf("  [bad_func]  local_value = %d, address = %p\n",
           local_value, (void *)&local_value);
    return &local_value;   /* DANGER: local_value dies when function returns */
}
#pragma GCC diagnostic pop

/* A "clobber" function that overwrites the same stack region */
static void clobber_stack(void)
{
    /*
     * This array will likely overlap with where local_value used to be,
     * overwriting the old stack frame data.
     */
    volatile char junk[128];
    memset((void *)junk, 0xCC, sizeof(junk));
    __asm__ volatile("" ::: "memory");
}

/* GOOD: Return heap-allocated data (caller must free) */
static int *good_return_heap_address(int value)
{
    int *heap_ptr = malloc(sizeof(int));
    if (heap_ptr == NULL) {
        perror("malloc");
        return NULL;
    }
    *heap_ptr = value;
    printf("  [good_func] heap_ptr = %d, address = %p\n",
           *heap_ptr, (void *)heap_ptr);
    return heap_ptr;  /* Safe: heap memory persists after return */
}

/* ALTERNATIVE GOOD: Caller provides buffer */
static void good_output_param(int *out, int value)
{
    if (out != NULL) {
        *out = value;
        printf("  [out_param] *out = %d, address = %p\n",
               *out, (void *)out);
    }
}

static void demo_return_stack_danger(void)
{
    printf("  --- Demonstrating the danger of returning stack addresses ---\n\n");

    /* BAD way */
    printf("  [1] Calling bad_return_stack_address()...\n");
    int *dangling = bad_return_stack_address();
    printf("  [2] Immediately after return: *dangling = %d "
           "(may still be 42 by luck)\n",
           *dangling);

    /* Now call another function to overwrite the old stack frame */
    printf("  [3] Calling clobber_stack() to overwrite old stack frame...\n");
    clobber_stack();

    printf("  [4] After clobber: *dangling = %d "
           "(likely garbage now!)\n", *dangling);
    printf("       Address %p now contains stale/overwritten data.\n\n",
           (void *)dangling);

    /* GOOD way #1: return heap pointer */
    printf("  --- Safe alternative #1: return heap-allocated data ---\n");
    int *safe_ptr = good_return_heap_address(42);
    if (safe_ptr != NULL) {
        clobber_stack();  /* This doesn't affect heap */
        printf("  After clobber_stack(): *safe_ptr = %d (still valid!)\n\n",
               *safe_ptr);
        free(safe_ptr);
    }

    /* GOOD way #2: output parameter */
    printf("  --- Safe alternative #2: caller provides buffer ---\n");
    int result;
    good_output_param(&result, 42);
    printf("  result = %d (stored in caller's stack frame, still valid)\n",
           result);
}

/* ============================================================
 * Demo 5: Stack Size Limit
 *
 * Show the configured stack size limit and estimate how many
 * frames of a given size fit before overflow.
 * ============================================================ */
static void show_stack_limit_info(void)
{
    /* Read stack limit from /proc/self/limits */
    FILE *fp = fopen("/proc/self/limits", "r");
    if (fp == NULL) {
        fprintf(stderr, "  Warning: Cannot open /proc/self/limits: %s\n",
                strerror(errno));
        return;
    }

    char line[512];
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (strstr(line, "Max stack size") != NULL) {
            printf("  %s", line);
            break;
        }
    }
    fclose(fp);

    /* Estimate: with a 4KB local buffer per frame */
    size_t frame_size = 4096 + 64;  /* buffer + overhead (return addr, rbp, etc.) */
    size_t stack_size = 8 * 1024 * 1024;  /* default 8MB */
    printf("  Estimated max recursion depth with %zu-byte frames: ~%zu\n",
           frame_size, stack_size / frame_size);
    printf("  (Actual limit depends on existing stack usage and alignment)\n");
}

/* ============================================================
 * Main
 * ============================================================ */
int main(void)
{
    printf("╔═══════════════════════════════════════════════════════════╗\n");
    printf("║     Stack vs Heap: Comprehensive Comparison              ║\n");
    printf("╚═══════════════════════════════════════════════════════════╝\n");

    /* Demo 1: Speed benchmark */
    print_separator("Demo 1: Allocation Speed Benchmark");
    printf("  (Lower is better. Stack only moves RSP; heap calls malloc.)\n\n");
    benchmark_stack_allocation();
    printf("\n");
    benchmark_heap_allocation();
    printf("\n  Observation: Stack allocation is typically 5-50x faster\n"
           "  because it only adjusts the stack pointer register (RSP),\n"
           "  while malloc() involves free-list search, metadata management,\n"
           "  and potential system calls (brk/mmap).\n");

    /* Demo 2: Stack growth direction */
    print_separator("Demo 2: Stack Growth Direction (Recursive Descent)");
    printf("  Each level shows the address of a local variable.\n"
           "  Negative delta = stack grows toward LOWER addresses.\n\n");
    show_stack_growth(0, 0);
    printf("\n  Observation: On x86-64 Linux, the stack grows DOWNWARD.\n"
           "  Each frame is ~32-64 bytes apart in this simple function.\n");

    /* Demo 3: Heap patterns */
    print_separator("Demo 3: Heap Allocation Patterns");
    show_heap_patterns();
    printf("\n  Observation:\n"
           "  - Small sequential allocations are roughly contiguous.\n"
           "  - Gap between allocations = requested size + malloc overhead.\n"
           "  - Very large allocations (>= 128KB default) use mmap(),\n"
           "    placing them in the memory-mapped region, not the brk heap.\n");

    /* Demo 4: Returning stack addresses */
    print_separator("Demo 4: Danger of Returning Stack Addresses");
    demo_return_stack_danger();

    /* Demo 5: Stack limit info */
    print_separator("Demo 5: Stack Size Limit");
    show_stack_limit_info();

    /* Summary table */
    print_separator("Summary: Stack vs Heap");
    printf("  ┌──────────────────┬────────────────────┬──────────────────────┐\n");
    printf("  │ Property         │ Stack              │ Heap                 │\n");
    printf("  ├──────────────────┼────────────────────┼──────────────────────┤\n");
    printf("  │ Allocation       │ Move RSP (~1 ns)   │ malloc (~50-500 ns)  │\n");
    printf("  │ Deallocation     │ Automatic (return) │ Manual (free)        │\n");
    printf("  │ Growth direction │ High → Low  (↓)    │ Low → High  (↑)     │\n");
    printf("  │ Size limit       │ Fixed (~8 MB)      │ Virtual mem limit    │\n");
    printf("  │ Fragmentation    │ None               │ Possible             │\n");
    printf("  │ Thread safety    │ Each thread has own│ Shared, needs locks  │\n");
    printf("  │ Access speed     │ Hot cache (TOS)    │ May be cache-cold    │\n");
    printf("  │ Lifetime         │ Function scope     │ Until free()         │\n");
    printf("  │ Overflow risk    │ Stack overflow     │ OOM / fragmentation  │\n");
    printf("  └──────────────────┴────────────────────┴──────────────────────┘\n");

    printf("\n");
    return EXIT_SUCCESS;
}
