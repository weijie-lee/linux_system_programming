/*
 * rwlock_demo.c - Demonstrate read-write locks
 *
 * This program demonstrates:
 *   - Multiple readers can hold the read lock concurrently
 *   - A writer holds the write lock exclusively (no readers or other writers)
 *   - Readers and writers contending for access to shared data
 *
 * The shared resource is a simple "database" (an integer array).
 * Reader threads read all entries and compute a checksum.
 * Writer threads update entries.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o rwlock_demo rwlock_demo.c
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/time.h>

#define NUM_READERS     4
#define NUM_WRITERS     2
#define DB_SIZE         10
#define READ_ITERS      5
#define WRITE_ITERS     3

/* ---------------------------------------------------------------------------
 * Shared "database" protected by a read-write lock
 * ---------------------------------------------------------------------------*/
static int g_database[DB_SIZE];
static pthread_rwlock_t g_rwlock = PTHREAD_RWLOCK_INITIALIZER;

/* Track concurrency for demonstration */
static int g_active_readers = 0;
static int g_active_writers = 0;
static pthread_mutex_t g_stats_mutex = PTHREAD_MUTEX_INITIALIZER;

/*
 * get_time_ms - Get current time in milliseconds (for logging)
 */
static long get_time_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1000L + tv.tv_usec / 1000L;
}

static long g_start_ms;

/*
 * reader_func - Reads the database under a read lock
 *
 * Multiple readers should be able to read concurrently.
 */
static void *reader_func(void *arg)
{
    int id = *(int *)arg;
    int ret;

    for (int iter = 0; iter < READ_ITERS; iter++) {
        /* Acquire read lock - allows concurrent readers */
        ret = pthread_rwlock_rdlock(&g_rwlock);
        if (ret != 0) {
            fprintf(stderr, "reader %d: rdlock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /* Track active readers for demonstration */
        pthread_mutex_lock(&g_stats_mutex);
        g_active_readers++;
        int readers = g_active_readers;
        int writers = g_active_writers;
        pthread_mutex_unlock(&g_stats_mutex);

        printf("[+%4ldms] Reader %d: acquired rdlock (active: %d readers, %d writers)\n",
               get_time_ms() - g_start_ms, id, readers, writers);

        /* Read the entire database and compute checksum */
        long checksum = 0;
        for (int i = 0; i < DB_SIZE; i++) {
            checksum += g_database[i];
        }

        /* Simulate read taking some time */
        usleep(50000);  /* 50ms */

        printf("[ %4ldms] Reader %d: checksum = %ld\n",
               get_time_ms() - g_start_ms, id, checksum);

        /* Update stats and release read lock */
        pthread_mutex_lock(&g_stats_mutex);
        g_active_readers--;
        pthread_mutex_unlock(&g_stats_mutex);

        ret = pthread_rwlock_unlock(&g_rwlock);
        if (ret != 0) {
            fprintf(stderr, "reader %d: unlock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /* Pause between reads */
        usleep(20000);  /* 20ms */
    }

    return NULL;
}

/*
 * writer_func - Updates the database under a write lock
 *
 * Only one writer at a time, and no concurrent readers.
 */
static void *writer_func(void *arg)
{
    int id = *(int *)arg;
    int ret;

    for (int iter = 0; iter < WRITE_ITERS; iter++) {
        /* Acquire write lock - exclusive access */
        ret = pthread_rwlock_wrlock(&g_rwlock);
        if (ret != 0) {
            fprintf(stderr, "writer %d: wrlock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /* Track active writers for demonstration */
        pthread_mutex_lock(&g_stats_mutex);
        g_active_writers++;
        int readers = g_active_readers;
        int writers = g_active_writers;
        pthread_mutex_unlock(&g_stats_mutex);

        printf("[+%4ldms] Writer %d: acquired wrlock (active: %d readers, %d writers)\n",
               get_time_ms() - g_start_ms, id, readers, writers);

        /* Verify exclusivity: no readers or other writers should be active */
        if (readers > 0 || writers > 1) {
            fprintf(stderr, "INVARIANT VIOLATION: writer active with "
                    "%d readers, %d writers!\n", readers, writers);
        }

        /* Update the database */
        int new_val = id * 10 + iter;
        for (int i = 0; i < DB_SIZE; i++) {
            g_database[i] = new_val;
        }

        /* Simulate write taking some time */
        usleep(30000);  /* 30ms */

        printf("[ %4ldms] Writer %d: set all entries to %d\n",
               get_time_ms() - g_start_ms, id, new_val);

        /* Update stats and release write lock */
        pthread_mutex_lock(&g_stats_mutex);
        g_active_writers--;
        pthread_mutex_unlock(&g_stats_mutex);

        ret = pthread_rwlock_unlock(&g_rwlock);
        if (ret != 0) {
            fprintf(stderr, "writer %d: unlock: %s\n", id, strerror(ret));
            pthread_exit(NULL);
        }

        /* Pause between writes */
        usleep(80000);  /* 80ms */
    }

    return NULL;
}

int main(void)
{
    pthread_t readers[NUM_READERS];
    pthread_t writers[NUM_WRITERS];
    int       reader_ids[NUM_READERS];
    int       writer_ids[NUM_WRITERS];
    int       ret;

    printf("=== Read-Write Lock Demo ===\n");
    printf("Readers: %d (x%d iters), Writers: %d (x%d iters)\n",
           NUM_READERS, READ_ITERS, NUM_WRITERS, WRITE_ITERS);
    printf("Watch how multiple readers run concurrently, "
           "but writers have exclusive access.\n\n");

    /* Initialize database */
    for (int i = 0; i < DB_SIZE; i++) {
        g_database[i] = 0;
    }

    g_start_ms = get_time_ms();

    /* Start reader threads */
    for (int i = 0; i < NUM_READERS; i++) {
        reader_ids[i] = i;
        ret = pthread_create(&readers[i], NULL, reader_func, &reader_ids[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (reader %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Start writer threads */
    for (int i = 0; i < NUM_WRITERS; i++) {
        writer_ids[i] = i;
        ret = pthread_create(&writers[i], NULL, writer_func, &writer_ids[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (writer %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Join all threads */
    for (int i = 0; i < NUM_READERS; i++) {
        pthread_join(readers[i], NULL);
    }
    for (int i = 0; i < NUM_WRITERS; i++) {
        pthread_join(writers[i], NULL);
    }

    /* Cleanup */
    pthread_rwlock_destroy(&g_rwlock);
    pthread_mutex_destroy(&g_stats_mutex);

    printf("\n=== Done ===\n");
    printf("Final database: [");
    for (int i = 0; i < DB_SIZE; i++) {
        printf("%d%s", g_database[i], i < DB_SIZE - 1 ? ", " : "");
    }
    printf("]\n");

    return 0;
}
