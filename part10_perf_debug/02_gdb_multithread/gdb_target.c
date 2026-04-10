/*
 * gdb_target.c - Multi-threaded program with a race condition
 *
 * This program has a deliberate race condition on a shared counter.
 * Multiple threads increment the counter without proper synchronization,
 * leading to a final count that is less than expected.
 *
 * It is designed as a gdb debugging exercise:
 *   1. Use 'info threads' to see all threads
 *   2. Use 'watch g_shared_counter' to catch the race
 *   3. Use 'thread apply all bt' to see thread states
 *   4. Use 'set scheduler-locking on' to control execution
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o gdb_target gdb_target.c -lpthread
 *
 * Usage:
 *   ./gdb_target           # Run directly to see incorrect result
 *   gdb ./gdb_target       # Debug to find the race condition
 */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NUM_THREADS      4
#define INCREMENTS_PER_THREAD 100000

/* ------------------------------------------------------------------
 * Shared state (the race condition is here)
 * ------------------------------------------------------------------ */

/* BUG: This counter is accessed by multiple threads without a lock.
 * The read-modify-write (counter++) is NOT atomic, causing lost updates. */
static int g_shared_counter = 0;

/* A mutex that SHOULD be used but is intentionally NOT used in
 * the buggy version. Students should identify this as the fix. */
static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

/* Per-thread data for tracking individual contributions */
struct thread_data {
    int     thread_id;
    int     local_count;
    int     use_lock;      /* 0 = buggy (no lock), 1 = fixed (with lock) */
};

/* ------------------------------------------------------------------
 * Thread worker: increment the shared counter
 * ------------------------------------------------------------------ */
static void *thread_worker(void *arg)
{
    struct thread_data *td = (struct thread_data *)arg;

    printf("Thread %d (TID=%lu) starting, %d increments, lock=%s\n",
           td->thread_id, (unsigned long)pthread_self(),
           INCREMENTS_PER_THREAD,
           td->use_lock ? "yes" : "NO (buggy!)");

    for (int i = 0; i < INCREMENTS_PER_THREAD; i++) {
        if (td->use_lock) {
            /* Fixed version: protect with mutex */
            pthread_mutex_lock(&g_mutex);
            g_shared_counter++;
            pthread_mutex_unlock(&g_mutex);
        } else {
            /* BUGGY version: race condition!
             *
             * The operation g_shared_counter++ compiles to:
             *   1. LOAD g_shared_counter into register
             *   2. ADD 1 to register
             *   3. STORE register back to g_shared_counter
             *
             * If two threads execute step 1 simultaneously, they
             * read the same value, both add 1, and both write back
             * the same result. One increment is lost.
             *
             * GDB exercise: set a watchpoint on g_shared_counter
             * and use scheduler-locking to step threads individually
             * to observe the race.
             */
            g_shared_counter++;
        }

        td->local_count++;

        /* Occasional yield to increase chance of interleaving
         * (makes the race condition more visible) */
        if (i % 10000 == 0) {
            sched_yield();
        }
    }

    printf("Thread %d finished. Local count: %d\n",
           td->thread_id, td->local_count);

    return NULL;
}

/* ------------------------------------------------------------------
 * Run the test with or without locking
 * ------------------------------------------------------------------ */
static int run_test(int use_lock)
{
    pthread_t threads[NUM_THREADS];
    struct thread_data td[NUM_THREADS];

    /* Reset shared counter */
    g_shared_counter = 0;

    printf("\n--- Running with %d threads, lock=%s ---\n",
           NUM_THREADS, use_lock ? "YES" : "NO");

    int expected = NUM_THREADS * INCREMENTS_PER_THREAD;
    printf("Expected final count: %d\n\n", expected);

    /* Create threads */
    for (int i = 0; i < NUM_THREADS; i++) {
        td[i].thread_id  = i;
        td[i].local_count = 0;
        td[i].use_lock   = use_lock;

        int ret = pthread_create(&threads[i], NULL, thread_worker, &td[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(ret));
            return -1;
        }
    }

    /* Wait for all threads to finish */
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
    }

    /* Check result */
    printf("\nFinal counter value: %d\n", g_shared_counter);
    printf("Expected value:      %d\n", expected);

    int lost = expected - g_shared_counter;
    if (lost > 0) {
        printf("*** LOST %d increments! (%.2f%% loss) ***\n",
               lost, (double)lost / expected * 100.0);
        printf("*** This is the race condition! ***\n");
    } else {
        printf("Counter is correct. No race condition detected.\n");
    }

    /* Verify sum of local counts */
    int total_local = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        total_local += td[i].local_count;
    }
    printf("Sum of local counts: %d (should always be %d)\n",
           total_local, expected);

    return lost;
}

/* ------------------------------------------------------------------
 * A second bug: use-after-free for gdb practice
 * ------------------------------------------------------------------ */
static void *thread_use_after_free(void *arg)
{
    (void)arg;

    /* Allocate and free a buffer */
    char *buf = malloc(128);
    if (!buf) return NULL;

    strcpy(buf, "This is a test buffer for gdb");
    printf("Thread allocated buffer at %p: \"%s\"\n", (void *)buf, buf);

    /* Free the buffer */
    free(buf);

    /* BUG: Use after free!
     * In a real program this might not crash immediately (the memory
     * may still be mapped), but it is undefined behavior.
     * GDB's address sanitizer or valgrind can catch this. */
    printf("Thread reading freed buffer at %p: \"%.10s...\" (UB!)\n",
           (void *)buf, buf);

    return NULL;
}

static void demo_use_after_free(void)
{
    printf("\n--- Use-After-Free Demo (for gdb/valgrind) ---\n");
    printf("Compile with -fsanitize=address to detect this automatically.\n\n");

    pthread_t t;
    pthread_create(&t, NULL, thread_use_after_free, NULL);
    pthread_join(t, NULL);
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    int use_lock = 0;

    if (argc > 1 && strcmp(argv[1], "--fix") == 0) {
        use_lock = 1;
    }

    printf("=== Multi-Thread Race Condition Demo ===\n");
    printf("Usage: %s [--fix]\n", argv[0]);
    printf("  Without --fix: demonstrates the race condition (buggy)\n");
    printf("  With --fix:    uses mutex to fix the race condition\n");

    /* Run the test */
    int lost = run_test(use_lock);

    /* If buggy mode, also run the fixed version for comparison */
    if (!use_lock && lost > 0) {
        printf("\n--- Now running the FIXED version for comparison ---\n");
        run_test(1);
    }

    /* Demo use-after-free bug */
    demo_use_after_free();

    printf("\n=== GDB Debugging Tips ===\n");
    printf("  gdb ./gdb_target\n");
    printf("  (gdb) break thread_worker\n");
    printf("  (gdb) run\n");
    printf("  (gdb) info threads\n");
    printf("  (gdb) watch g_shared_counter\n");
    printf("  (gdb) set scheduler-locking on\n");
    printf("  (gdb) thread 2\n");
    printf("  (gdb) step\n");
    printf("  (gdb) thread apply all bt\n");

    return EXIT_SUCCESS;
}
