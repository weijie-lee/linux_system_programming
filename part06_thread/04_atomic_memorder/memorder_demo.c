/*
 * memorder_demo.c - Memory ordering demonstration
 *
 * Demonstrates:
 *   1. The "flag + data" pattern: one thread writes data then sets a flag,
 *      another thread waits for the flag then reads data.
 *   2. Why acquire/release ordering is needed for correctness.
 *   3. The difference between relaxed and seq_cst orderings.
 *   4. A practical message-passing example with memory ordering.
 *
 * On x86, the TSO (Total Store Order) memory model makes some reorderings
 * impossible, so bugs may not manifest. On ARM/POWER, relaxed ordering
 * bugs are more likely to appear.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o memorder_demo memorder_demo.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
#include <unistd.h>

#define TEST_ITERATIONS 1000000

/* =========================================================================
 * Example 1: Flag + Data pattern with acquire/release
 *
 * Producer writes data, then sets flag (release).
 * Consumer spins on flag (acquire), then reads data.
 * =========================================================================*/

/* Shared variables for the flag+data test */
static int          g_data_acqrel = 0;
static atomic_int   g_flag_acqrel = 0;
static int          g_success_acqrel = 0;
static int          g_failure_acqrel = 0;

static void *producer_acqrel(void *arg)
{
    (void)arg;
    for (int i = 0; i < TEST_ITERATIONS; i++) {
        /* Write data first */
        g_data_acqrel = 42 + (i % 100);

        /*
         * Release store on the flag.
         *
         * memory_order_release guarantees that all preceding memory writes
         * (including g_data_acqrel = 42 + ...) are visible to any thread
         * that does an acquire load of this flag and sees the value 1.
         */
        atomic_store_explicit(&g_flag_acqrel, 1, memory_order_release);

        /* Wait for consumer to process */
        while (atomic_load_explicit(&g_flag_acqrel, memory_order_acquire) != 0) {
            /* spin */
        }
    }
    return NULL;
}

static void *consumer_acqrel(void *arg)
{
    (void)arg;
    for (int i = 0; i < TEST_ITERATIONS; i++) {
        /*
         * Acquire load on the flag.
         *
         * memory_order_acquire guarantees that all subsequent memory reads
         * (including reading g_data_acqrel) will see the values written
         * by the producer before its release store.
         */
        while (atomic_load_explicit(&g_flag_acqrel, memory_order_acquire) != 1) {
            /* spin */
        }

        /* Read data - guaranteed to see the value written before the flag */
        int data = g_data_acqrel;
        int expected = 42 + (i % 100);

        if (data == expected) {
            g_success_acqrel++;
        } else {
            g_failure_acqrel++;
        }

        /* Reset flag to let producer continue */
        atomic_store_explicit(&g_flag_acqrel, 0, memory_order_release);
    }
    return NULL;
}

/* =========================================================================
 * Example 2: Relaxed ordering (for independent counters)
 *
 * When we only care about atomicity, not ordering relative to other
 * variables, relaxed is sufficient and cheapest.
 * =========================================================================*/

static atomic_long g_relaxed_counter = 0;

#define RELAX_THREADS    4
#define RELAX_ITERS      1000000

static void *worker_relaxed(void *arg)
{
    (void)arg;
    for (int i = 0; i < RELAX_ITERS; i++) {
        /*
         * memory_order_relaxed: only guarantees atomicity.
         * No ordering guarantees with respect to other memory operations.
         * This is fine for a simple counter where we just need the final
         * sum to be correct and don't care about ordering relative to
         * other variables.
         *
         * On x86, this typically compiles to: lock xadd [mem], reg
         * (same as seq_cst because x86 is strongly ordered for RMW ops).
         * On ARM, this generates lighter instructions (no barriers).
         */
        atomic_fetch_add_explicit(&g_relaxed_counter, 1,
                                  memory_order_relaxed);
    }
    return NULL;
}

/* =========================================================================
 * Example 3: Sequential consistency (seq_cst) - strongest guarantee
 *
 * All threads agree on a single total order of all seq_cst operations.
 * This is the default for all atomic operations if you don't specify
 * an explicit memory order.
 * =========================================================================*/

/* The classic "Dekker's algorithm" test for seq_cst */
static atomic_int g_x_seqcst = 0;
static atomic_int g_y_seqcst = 0;
static int g_r1 = 0;
static int g_r2 = 0;
static int g_both_zero_count = 0;

/*
 * Under seq_cst, it should be IMPOSSIBLE for both r1==0 and r2==0 after:
 *   Thread A: x=1, r1=y
 *   Thread B: y=1, r2=x
 *
 * At least one of them must see the other's write.
 * Under relaxed ordering, both seeing 0 is possible (reordering).
 */
static void *seqcst_thread_a(void *arg)
{
    (void)arg;
    for (int i = 0; i < TEST_ITERATIONS; i++) {
        /* Reset */
        while (atomic_load(&g_x_seqcst) != 0 || atomic_load(&g_y_seqcst) != 0) {
            /* spin until reset */
        }

        atomic_store_explicit(&g_x_seqcst, 1, memory_order_seq_cst);
        g_r1 = atomic_load_explicit(&g_y_seqcst, memory_order_seq_cst);

        /* Wait for thread B to also read */
        while (atomic_load(&g_y_seqcst) == 0 && g_r1 == 0) {
            /* spin - give thread B time to write y */
        }
        g_r1 = atomic_load_explicit(&g_y_seqcst, memory_order_seq_cst);
    }
    return NULL;
}

static void *seqcst_thread_b(void *arg)
{
    (void)arg;
    for (int i = 0; i < TEST_ITERATIONS; i++) {
        /* Wait for thread A to set x */
        while (atomic_load(&g_x_seqcst) == 0) {
            /* spin */
        }

        atomic_store_explicit(&g_y_seqcst, 1, memory_order_seq_cst);
        g_r2 = atomic_load_explicit(&g_x_seqcst, memory_order_seq_cst);

        /* Check result */
        if (g_r1 == 0 && g_r2 == 0) {
            g_both_zero_count++;
        }

        /* Reset for next iteration */
        atomic_store(&g_x_seqcst, 0);
        atomic_store(&g_y_seqcst, 0);
    }
    return NULL;
}

/* =========================================================================
 * Example 4: Practical message passing with acquire/release
 *
 * A producer publishes a message (multi-field struct), signaling readiness
 * with a flag. The consumer safely reads the entire message.
 * =========================================================================*/

typedef struct {
    int  type;
    int  payload;
    char text[32];
} message_t;

static message_t  g_message;
static atomic_int g_msg_ready = 0;

static void *msg_producer(void *arg)
{
    (void)arg;

    /* Prepare the message (multiple fields) */
    g_message.type = 1;
    g_message.payload = 12345;
    snprintf(g_message.text, sizeof(g_message.text), "Hello, consumer!");

    printf("[Producer] Message prepared: type=%d, payload=%d, text=\"%s\"\n",
           g_message.type, g_message.payload, g_message.text);

    /*
     * Release store: all writes above are guaranteed to be visible
     * to any thread that acquires g_msg_ready and sees the value 1.
     */
    atomic_store_explicit(&g_msg_ready, 1, memory_order_release);
    printf("[Producer] Flag set (release).\n");

    return NULL;
}

static void *msg_consumer(void *arg)
{
    (void)arg;

    /* Acquire load: spin until flag is set */
    printf("[Consumer] Waiting for message...\n");
    while (atomic_load_explicit(&g_msg_ready, memory_order_acquire) == 0) {
        /* spin */
    }

    /*
     * After the acquire succeeds, we are guaranteed to see all writes
     * that happened before the release store in the producer.
     */
    printf("[Consumer] Message received: type=%d, payload=%d, text=\"%s\"\n",
           g_message.type, g_message.payload, g_message.text);

    /* Verify correctness */
    if (g_message.type == 1 && g_message.payload == 12345 &&
        strcmp(g_message.text, "Hello, consumer!") == 0) {
        printf("[Consumer] Verification: PASSED (all fields correct)\n");
    } else {
        printf("[Consumer] Verification: FAILED (stale or torn data!)\n");
    }

    return NULL;
}

/* =========================================================================
 * Main: Run all examples
 * =========================================================================*/

int main(void)
{
    pthread_t t1, t2;
    int ret;

    printf("=== Memory Ordering Demo ===\n\n");

    /* --- Example 1: Acquire/Release flag+data --- */
    printf("--- Example 1: Acquire/Release (flag + data, %d iterations) ---\n",
           TEST_ITERATIONS);

    ret = pthread_create(&t1, NULL, producer_acqrel, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    ret = pthread_create(&t2, NULL, consumer_acqrel, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("  Successes: %d, Failures: %d\n",
           g_success_acqrel, g_failure_acqrel);
    printf("  %s\n\n", g_failure_acqrel == 0 ? "PASSED" : "FAILED");

    /* --- Example 2: Relaxed counter --- */
    printf("--- Example 2: Relaxed ordering (counter, %d threads x %d) ---\n",
           RELAX_THREADS, RELAX_ITERS);

    {
        pthread_t threads[RELAX_THREADS];
        for (int i = 0; i < RELAX_THREADS; i++) {
            ret = pthread_create(&threads[i], NULL, worker_relaxed, NULL);
            if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
        }
        for (int i = 0; i < RELAX_THREADS; i++) {
            pthread_join(threads[i], NULL);
        }

        long expected = (long)RELAX_THREADS * RELAX_ITERS;
        long actual = atomic_load(&g_relaxed_counter);
        printf("  Expected: %ld, Actual: %ld [%s]\n\n",
               expected, actual,
               actual == expected ? "CORRECT" : "WRONG");
    }

    /* --- Example 3: Sequential consistency --- */
    printf("--- Example 3: Sequential Consistency (Dekker-like test) ---\n");

    ret = pthread_create(&t1, NULL, seqcst_thread_a, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    ret = pthread_create(&t2, NULL, seqcst_thread_b, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("  Both-zero violations: %d (should be 0 with seq_cst)\n\n",
           g_both_zero_count);

    /* --- Example 4: Practical message passing --- */
    printf("--- Example 4: Message passing (acquire/release) ---\n");

    ret = pthread_create(&t2, NULL, msg_consumer, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    usleep(10000);  /* Small delay to ensure consumer starts first */

    ret = pthread_create(&t1, NULL, msg_producer, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("\n=== Summary ===\n");
    printf("- acquire/release: Used for flag+data and message passing patterns.\n");
    printf("- relaxed: Safe for independent atomic counters (cheapest).\n");
    printf("- seq_cst: Default, strongest guarantee, global total order.\n");
    printf("  On x86 (TSO), relaxed and seq_cst often have the same cost\n");
    printf("  for RMW operations. On ARM/POWER, the difference is significant.\n");

    return 0;
}
