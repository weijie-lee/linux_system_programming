/*
 * spinlock_demo.c - Spinlock vs mutex for very short critical sections
 *
 * Demonstrates:
 *   - pthread_spin_init/lock/unlock/destroy
 *   - Comparing spinlock vs mutex for extremely short critical sections
 *   - Spinlocks are efficient when the lock is held for very few instructions
 *   - Spinlocks waste CPU cycles while waiting (busy-wait)
 *
 * On multicore systems, spinlocks can outperform mutexes for very short
 * critical sections because they avoid the overhead of context switching.
 * On single-core systems, spinlocks are wasteful.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o spinlock_demo spinlock_demo.c
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>

#define NUM_THREADS     4
#define ITERATIONS      2000000

/* ---------------------------------------------------------------------------
 * Shared counters and their respective locks
 * ---------------------------------------------------------------------------*/
static long g_counter_spin  = 0;
static long g_counter_mutex = 0;

static pthread_spinlock_t g_spinlock;
static pthread_mutex_t    g_mutex = PTHREAD_MUTEX_INITIALIZER;

/*
 * get_elapsed_ns - Returns elapsed nanoseconds between two timespecs
 */
static long long get_elapsed_ns(struct timespec *start, struct timespec *end)
{
    return (long long)(end->tv_sec - start->tv_sec) * 1000000000LL
         + (long long)(end->tv_nsec - start->tv_nsec);
}

/*
 * worker_spinlock - Increment counter under spinlock
 *
 * Critical section is just a single increment - the ideal case for spinlocks.
 */
static void *worker_spinlock(void *arg)
{
    (void)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        pthread_spin_lock(&g_spinlock);
        g_counter_spin++;    /* Extremely short critical section */
        pthread_spin_unlock(&g_spinlock);
    }
    return NULL;
}

/*
 * worker_mutex - Increment counter under mutex
 *
 * Same operation as worker_spinlock, but using a mutex.
 */
static void *worker_mutex(void *arg)
{
    (void)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        pthread_mutex_lock(&g_mutex);
        g_counter_mutex++;   /* Extremely short critical section */
        pthread_mutex_unlock(&g_mutex);
    }
    return NULL;
}

/*
 * benchmark - Run a benchmark with the given worker function
 */
static long long benchmark(const char *name,
                           void *(*worker)(void *),
                           long *counter)
{
    pthread_t threads[NUM_THREADS];
    struct timespec start, end;
    int ret;

    *counter = 0;

    clock_gettime(CLOCK_MONOTONIC, &start);

    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_create(&threads[i], NULL, worker, NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (%s): %s\n", name, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_join(threads[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join (%s): %s\n", name, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    long long elapsed_ns = get_elapsed_ns(&start, &end);

    long expected = (long)NUM_THREADS * ITERATIONS;
    printf("  %-12s time=%6lld ms  counter=%ld (expected=%ld) [%s]\n",
           name,
           elapsed_ns / 1000000LL,
           *counter, expected,
           *counter == expected ? "OK" : "MISMATCH");

    return elapsed_ns;
}

int main(void)
{
    int ret;

    printf("=== Spinlock vs Mutex Benchmark ===\n");
    printf("Threads: %d, Iterations per thread: %d\n", NUM_THREADS, ITERATIONS);
    printf("Critical section: single counter increment (very short)\n\n");

    /* Initialize spinlock */
    ret = pthread_spin_init(&g_spinlock, PTHREAD_PROCESS_PRIVATE);
    if (ret != 0) {
        fprintf(stderr, "pthread_spin_init: %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    /* Run benchmarks */
    long long spin_ns  = benchmark("Spinlock:", worker_spinlock, &g_counter_spin);
    long long mutex_ns = benchmark("Mutex:", worker_mutex, &g_counter_mutex);

    /* Summary */
    printf("\n=== Summary ===\n");
    if (spin_ns < mutex_ns) {
        printf("Spinlock was %.1fx faster for this short critical section.\n",
               (double)mutex_ns / (double)spin_ns);
    } else {
        printf("Mutex was %.1fx faster (spinlock has overhead on this system).\n",
               (double)spin_ns / (double)mutex_ns);
    }

    printf("\nNotes:\n");
    printf("- Spinlock advantage depends on: core count, critical section length,\n");
    printf("  and contention level.\n");
    printf("- For longer critical sections, mutex is almost always better because\n");
    printf("  spinlock wastes CPU cycles busy-waiting.\n");
    printf("- In the Linux kernel, spinlocks are heavily used because kernel code\n");
    printf("  often cannot sleep (e.g., in interrupt context).\n");

    /* Cleanup */
    pthread_spin_destroy(&g_spinlock);
    pthread_mutex_destroy(&g_mutex);

    return 0;
}
