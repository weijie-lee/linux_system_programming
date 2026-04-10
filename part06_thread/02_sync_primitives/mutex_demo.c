/*
 * mutex_demo.c - Demonstrate race conditions and mutex-based fix
 *
 * This program runs two experiments:
 *   1. Multiple threads increment a shared counter WITHOUT a mutex,
 *      showing lost updates (race condition).
 *   2. The same operation WITH a mutex, producing the correct result.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o mutex_demo mutex_demo.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#define NUM_THREADS     4
#define INCREMENTS      500000

/* ---------------------------------------------------------------------------
 * Shared state
 * ---------------------------------------------------------------------------*/
static long g_counter_unprotected = 0;
static long g_counter_protected   = 0;
static pthread_mutex_t g_mutex    = PTHREAD_MUTEX_INITIALIZER;

/*
 * increment_without_mutex - Racy increment (intentional bug)
 */
static void *increment_without_mutex(void *arg)
{
    (void)arg;
    for (int i = 0; i < INCREMENTS; i++) {
        /* Read-modify-write without synchronization:
         *   tmp = g_counter_unprotected;   (READ)
         *   tmp = tmp + 1;                 (MODIFY)
         *   g_counter_unprotected = tmp;   (WRITE)
         *
         * Two threads can read the same value, both increment,
         * and both write back the same new value -> one update is lost.
         */
        g_counter_unprotected++;
    }
    return NULL;
}

/*
 * increment_with_mutex - Correct synchronized increment
 */
static void *increment_with_mutex(void *arg)
{
    (void)arg;
    for (int i = 0; i < INCREMENTS; i++) {
        /*
         * Lock -> read-modify-write -> unlock
         * Only one thread can execute the critical section at a time.
         */
        int ret = pthread_mutex_lock(&g_mutex);
        if (ret != 0) {
            fprintf(stderr, "pthread_mutex_lock: %s\n", strerror(ret));
            pthread_exit(NULL);
        }

        g_counter_protected++;

        ret = pthread_mutex_unlock(&g_mutex);
        if (ret != 0) {
            fprintf(stderr, "pthread_mutex_unlock: %s\n", strerror(ret));
            pthread_exit(NULL);
        }
    }
    return NULL;
}

/*
 * run_experiment - Create NUM_THREADS threads running the given function
 */
static void run_experiment(const char *name,
                           void *(*func)(void *),
                           long *counter)
{
    pthread_t threads[NUM_THREADS];
    int ret;

    printf("--- %s ---\n", name);

    *counter = 0;

    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_create(&threads[i], NULL, func, NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_join(threads[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join: %s\n", strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    long expected = (long)NUM_THREADS * INCREMENTS;
    printf("  Expected: %ld\n", expected);
    printf("  Actual:   %ld\n", *counter);
    if (*counter == expected) {
        printf("  Result:   CORRECT\n");
    } else {
        printf("  Result:   INCORRECT (lost %ld increments)\n",
               expected - *counter);
    }
    printf("\n");
}

int main(void)
{
    printf("=== Mutex Demo: Race Condition vs Correct Synchronization ===\n");
    printf("  Threads: %d, Increments per thread: %d\n\n", NUM_THREADS, INCREMENTS);

    /* Experiment 1: No synchronization -> race condition */
    run_experiment("Without mutex (race condition)",
                   increment_without_mutex,
                   &g_counter_unprotected);

    /* Experiment 2: Mutex protection -> correct */
    run_experiment("With mutex (correct)",
                   increment_with_mutex,
                   &g_counter_protected);

    /* Cleanup */
    pthread_mutex_destroy(&g_mutex);

    return 0;
}
