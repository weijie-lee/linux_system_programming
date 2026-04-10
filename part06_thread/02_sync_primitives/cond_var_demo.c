/*
 * cond_var_demo.c - Producer-consumer with bounded buffer
 *
 * Demonstrates:
 *   - Condition variables for thread synchronization
 *   - Proper predicate loop (while, not if) to handle spurious wakeups
 *   - Multiple producers and consumers sharing a bounded buffer
 *   - Using pthread_cond_signal vs pthread_cond_broadcast
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o cond_var_demo cond_var_demo.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

/* ---------------------------------------------------------------------------
 * Bounded buffer configuration
 * ---------------------------------------------------------------------------*/
#define BUFFER_SIZE     5
#define NUM_PRODUCERS   2
#define NUM_CONSUMERS   2
#define ITEMS_PER_PROD  10

/* ---------------------------------------------------------------------------
 * Shared bounded buffer
 * ---------------------------------------------------------------------------*/
typedef struct {
    int          buffer[BUFFER_SIZE];
    int          count;             /* number of items in buffer */
    int          in;                /* next write position */
    int          out;               /* next read position */
    int          done_producing;    /* flag: all producers finished */
    int          produced_total;    /* total items produced */
    int          consumed_total;    /* total items consumed */

    pthread_mutex_t mutex;
    pthread_cond_t  not_full;       /* signaled when buffer is not full */
    pthread_cond_t  not_empty;      /* signaled when buffer is not empty */
} bounded_buffer_t;

static bounded_buffer_t g_buf;

/*
 * buffer_init - Initialize the bounded buffer
 */
static void buffer_init(bounded_buffer_t *buf)
{
    memset(buf->buffer, 0, sizeof(buf->buffer));
    buf->count = 0;
    buf->in = 0;
    buf->out = 0;
    buf->done_producing = 0;
    buf->produced_total = 0;
    buf->consumed_total = 0;

    int ret = pthread_mutex_init(&buf->mutex, NULL);
    if (ret != 0) {
        fprintf(stderr, "pthread_mutex_init: %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    ret = pthread_cond_init(&buf->not_full, NULL);
    if (ret != 0) {
        fprintf(stderr, "pthread_cond_init (not_full): %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    ret = pthread_cond_init(&buf->not_empty, NULL);
    if (ret != 0) {
        fprintf(stderr, "pthread_cond_init (not_empty): %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }
}

/*
 * buffer_destroy - Clean up the bounded buffer
 */
static void buffer_destroy(bounded_buffer_t *buf)
{
    pthread_mutex_destroy(&buf->mutex);
    pthread_cond_destroy(&buf->not_full);
    pthread_cond_destroy(&buf->not_empty);
}

/*
 * producer - Produces ITEMS_PER_PROD items into the bounded buffer
 */
static void *producer(void *arg)
{
    int id = *(int *)arg;

    for (int i = 0; i < ITEMS_PER_PROD; i++) {
        int item = id * 100 + i;  /* unique item per producer */

        int ret = pthread_mutex_lock(&g_buf.mutex);
        if (ret != 0) {
            fprintf(stderr, "producer %d: mutex_lock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /*
         * CRITICAL: Use 'while', not 'if'.
         *
         * pthread_cond_wait() may return even when no signal was sent
         * (spurious wakeup). The while loop re-checks the predicate
         * to ensure the condition is truly satisfied.
         *
         * Also handles the case where multiple producers are woken
         * but only one slot is available.
         */
        while (g_buf.count == BUFFER_SIZE) {
            printf("[Producer %d] Buffer full (%d/%d), waiting...\n",
                   id, g_buf.count, BUFFER_SIZE);
            ret = pthread_cond_wait(&g_buf.not_full, &g_buf.mutex);
            if (ret != 0) {
                fprintf(stderr, "producer %d: cond_wait: %s\n",
                        id, strerror(ret));
                pthread_mutex_unlock(&g_buf.mutex);
                pthread_exit(NULL);
            }
        }

        /* Insert item into buffer */
        g_buf.buffer[g_buf.in] = item;
        g_buf.in = (g_buf.in + 1) % BUFFER_SIZE;
        g_buf.count++;
        g_buf.produced_total++;

        printf("[Producer %d] Produced item %d (buffer: %d/%d)\n",
               id, item, g_buf.count, BUFFER_SIZE);

        /* Signal one waiting consumer that buffer is not empty */
        pthread_cond_signal(&g_buf.not_empty);

        pthread_mutex_unlock(&g_buf.mutex);

        /* Simulate variable production time */
        usleep((unsigned int)(10000 + (rand() % 20000)));
    }

    printf("[Producer %d] Finished producing.\n", id);
    return NULL;
}

/*
 * consumer - Consumes items from the bounded buffer until done
 */
static void *consumer(void *arg)
{
    int id = *(int *)arg;

    while (1) {
        int ret = pthread_mutex_lock(&g_buf.mutex);
        if (ret != 0) {
            fprintf(stderr, "consumer %d: mutex_lock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /*
         * Wait until buffer is not empty.
         * Also check done_producing flag to know when to exit.
         *
         * Again: while loop for spurious wakeup protection.
         */
        while (g_buf.count == 0) {
            /* If all producers are done and buffer is empty, exit */
            if (g_buf.done_producing) {
                pthread_mutex_unlock(&g_buf.mutex);
                printf("[Consumer %d] No more items, exiting.\n", id);
                return NULL;
            }

            ret = pthread_cond_wait(&g_buf.not_empty, &g_buf.mutex);
            if (ret != 0) {
                fprintf(stderr, "consumer %d: cond_wait: %s\n",
                        id, strerror(ret));
                pthread_mutex_unlock(&g_buf.mutex);
                pthread_exit(NULL);
            }
        }

        /* Remove item from buffer */
        int item = g_buf.buffer[g_buf.out];
        g_buf.out = (g_buf.out + 1) % BUFFER_SIZE;
        g_buf.count--;
        g_buf.consumed_total++;

        printf("[Consumer %d] Consumed item %d (buffer: %d/%d)\n",
               id, item, g_buf.count, BUFFER_SIZE);

        /* Signal one waiting producer that buffer is not full */
        pthread_cond_signal(&g_buf.not_full);

        pthread_mutex_unlock(&g_buf.mutex);

        /* Simulate variable consumption time */
        usleep((unsigned int)(15000 + (rand() % 30000)));
    }
}

int main(void)
{
    pthread_t producers[NUM_PRODUCERS];
    pthread_t consumers[NUM_CONSUMERS];
    int       prod_ids[NUM_PRODUCERS];
    int       cons_ids[NUM_CONSUMERS];
    int       ret;

    printf("=== Producer-Consumer with Bounded Buffer ===\n");
    printf("Buffer size: %d, Producers: %d, Consumers: %d, Items/producer: %d\n",
           BUFFER_SIZE, NUM_PRODUCERS, NUM_CONSUMERS, ITEMS_PER_PROD);
    printf("Total items to produce: %d\n\n", NUM_PRODUCERS * ITEMS_PER_PROD);

    srand(42);  /* deterministic seed for reproducibility */
    buffer_init(&g_buf);

    /* Start consumers first (they will wait for items) */
    for (int i = 0; i < NUM_CONSUMERS; i++) {
        cons_ids[i] = i;
        ret = pthread_create(&consumers[i], NULL, consumer, &cons_ids[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (consumer %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Start producers */
    for (int i = 0; i < NUM_PRODUCERS; i++) {
        prod_ids[i] = i;
        ret = pthread_create(&producers[i], NULL, producer, &prod_ids[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (producer %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Wait for all producers to finish */
    for (int i = 0; i < NUM_PRODUCERS; i++) {
        ret = pthread_join(producers[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join (producer %d): %s\n",
                    i, strerror(ret));
        }
    }

    /* Set done flag and wake up all consumers so they can exit */
    pthread_mutex_lock(&g_buf.mutex);
    g_buf.done_producing = 1;
    pthread_cond_broadcast(&g_buf.not_empty);  /* Wake ALL waiting consumers */
    pthread_mutex_unlock(&g_buf.mutex);

    /* Wait for all consumers to finish */
    for (int i = 0; i < NUM_CONSUMERS; i++) {
        ret = pthread_join(consumers[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join (consumer %d): %s\n",
                    i, strerror(ret));
        }
    }

    printf("\n=== Results ===\n");
    printf("Total produced: %d\n", g_buf.produced_total);
    printf("Total consumed: %d\n", g_buf.consumed_total);
    printf("Match: %s\n",
           g_buf.produced_total == g_buf.consumed_total ? "YES" : "NO");

    buffer_destroy(&g_buf);
    return 0;
}
