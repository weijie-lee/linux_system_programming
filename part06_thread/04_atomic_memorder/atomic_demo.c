/*
 * atomic_demo.c - Atomic operations vs non-atomic: race condition demonstration
 *
 * Demonstrates:
 *   1. Multiple threads incrementing a plain int (race condition, wrong result)
 *   2. Multiple threads incrementing an atomic_int (correct result)
 *   3. Using CAS (compare-and-swap) for a lock-free increment
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o atomic_demo atomic_demo.c
 *   # On some platforms: add -latomic
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
#include <time.h>

#define NUM_THREADS     4
#define ITERATIONS      1000000

/* ---------------------------------------------------------------------------
 * Shared counters
 * ---------------------------------------------------------------------------*/
static volatile long g_plain_counter = 0;  /* plain int, no protection */
static atomic_long   g_atomic_counter = 0; /* C11 atomic */
static atomic_long   g_cas_counter = 0;    /* incremented via CAS loop */

/*
 * get_elapsed_ns - Calculate elapsed nanoseconds between two timespecs
 */
static long long get_elapsed_ns(struct timespec *start, struct timespec *end)
{
    return (long long)(end->tv_sec - start->tv_sec) * 1000000000LL
         + (long long)(end->tv_nsec - start->tv_nsec);
}

/* ---------------------------------------------------------------------------
 * Worker 1: Plain (non-atomic) increment - has race condition
 * ---------------------------------------------------------------------------*/
static void *worker_plain(void *arg)
{
    (void)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        /*
         * This is a read-modify-write that is NOT atomic:
         *   1. Load g_plain_counter into register
         *   2. Add 1
         *   3. Store back
         * Another thread can interleave between any of these steps.
         */
        g_plain_counter++;
    }
    return NULL;
}

/* ---------------------------------------------------------------------------
 * Worker 2: atomic_fetch_add - correct and efficient
 * ---------------------------------------------------------------------------*/
static void *worker_atomic(void *arg)
{
    (void)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        /*
         * atomic_fetch_add performs a single indivisible operation.
         * On x86, this typically compiles to: lock xadd [mem], reg
         * Default memory order is memory_order_seq_cst.
         */
        atomic_fetch_add(&g_atomic_counter, 1);
    }
    return NULL;
}

/* ---------------------------------------------------------------------------
 * Worker 3: CAS loop - manual lock-free increment
 * ---------------------------------------------------------------------------*/
static void *worker_cas(void *arg)
{
    (void)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        /*
         * CAS loop pattern:
         *   1. Load current value
         *   2. Compute desired new value
         *   3. Attempt CAS: if current value hasn't changed, swap succeeds
         *   4. If it changed (another thread modified it), retry
         *
         * atomic_compare_exchange_weak may spuriously fail even if the
         * value matches, but is more efficient in a loop on some
         * architectures (e.g., ARM LL/SC instructions).
         */
        long expected = atomic_load(&g_cas_counter);
        while (!atomic_compare_exchange_weak(&g_cas_counter,
                                              &expected,
                                              expected + 1)) {
            /*
             * CAS failed: 'expected' was updated to the current value.
             * The while loop retries with the new expected value.
             */
        }
    }
    return NULL;
}

/*
 * run_test - Run a benchmark for a specific increment method
 */
static void run_test(const char *name,
                     void *(*worker)(void *),
                     void *counter_ptr,
                     int is_atomic)
{
    pthread_t threads[NUM_THREADS];
    struct timespec start, end;
    int ret;

    /* Reset counter */
    if (is_atomic) {
        /* For atomic counters, use atomic_store */
        atomic_store((atomic_long *)counter_ptr, 0);
    } else {
        *(volatile long *)counter_ptr = 0;
    }

    clock_gettime(CLOCK_MONOTONIC, &start);

    /* Create threads */
    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_create(&threads[i], NULL, worker, NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Join threads */
    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_join(threads[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join: %s\n", strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);

    /* Read final value */
    long final_val;
    if (is_atomic) {
        final_val = atomic_load((atomic_long *)counter_ptr);
    } else {
        final_val = *(volatile long *)counter_ptr;
    }

    long expected = (long)NUM_THREADS * ITERATIONS;
    long long elapsed_ms = get_elapsed_ns(&start, &end) / 1000000LL;

    printf("  %-24s %6lld ms  result=%ld  expected=%ld  [%s]\n",
           name, elapsed_ms,
           final_val, expected,
           final_val == expected ? "CORRECT" : "WRONG");
}

int main(void)
{
    printf("=== Atomic Operations Demo ===\n");
    printf("Threads: %d, Iterations per thread: %d\n", NUM_THREADS, ITERATIONS);
    printf("Expected final value: %ld\n\n", (long)NUM_THREADS * ITERATIONS);

    /* Test 1: Plain increment (racy) */
    run_test("Plain (racy):",
             worker_plain, (void *)&g_plain_counter, 0);

    /* Test 2: atomic_fetch_add (correct) */
    run_test("atomic_fetch_add:",
             worker_atomic, (void *)&g_atomic_counter, 1);

    /* Test 3: CAS loop (correct, manual) */
    run_test("CAS loop:",
             worker_cas, (void *)&g_cas_counter, 1);

    printf("\nNotes:\n");
    printf("- 'Plain' shows lost updates due to read-modify-write races.\n");
    printf("- 'atomic_fetch_add' uses hardware atomic instructions (e.g., lock xadd).\n");
    printf("- 'CAS loop' achieves the same via compare-and-swap retry.\n");
    printf("- CAS loop may be slower under high contention due to retries.\n");
    printf("- Both atomic methods produce the correct result every time.\n");

    return 0;
}
