/*
 * thread_create.c - Demonstrate pthread_create with multiple threads
 *
 * This program creates multiple threads, each receiving different arguments.
 * It demonstrates:
 *   - pthread_create() to spawn threads
 *   - pthread_self() to get thread ID
 *   - Threads sharing global data (a shared counter)
 *   - Passing structured arguments to threads
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o thread_create thread_create.c
 *
 * Note: The shared counter is intentionally unprotected to show that threads
 *       share the same address space. For correct concurrent access, a mutex
 *       or atomic operation is required (covered in later sections).
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/syscall.h>

#define NUM_THREADS 4

/* ---------------------------------------------------------------------------
 * Shared global data - all threads can read/write this.
 * Without synchronization, this is a race condition (intentional here).
 * ---------------------------------------------------------------------------*/
static int g_shared_counter = 0;

/* Per-thread argument structure */
typedef struct {
    int    thread_index;
    char   message[64];
    int    work_iterations;
} thread_arg_t;

/*
 * thread_func - Entry function for each thread
 *
 * Each thread:
 *   1. Prints its pthread_t ID and Linux TID
 *   2. Performs work_iterations of "work" (incrementing shared counter)
 *   3. Prints the shared counter value (may show interleaving)
 */
static void *thread_func(void *arg)
{
    thread_arg_t *targ = (thread_arg_t *)arg;

    /* pthread_self() returns the POSIX thread ID (pthread_t) */
    pthread_t self = pthread_self();

    /* gettid() returns the Linux kernel thread ID */
    pid_t tid = (pid_t)syscall(SYS_gettid);

    printf("[Thread %d] Started: pthread_t=%lu, TID=%d, msg=\"%s\"\n",
           targ->thread_index, (unsigned long)self, tid, targ->message);

    /* Simulate work: increment the shared counter */
    for (int i = 0; i < targ->work_iterations; i++) {
        /*
         * This is intentionally racy - multiple threads read-modify-write
         * without synchronization. The final counter value will likely be
         * less than expected. See section 6.2 for proper synchronization.
         */
        g_shared_counter++;
    }

    printf("[Thread %d] Done. Shared counter (snapshot) = %d\n",
           targ->thread_index, g_shared_counter);

    return NULL;
}

int main(void)
{
    pthread_t threads[NUM_THREADS];
    thread_arg_t args[NUM_THREADS];
    int ret;

    printf("=== pthread_create demo ===\n");
    printf("Main thread: pthread_t=%lu, TID=%d, PID=%d\n",
           (unsigned long)pthread_self(),
           (pid_t)syscall(SYS_gettid),
           getpid());
    printf("Creating %d threads, each incrementing shared counter 100000 times.\n\n",
           NUM_THREADS);

    /* Prepare arguments and create threads */
    for (int i = 0; i < NUM_THREADS; i++) {
        args[i].thread_index = i;
        snprintf(args[i].message, sizeof(args[i].message),
                 "Hello from thread %d", i);
        args[i].work_iterations = 100000;

        ret = pthread_create(&threads[i], NULL, thread_func, &args[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create failed for thread %d: %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Wait for all threads to finish */
    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_join(threads[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join failed for thread %d: %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /*
     * Expected counter value: NUM_THREADS * 100000 = 400000
     * Actual value will likely be less due to race condition.
     */
    int expected = NUM_THREADS * 100000;
    printf("\n=== Results ===\n");
    printf("Expected counter value: %d\n", expected);
    printf("Actual counter value:   %d\n", g_shared_counter);
    if (g_shared_counter < expected) {
        printf("** Lost %d increments due to race condition (no synchronization).\n",
               expected - g_shared_counter);
        printf("   See section 6.2 for how to fix this with mutex/atomics.\n");
    } else {
        printf("No lost increments this run (but the race still exists!).\n");
    }

    return 0;
}
