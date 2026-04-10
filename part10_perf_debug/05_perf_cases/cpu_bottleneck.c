/*
 * cpu_bottleneck.c - Program with intentional CPU bottlenecks
 *
 * Contains several CPU-intensive patterns for students to profile
 * and identify using perf, strace, and other tools:
 *
 *   1. Bubble sort on large array (O(n^2) vs O(n log n))
 *   2. Busy-wait loop (spinning on a flag instead of sleeping)
 *   3. Redundant computation (recomputing values that could be cached)
 *   4. Poor branch prediction pattern
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o cpu_bottleneck cpu_bottleneck.c -lm
 *
 * Usage:
 *   ./cpu_bottleneck
 *   perf stat ./cpu_bottleneck
 *   perf record -g ./cpu_bottleneck && perf report
 */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------
 * Helper: get time in seconds
 * ------------------------------------------------------------------ */
static double get_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* ------------------------------------------------------------------
 * Bottleneck 1: Bubble sort (O(n^2))
 *
 * A classic inefficient sorting algorithm. For 20000 elements,
 * bubble sort does ~200M comparisons while quicksort does ~300K.
 *
 * perf will show this function dominating the CPU profile.
 * The fix: use qsort() or any O(n log n) algorithm.
 * ------------------------------------------------------------------ */
static void bubble_sort(int *arr, int n)
{
    for (int i = 0; i < n - 1; i++) {
        int swapped = 0;
        for (int j = 0; j < n - 1 - i; j++) {
            if (arr[j] > arr[j + 1]) {
                int tmp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = tmp;
                swapped = 1;
            }
        }
        if (!swapped) break;  /* small optimization, still O(n^2) worst case */
    }
}

static void demo_bubble_sort(void)
{
    printf("--- Bottleneck 1: Bubble Sort (O(n^2)) ---\n");

    int n = 20000;
    int *arr = malloc(n * sizeof(int));
    if (!arr) return;

    /* Fill with reverse-sorted data (worst case for bubble sort) */
    for (int i = 0; i < n; i++) {
        arr[i] = n - i;
    }

    double t1 = get_time();
    bubble_sort(arr, n);
    double t2 = get_time();

    printf("  Sorted %d elements in %.3f seconds\n", n, t2 - t1);
    printf("  Verify: arr[0]=%d, arr[%d]=%d\n", arr[0], n - 1, arr[n - 1]);
    printf("  Fix: use qsort() -> O(n log n)\n\n");

    free(arr);
}

/* ------------------------------------------------------------------
 * Bottleneck 2: Busy-wait loop
 *
 * Spinning on a condition instead of using proper synchronization
 * (sleep, futex, condition variable). Wastes CPU cycles doing nothing.
 *
 * perf will show this as cycles spent in this function with no useful
 * work done. strace will show NO syscalls (no sleep/poll/select).
 * ------------------------------------------------------------------ */
static void busy_wait_demo(void)
{
    printf("--- Bottleneck 2: Busy Wait Loop ---\n");

    volatile int counter = 0;
    int target = 50000000;

    double t1 = get_time();

    /* BUG: Spinning in a tight loop.
     * In a real program, this might be:
     *   while (!ready) { }  // waiting for another thread
     * Fix: use pthread_cond_wait(), sem_wait(), or usleep() */
    while (counter < target) {
        counter++;
        /* This loop burns CPU doing essentially nothing useful.
         * The fix depends on context:
         *   - Waiting for I/O: use poll/epoll/io_uring
         *   - Waiting for thread: use condition variable
         *   - Timed wait: use nanosleep/usleep */
    }

    double t2 = get_time();
    printf("  Busy-waited %d iterations in %.3f seconds\n", target, t2 - t1);
    printf("  Fix: use sleep/cond_wait/poll instead of spinning\n\n");
}

/* ------------------------------------------------------------------
 * Bottleneck 3: Redundant computation
 *
 * Recomputing expensive values in a loop instead of caching them.
 * Common in real code when computing hash values, string operations,
 * or complex mathematical expressions repeatedly.
 * ------------------------------------------------------------------ */

/* Intentionally slow function that could be memoized */
static double expensive_calc(int x)
{
    double result = 0.0;
    for (int i = 0; i < 100; i++) {
        result += sin((double)x + i * 0.01) * cos((double)x - i * 0.01);
    }
    return result;
}

static void demo_redundant_computation(void)
{
    printf("--- Bottleneck 3: Redundant Computation ---\n");

    int n = 1000;
    double total = 0.0;

    double t1 = get_time();

    /* BUG: The inner value only depends on (i % 50), but we
     * recompute it for every pair of (i, j). With n=1000 and
     * 50 unique values, we compute 1000*1000 = 1M calls instead
     * of caching 50 values.
     *
     * Fix: precompute expensive_calc for all unique inputs. */
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            /* This is computed 1M times, but only 50 unique inputs exist */
            total += expensive_calc(i % 50) + (double)j * 0.001;
        }
    }

    double t2 = get_time();
    printf("  Computed in %.3f seconds (total=%.2f)\n", t2 - t1, total);

    /* Now the fixed version */
    total = 0.0;
    t1 = get_time();

    /* Cache the expensive computation */
    double cache[50];
    for (int i = 0; i < 50; i++) {
        cache[i] = expensive_calc(i);
    }

    for (int i = 0; i < n; i++) {
        for (int j = 0; j < n; j++) {
            total += cache[i % 50] + (double)j * 0.001;
        }
    }

    t2 = get_time();
    printf("  Fixed version: %.3f seconds (total=%.2f)\n", t2 - t1, total);
    printf("  Fix: cache/memoize repeated expensive computations\n\n");
}

/* ------------------------------------------------------------------
 * Bottleneck 4: Branch prediction unfriendly code
 *
 * Random branching patterns that defeat the CPU's branch predictor,
 * causing pipeline stalls.
 * ------------------------------------------------------------------ */
static void demo_branch_misprediction(void)
{
    printf("--- Bottleneck 4: Branch Prediction ---\n");

    int n = 10000000;
    int *data = malloc(n * sizeof(int));
    if (!data) return;

    /* Fill with random data */
    srand(42);
    for (int i = 0; i < n; i++) {
        data[i] = rand() % 256;
    }

    long sum = 0;
    double t1, t2;

    /* Unsorted: random branch pattern, high misprediction rate */
    t1 = get_time();
    for (int i = 0; i < n; i++) {
        if (data[i] >= 128) {  /* ~50% true: worst case for predictor */
            sum += data[i];
        }
    }
    t2 = get_time();
    printf("  Unsorted data: %.3f seconds (sum=%ld)\n", t2 - t1, sum);

    /* Sort the data first */
    /* Using a simple approach: qsort would be better but we need
     * a comparison function. Just use the already-sorted property. */
    for (int i = 0; i < n - 1; i++) {
        for (int j = i + 1; j < n && j < i + 10; j++) {
            if (data[j] < data[i]) {
                int tmp = data[i];
                data[i] = data[j];
                data[j] = tmp;
            }
        }
    }
    /* Actually sort properly with qsort for a fair comparison */
    int cmp_int(const void *a, const void *b) {
        return (*(const int *)a - *(const int *)b);
    }
    qsort(data, n, sizeof(int), cmp_int);

    /* Sorted: predictable branch pattern, low misprediction rate */
    sum = 0;
    t1 = get_time();
    for (int i = 0; i < n; i++) {
        if (data[i] >= 128) {  /* first half all false, second half all true */
            sum += data[i];
        }
    }
    t2 = get_time();
    printf("  Sorted data:   %.3f seconds (sum=%ld)\n", t2 - t1, sum);

    printf("  Check with: perf stat -e branch-misses ./cpu_bottleneck\n\n");

    free(data);
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== CPU Bottleneck Cases ===\n");
    printf("Profile with: perf stat ./cpu_bottleneck\n");
    printf("              perf record -g ./cpu_bottleneck && perf report\n\n");

    demo_bubble_sort();
    busy_wait_demo();
    demo_redundant_computation();
    demo_branch_misprediction();

    printf("=== Summary ===\n");
    printf("Bottleneck 1: O(n^2) algorithm     -> Use O(n log n)\n");
    printf("Bottleneck 2: Busy wait            -> Use proper synchronization\n");
    printf("Bottleneck 3: Redundant computation -> Cache/memoize\n");
    printf("Bottleneck 4: Branch misprediction  -> Sort data or use branchless\n");

    return EXIT_SUCCESS;
}
