/*
 * deadlock_demo.c - Deadlock demonstration, detection, and prevention
 *
 * Demonstrates:
 *   1. How deadlock occurs (two threads, two mutexes, opposite order)
 *   2. Prevention via consistent lock ordering
 *   3. Detection/avoidance via pthread_mutex_trylock with backoff
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o deadlock_demo deadlock_demo.c
 *
 * Note: The deadlock scenario uses a timeout to avoid actually hanging forever.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>

/* ---------------------------------------------------------------------------
 * Shared mutexes and resources
 * ---------------------------------------------------------------------------*/
static pthread_mutex_t g_mutex_a = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_mutex_b = PTHREAD_MUTEX_INITIALIZER;

static int g_resource_a = 0;
static int g_resource_b = 0;

/* ---------------------------------------------------------------------------
 * Scenario 1: DEADLOCK - Two threads acquire locks in opposite order
 *
 *   Thread 1: lock(A) → lock(B)
 *   Thread 2: lock(B) → lock(A)  ← opposite order → DEADLOCK!
 *
 * We use timedlock with a timeout to detect the deadlock rather than
 * hanging forever.
 * ---------------------------------------------------------------------------*/

static int g_deadlock_detected = 0;

/*
 * make_abstime - Create an absolute timespec for N milliseconds from now
 */
static struct timespec make_abstime(int ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    return ts;
}

static void *deadlock_thread1(void *arg)
{
    (void)arg;

    printf("[Thread 1] Locking mutex_A...\n");
    pthread_mutex_lock(&g_mutex_a);
    printf("[Thread 1] Got mutex_A. Working...\n");

    /* Give thread 2 time to lock mutex_B */
    usleep(100000);

    printf("[Thread 1] Now trying to lock mutex_B (with 1s timeout)...\n");
    struct timespec ts = make_abstime(1000);
    int ret = pthread_mutex_timedlock(&g_mutex_b, &ts);
    if (ret == ETIMEDOUT) {
        printf("[Thread 1] TIMEOUT! Probable DEADLOCK detected.\n");
        g_deadlock_detected = 1;
        pthread_mutex_unlock(&g_mutex_a);
        return NULL;
    } else if (ret != 0) {
        fprintf(stderr, "[Thread 1] timedlock error: %s\n", strerror(ret));
        pthread_mutex_unlock(&g_mutex_a);
        return NULL;
    }

    /* If we get here, no deadlock (unlikely in this scenario) */
    g_resource_a++;
    g_resource_b++;
    pthread_mutex_unlock(&g_mutex_b);
    pthread_mutex_unlock(&g_mutex_a);
    return NULL;
}

static void *deadlock_thread2(void *arg)
{
    (void)arg;

    printf("[Thread 2] Locking mutex_B...\n");
    pthread_mutex_lock(&g_mutex_b);
    printf("[Thread 2] Got mutex_B. Working...\n");

    /* Give thread 1 time to lock mutex_A */
    usleep(100000);

    printf("[Thread 2] Now trying to lock mutex_A (with 1s timeout)...\n");
    struct timespec ts = make_abstime(1000);
    int ret = pthread_mutex_timedlock(&g_mutex_a, &ts);
    if (ret == ETIMEDOUT) {
        printf("[Thread 2] TIMEOUT! Probable DEADLOCK detected.\n");
        g_deadlock_detected = 1;
        pthread_mutex_unlock(&g_mutex_b);
        return NULL;
    } else if (ret != 0) {
        fprintf(stderr, "[Thread 2] timedlock error: %s\n", strerror(ret));
        pthread_mutex_unlock(&g_mutex_b);
        return NULL;
    }

    g_resource_a++;
    g_resource_b++;
    pthread_mutex_unlock(&g_mutex_a);
    pthread_mutex_unlock(&g_mutex_b);
    return NULL;
}

static void demo_deadlock(void)
{
    pthread_t t1, t2;
    int ret;

    printf("=== Scenario 1: Deadlock (opposite lock ordering) ===\n\n");
    printf("Thread 1: lock(A) -> lock(B)\n");
    printf("Thread 2: lock(B) -> lock(A)\n\n");

    g_deadlock_detected = 0;

    ret = pthread_create(&t1, NULL, deadlock_thread1, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    ret = pthread_create(&t2, NULL, deadlock_thread2, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    if (g_deadlock_detected) {
        printf("\n** Deadlock was detected via timedlock timeout! **\n");
    } else {
        printf("\n** No deadlock this time (race condition). **\n");
    }
}

/* ---------------------------------------------------------------------------
 * Scenario 2: FIX - Consistent lock ordering
 *
 * Both threads acquire locks in the same order: A first, then B.
 * This breaks the circular wait condition.
 * ---------------------------------------------------------------------------*/

static int g_ordered_count = 0;

static void *ordered_thread1(void *arg)
{
    (void)arg;
    for (int i = 0; i < 100; i++) {
        /* Always lock A first, then B */
        pthread_mutex_lock(&g_mutex_a);
        pthread_mutex_lock(&g_mutex_b);

        g_resource_a++;
        g_resource_b++;
        g_ordered_count++;

        pthread_mutex_unlock(&g_mutex_b);
        pthread_mutex_unlock(&g_mutex_a);
    }
    return NULL;
}

static void *ordered_thread2(void *arg)
{
    (void)arg;
    for (int i = 0; i < 100; i++) {
        /* Same order: A first, then B (NOT B then A!) */
        pthread_mutex_lock(&g_mutex_a);
        pthread_mutex_lock(&g_mutex_b);

        g_resource_a++;
        g_resource_b++;
        g_ordered_count++;

        pthread_mutex_unlock(&g_mutex_b);
        pthread_mutex_unlock(&g_mutex_a);
    }
    return NULL;
}

static void demo_lock_ordering(void)
{
    pthread_t t1, t2;
    int ret;

    printf("\n\n=== Scenario 2: Fix with consistent lock ordering ===\n\n");
    printf("Both threads: lock(A) -> lock(B)  (same order)\n\n");

    g_resource_a = 0;
    g_resource_b = 0;
    g_ordered_count = 0;

    ret = pthread_create(&t1, NULL, ordered_thread1, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    ret = pthread_create(&t2, NULL, ordered_thread2, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("Completed %d operations without deadlock.\n", g_ordered_count);
    printf("resource_a=%d, resource_b=%d (expected 200 each)\n",
           g_resource_a, g_resource_b);
}

/* ---------------------------------------------------------------------------
 * Scenario 3: trylock with backoff
 *
 * If we can't get all locks, release what we have and retry.
 * This breaks the "hold and wait" condition.
 * ---------------------------------------------------------------------------*/

static int g_trylock_count = 0;
static int g_trylock_retries = 0;

static void *trylock_worker(void *arg)
{
    int id = *(int *)arg;
    /* Thread 0 tries A->B, Thread 1 tries B->A (opposite order!) */
    pthread_mutex_t *first  = (id == 0) ? &g_mutex_a : &g_mutex_b;
    pthread_mutex_t *second = (id == 0) ? &g_mutex_b : &g_mutex_a;
    const char *first_name  = (id == 0) ? "A" : "B";
    const char *second_name = (id == 0) ? "B" : "A";

    for (int i = 0; i < 100; i++) {
        int acquired = 0;
        while (!acquired) {
            pthread_mutex_lock(first);

            /* Try to get the second lock without blocking */
            int ret = pthread_mutex_trylock(second);
            if (ret == 0) {
                /* Got both locks! */
                acquired = 1;
            } else if (ret == EBUSY) {
                /*
                 * Can't get second lock. Release first lock to avoid
                 * holding it while waiting (breaks hold-and-wait).
                 */
                pthread_mutex_unlock(first);
                g_trylock_retries++;

                /* Backoff: yield CPU to reduce contention */
                sched_yield();
            } else {
                fprintf(stderr, "trylock error: %s\n", strerror(ret));
                pthread_mutex_unlock(first);
                return NULL;
            }
        }

        /* Critical section - we have both locks */
        g_resource_a++;
        g_resource_b++;
        g_trylock_count++;

        if (i == 0) {
            printf("[Trylock-%d] Got both locks (%s then %s)\n",
                   id, first_name, second_name);
        }

        pthread_mutex_unlock(second);
        pthread_mutex_unlock(first);
    }

    return NULL;
}

static void demo_trylock(void)
{
    pthread_t t1, t2;
    int id0 = 0, id1 = 1;
    int ret;

    printf("\n\n=== Scenario 3: trylock with backoff (opposite order, no deadlock) ===\n\n");
    printf("Thread 0: lock(A) -> trylock(B)\n");
    printf("Thread 1: lock(B) -> trylock(A)\n");
    printf("If trylock fails: release first lock, backoff, retry.\n\n");

    g_resource_a = 0;
    g_resource_b = 0;
    g_trylock_count = 0;
    g_trylock_retries = 0;

    ret = pthread_create(&t1, NULL, trylock_worker, &id0);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    ret = pthread_create(&t2, NULL, trylock_worker, &id1);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("Completed %d operations without deadlock.\n", g_trylock_count);
    printf("Total trylock retries: %d\n", g_trylock_retries);
    printf("resource_a=%d, resource_b=%d (expected 200 each)\n",
           g_resource_a, g_resource_b);
}

int main(void)
{
    printf("=== Deadlock Demo ===\n\n");

    demo_deadlock();
    demo_lock_ordering();
    demo_trylock();

    /* Cleanup */
    pthread_mutex_destroy(&g_mutex_a);
    pthread_mutex_destroy(&g_mutex_b);

    printf("\n=== Summary ===\n");
    printf("1. Deadlock: Two threads, opposite lock order -> detected via timedlock.\n");
    printf("2. Lock ordering: Both threads use same order -> no deadlock.\n");
    printf("3. trylock + backoff: Opposite order but release on failure -> no deadlock.\n");

    return 0;
}
