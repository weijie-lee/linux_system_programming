/*
 * thread_join.c - Demonstrate pthread_join and pthread_detach
 *
 * This program demonstrates:
 *   - Creating joinable threads and collecting their return values
 *   - Creating detached threads that clean up automatically
 *   - The difference between joinable and detached thread lifecycle
 *   - Using pthread_exit() to return a value from a thread
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o thread_join thread_join.c
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

#define NUM_JOINABLE  4
#define NUM_DETACHED  2

/* Result structure returned by joinable threads */
typedef struct {
    int    thread_index;
    long   computed_sum;
} thread_result_t;

/*
 * joinable_worker - Computes sum of 1..N and returns result via pthread_exit
 *
 * The thread allocates a result structure on the heap. The joining thread
 * is responsible for freeing it.
 */
static void *joinable_worker(void *arg)
{
    int index = *(int *)arg;
    int n = (index + 1) * 1000;  /* each thread sums a different range */

    printf("[Joinable-%d] Computing sum of 1..%d\n", index, n);

    long sum = 0;
    for (int i = 1; i <= n; i++) {
        sum += i;
    }

    /* Allocate result on heap - caller must free */
    thread_result_t *result = malloc(sizeof(thread_result_t));
    if (result == NULL) {
        perror("malloc");
        pthread_exit(NULL);
    }
    result->thread_index = index;
    result->computed_sum = sum;

    printf("[Joinable-%d] Finished, sum = %ld\n", index, sum);

    /*
     * Return the result pointer. This is equivalent to:
     *   return (void *)result;
     * pthread_exit() is explicit and can be called from any function depth.
     */
    pthread_exit((void *)result);
}

/*
 * detached_worker - A fire-and-forget thread
 *
 * This thread does some work but nobody waits for it. Its resources are
 * automatically reclaimed when it exits.
 */
static void *detached_worker(void *arg)
{
    int index = *(int *)arg;

    printf("[Detached-%d] Running (no one will join me)...\n", index);

    /* Simulate some async work */
    usleep(100000);  /* 100ms */

    printf("[Detached-%d] Finished async work.\n", index);

    return NULL;
}

int main(void)
{
    pthread_t joinable_threads[NUM_JOINABLE];
    pthread_t detached_threads[NUM_DETACHED];
    int       indices_j[NUM_JOINABLE];
    int       indices_d[NUM_DETACHED];
    int       ret;

    /* -----------------------------------------------------------------------
     * Part 1: Joinable threads (default behavior)
     * -----------------------------------------------------------------------*/
    printf("=== Part 1: Joinable Threads ===\n\n");

    for (int i = 0; i < NUM_JOINABLE; i++) {
        indices_j[i] = i;
        ret = pthread_create(&joinable_threads[i], NULL,
                             joinable_worker, &indices_j[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (joinable %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Join each thread and collect its return value */
    printf("\nMain: Joining all joinable threads...\n\n");
    for (int i = 0; i < NUM_JOINABLE; i++) {
        void *retval = NULL;
        ret = pthread_join(joinable_threads[i], &retval);
        if (ret != 0) {
            fprintf(stderr, "pthread_join (joinable %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }

        if (retval != NULL) {
            thread_result_t *result = (thread_result_t *)retval;
            long expected = (long)(result->thread_index + 1) * 1000;
            expected = expected * (expected + 1) / 2;

            printf("Main: Thread %d returned sum = %ld (expected %ld) [%s]\n",
                   result->thread_index, result->computed_sum, expected,
                   result->computed_sum == expected ? "OK" : "MISMATCH");

            free(result);  /* Caller frees the heap-allocated result */
        } else {
            printf("Main: Thread %d returned NULL\n", i);
        }
    }

    /* -----------------------------------------------------------------------
     * Part 2: Detached threads
     * -----------------------------------------------------------------------*/
    printf("\n=== Part 2: Detached Threads ===\n\n");

    for (int i = 0; i < NUM_DETACHED; i++) {
        indices_d[i] = i;

        /*
         * Method 1: Create with detached attribute
         */
        if (i == 0) {
            pthread_attr_t attr;
            ret = pthread_attr_init(&attr);
            if (ret != 0) {
                fprintf(stderr, "pthread_attr_init: %s\n", strerror(ret));
                exit(EXIT_FAILURE);
            }
            ret = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            if (ret != 0) {
                fprintf(stderr, "pthread_attr_setdetachstate: %s\n",
                        strerror(ret));
                exit(EXIT_FAILURE);
            }

            printf("Main: Creating detached thread %d (via attribute)\n", i);
            ret = pthread_create(&detached_threads[i], &attr,
                                 detached_worker, &indices_d[i]);
            if (ret != 0) {
                fprintf(stderr, "pthread_create (detached %d): %s\n",
                        i, strerror(ret));
                exit(EXIT_FAILURE);
            }

            pthread_attr_destroy(&attr);
        }

        /*
         * Method 2: Create joinable, then detach
         */
        if (i == 1) {
            printf("Main: Creating thread %d then detaching it\n", i);
            ret = pthread_create(&detached_threads[i], NULL,
                                 detached_worker, &indices_d[i]);
            if (ret != 0) {
                fprintf(stderr, "pthread_create (detached %d): %s\n",
                        i, strerror(ret));
                exit(EXIT_FAILURE);
            }

            ret = pthread_detach(detached_threads[i]);
            if (ret != 0) {
                fprintf(stderr, "pthread_detach (thread %d): %s\n",
                        i, strerror(ret));
                exit(EXIT_FAILURE);
            }
        }
    }

    /*
     * Cannot join detached threads. Attempting to do so would return EINVAL.
     * Instead, we just wait a bit to let them finish their work.
     *
     * In a real program, you'd use other synchronization mechanisms
     * (e.g., a condition variable or a flag) if you need to know when
     * a detached thread has finished.
     */
    printf("\nMain: Waiting 300ms for detached threads to finish...\n");
    usleep(300000);

    /* -----------------------------------------------------------------------
     * Part 3: Demonstrate that joining a detached thread fails
     * -----------------------------------------------------------------------*/
    printf("\n=== Part 3: Error Handling ===\n\n");

    pthread_t temp_thread;
    int temp_idx = 99;
    ret = pthread_create(&temp_thread, NULL, detached_worker, &temp_idx);
    if (ret != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    ret = pthread_detach(temp_thread);
    if (ret != 0) {
        fprintf(stderr, "pthread_detach: %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    /* Try to join a detached thread - should fail with EINVAL */
    ret = pthread_join(temp_thread, NULL);
    if (ret != 0) {
        printf("Expected error joining detached thread: %s (errno=%d)\n",
               strerror(ret), ret);
    } else {
        printf("Unexpected: join succeeded on detached thread!\n");
    }

    /* Give the detached thread time to finish */
    usleep(200000);

    printf("\n=== All done ===\n");
    return 0;
}
