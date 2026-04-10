/*
 * spurious_wakeup.c - Demonstrate why condvar wait must use a while loop
 *
 * Demonstrates:
 *   1. The CORRECT pattern: while(!condition) { pthread_cond_wait(); }
 *   2. The INCORRECT pattern: if(!condition) { pthread_cond_wait(); }
 *   3. How spurious wakeups and multiple waiters cause bugs with 'if'
 *   4. A practical example showing the difference
 *
 * In practice, spurious wakeups are rare but possible. However, the "stolen
 * wakeup" scenario (multiple threads waiting, one signal, multiple woken by
 * broadcast or OS behavior) is more common and has the same fix: while loop.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o spurious_wakeup spurious_wakeup.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

/* ---------------------------------------------------------------------------
 * Shared queue (single-item for simplicity)
 * ---------------------------------------------------------------------------*/
typedef struct {
    int  value;
    int  has_item;       /* predicate: is there an item? */
    int  consumed_ok;    /* count of valid consumptions */
    int  consumed_bad;   /* count of invalid consumptions (empty queue) */

    pthread_mutex_t mutex;
    pthread_cond_t  cond;
} simple_queue_t;

static void queue_init(simple_queue_t *q)
{
    q->value = 0;
    q->has_item = 0;
    q->consumed_ok = 0;
    q->consumed_bad = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->cond, NULL);
}

static void queue_destroy(simple_queue_t *q)
{
    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->cond);
}

/* ---------------------------------------------------------------------------
 * Scenario 1: INCORRECT consumer using 'if' instead of 'while'
 *
 * Bug scenario with broadcast or multiple consumers:
 *   1. Consumer A and Consumer B both wait on cond (both see has_item==0)
 *   2. Producer sets has_item=1, broadcasts
 *   3. Consumer A wakes up, gets mutex, consumes item, sets has_item=0
 *   4. Consumer B wakes up, gets mutex, but item is GONE (has_item==0)!
 *   5. Consumer B proceeds past the 'if' and reads stale/invalid data
 * ---------------------------------------------------------------------------*/

#define NUM_BUGGY_CONSUMERS  3
#define NUM_PRODUCE_ITEMS    5

static simple_queue_t g_buggy_queue;
static int g_buggy_done = 0;

static void *buggy_consumer(void *arg)
{
    int id = *(int *)arg;

    while (1) {
        pthread_mutex_lock(&g_buggy_queue.mutex);

        /* Check for termination */
        if (g_buggy_done && !g_buggy_queue.has_item) {
            pthread_mutex_unlock(&g_buggy_queue.mutex);
            break;
        }

        /*
         * BUG: Using 'if' instead of 'while'.
         *
         * If this thread is woken spuriously, or if another consumer
         * already consumed the item between broadcast and this thread
         * getting the mutex, we'll proceed with has_item == 0!
         */
        if (!g_buggy_queue.has_item) {
            pthread_cond_wait(&g_buggy_queue.cond, &g_buggy_queue.mutex);
        }

        /* After wakeup: the item might not actually be there! */
        if (g_buggy_queue.has_item) {
            printf("[Buggy-%d] Consumed value %d (OK)\n",
                   id, g_buggy_queue.value);
            g_buggy_queue.has_item = 0;
            g_buggy_queue.consumed_ok++;
        } else {
            /*
             * This is the bug: we were woken, but the item was already
             * consumed by another consumer, or it was a spurious wakeup.
             */
            printf("[Buggy-%d] WOKE UP BUT NO ITEM! (spurious/stolen wakeup)\n",
                   id);
            g_buggy_queue.consumed_bad++;
        }

        pthread_mutex_unlock(&g_buggy_queue.mutex);
    }

    return NULL;
}

static void *buggy_producer(void *arg)
{
    (void)arg;

    for (int i = 0; i < NUM_PRODUCE_ITEMS; i++) {
        usleep(50000);  /* 50ms between productions */

        pthread_mutex_lock(&g_buggy_queue.mutex);
        g_buggy_queue.value = i + 1;
        g_buggy_queue.has_item = 1;
        printf("[Producer] Produced value %d, broadcasting...\n", i + 1);

        /*
         * Using broadcast wakes ALL waiting consumers.
         * Only one will actually get the item; others will see has_item==0.
         * With 'if' check, those others will proceed incorrectly.
         */
        pthread_cond_broadcast(&g_buggy_queue.cond);
        pthread_mutex_unlock(&g_buggy_queue.mutex);
    }

    /* Signal done */
    usleep(100000);
    pthread_mutex_lock(&g_buggy_queue.mutex);
    g_buggy_done = 1;
    pthread_cond_broadcast(&g_buggy_queue.cond);
    pthread_mutex_unlock(&g_buggy_queue.mutex);

    return NULL;
}

static void demo_buggy(void)
{
    pthread_t consumers[NUM_BUGGY_CONSUMERS];
    pthread_t producer;
    int ids[NUM_BUGGY_CONSUMERS];
    int ret;

    printf("=== Scenario 1: BUGGY consumer using 'if' (not 'while') ===\n\n");

    queue_init(&g_buggy_queue);
    g_buggy_done = 0;

    for (int i = 0; i < NUM_BUGGY_CONSUMERS; i++) {
        ids[i] = i;
        ret = pthread_create(&consumers[i], NULL, buggy_consumer, &ids[i]);
        if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    }

    ret = pthread_create(&producer, NULL, buggy_producer, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(producer, NULL);
    usleep(200000);  /* Let consumers finish */

    /* Signal all consumers to exit */
    pthread_mutex_lock(&g_buggy_queue.mutex);
    g_buggy_done = 1;
    pthread_cond_broadcast(&g_buggy_queue.cond);
    pthread_mutex_unlock(&g_buggy_queue.mutex);

    for (int i = 0; i < NUM_BUGGY_CONSUMERS; i++) {
        pthread_join(consumers[i], NULL);
    }

    printf("\nBuggy results: consumed_ok=%d, consumed_bad=%d\n",
           g_buggy_queue.consumed_ok, g_buggy_queue.consumed_bad);
    if (g_buggy_queue.consumed_bad > 0) {
        printf("** %d wakeups saw no item! This is the 'if' bug.\n",
               g_buggy_queue.consumed_bad);
    }

    queue_destroy(&g_buggy_queue);
}

/* ---------------------------------------------------------------------------
 * Scenario 2: CORRECT consumer using 'while' loop
 * ---------------------------------------------------------------------------*/

static simple_queue_t g_correct_queue;
static int g_correct_done = 0;

static void *correct_consumer(void *arg)
{
    int id = *(int *)arg;

    while (1) {
        pthread_mutex_lock(&g_correct_queue.mutex);

        /*
         * CORRECT: Use 'while' to re-check the predicate after wakeup.
         *
         * If we're woken spuriously or another consumer already took
         * the item, we simply go back to waiting. This is safe.
         */
        while (!g_correct_queue.has_item) {
            if (g_correct_done) {
                pthread_mutex_unlock(&g_correct_queue.mutex);
                return NULL;
            }
            pthread_cond_wait(&g_correct_queue.cond, &g_correct_queue.mutex);
        }

        /* After the while loop, has_item is GUARANTEED to be true */
        printf("[Correct-%d] Consumed value %d (OK)\n",
               id, g_correct_queue.value);
        g_correct_queue.has_item = 0;
        g_correct_queue.consumed_ok++;

        pthread_mutex_unlock(&g_correct_queue.mutex);
    }
}

static void *correct_producer(void *arg)
{
    (void)arg;

    for (int i = 0; i < NUM_PRODUCE_ITEMS; i++) {
        usleep(50000);

        pthread_mutex_lock(&g_correct_queue.mutex);
        g_correct_queue.value = i + 1;
        g_correct_queue.has_item = 1;
        printf("[Producer] Produced value %d, broadcasting...\n", i + 1);
        pthread_cond_broadcast(&g_correct_queue.cond);
        pthread_mutex_unlock(&g_correct_queue.mutex);
    }

    usleep(100000);
    pthread_mutex_lock(&g_correct_queue.mutex);
    g_correct_done = 1;
    pthread_cond_broadcast(&g_correct_queue.cond);
    pthread_mutex_unlock(&g_correct_queue.mutex);

    return NULL;
}

static void demo_correct(void)
{
    pthread_t consumers[NUM_BUGGY_CONSUMERS];
    pthread_t producer;
    int ids[NUM_BUGGY_CONSUMERS];
    int ret;

    printf("\n\n=== Scenario 2: CORRECT consumer using 'while' loop ===\n\n");

    queue_init(&g_correct_queue);
    g_correct_done = 0;

    for (int i = 0; i < NUM_BUGGY_CONSUMERS; i++) {
        ids[i] = i;
        ret = pthread_create(&consumers[i], NULL, correct_consumer, &ids[i]);
        if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }
    }

    ret = pthread_create(&producer, NULL, correct_producer, NULL);
    if (ret != 0) { fprintf(stderr, "pthread_create: %s\n", strerror(ret)); exit(1); }

    pthread_join(producer, NULL);
    usleep(200000);

    pthread_mutex_lock(&g_correct_queue.mutex);
    g_correct_done = 1;
    pthread_cond_broadcast(&g_correct_queue.cond);
    pthread_mutex_unlock(&g_correct_queue.mutex);

    for (int i = 0; i < NUM_BUGGY_CONSUMERS; i++) {
        pthread_join(consumers[i], NULL);
    }

    printf("\nCorrect results: consumed_ok=%d, consumed_bad=%d\n",
           g_correct_queue.consumed_ok, g_correct_queue.consumed_bad);
    printf("** All consumptions were valid (no wakeup-on-empty).\n");

    queue_destroy(&g_correct_queue);
}

int main(void)
{
    printf("=== Spurious Wakeup / Stolen Wakeup Demo ===\n");
    printf("Shows why pthread_cond_wait must be in a 'while' loop.\n\n");

    demo_buggy();
    demo_correct();

    printf("\n=== Summary ===\n");
    printf("- 'if' check: Thread may proceed without the condition being true.\n");
    printf("- 'while' check: Thread always re-verifies the condition.\n");
    printf("- The 'while' pattern is the ONLY correct way to use condvar.\n");
    printf("- This protects against: spurious wakeups, stolen wakeups (broadcast),\n");
    printf("  and signal interruption scenarios.\n");

    return 0;
}
