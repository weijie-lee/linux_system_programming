/*
 * tls_demo.c - Thread-Local Storage: __thread and pthread_key_*
 *
 * Demonstrates:
 *   1. __thread (GCC) / _Thread_local (C11) variables: each thread gets
 *      its own copy, without any function call overhead.
 *   2. pthread_key_create / pthread_setspecific / pthread_getspecific:
 *      dynamic TLS with automatic destructor on thread exit.
 *   3. That TLS values are independent per thread.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o tls_demo tls_demo.c
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

#define NUM_THREADS 4

/* ---------------------------------------------------------------------------
 * Method 1: __thread keyword (GCC extension)
 *
 * Each thread gets its own independent copy of this variable.
 * Access is very fast (no function call, typically via %fs or %gs segment).
 * ---------------------------------------------------------------------------*/
static __thread int tls_counter = 0;
static __thread char tls_name[64] = "unnamed";

/* ---------------------------------------------------------------------------
 * Method 2: pthread_key_* (POSIX TLS)
 *
 * More flexible: can store heap-allocated data with an automatic destructor.
 * ---------------------------------------------------------------------------*/
static pthread_key_t g_key;

/* Per-thread data structure stored via pthread_key */
typedef struct {
    int    thread_id;
    int    access_count;
    char   description[128];
} per_thread_data_t;

/*
 * key_destructor - Called automatically when a thread exits
 *
 * This is registered with pthread_key_create() and is called for each
 * thread that has a non-NULL value associated with the key.
 */
static void key_destructor(void *ptr)
{
    per_thread_data_t *data = (per_thread_data_t *)ptr;
    printf("[Destructor] Thread %d: freeing per-thread data "
           "(accessed %d times): \"%s\"\n",
           data->thread_id, data->access_count, data->description);
    free(data);
}

/*
 * get_thread_data - Get or create the per-thread data for the current thread
 *
 * Lazy initialization pattern: first call creates the data,
 * subsequent calls return the existing data.
 */
static per_thread_data_t *get_thread_data(int thread_id)
{
    per_thread_data_t *data = pthread_getspecific(g_key);
    if (data == NULL) {
        /* First access in this thread: allocate and initialize */
        data = malloc(sizeof(per_thread_data_t));
        if (data == NULL) {
            perror("malloc");
            pthread_exit(NULL);
        }
        data->thread_id = thread_id;
        data->access_count = 0;
        snprintf(data->description, sizeof(data->description),
                 "Data for thread %d", thread_id);

        int ret = pthread_setspecific(g_key, data);
        if (ret != 0) {
            fprintf(stderr, "pthread_setspecific: %s\n", strerror(ret));
            free(data);
            pthread_exit(NULL);
        }
        printf("[Thread %d] Created per-thread data via pthread_key\n",
               thread_id);
    }
    data->access_count++;
    return data;
}

/* ---------------------------------------------------------------------------
 * Thread function demonstrating both TLS mechanisms
 * ---------------------------------------------------------------------------*/
static void *worker(void *arg)
{
    int id = *(int *)arg;

    printf("\n[Thread %d] Starting...\n", id);

    /* --- __thread demonstration --- */

    /* Set per-thread values using __thread */
    snprintf(tls_name, sizeof(tls_name), "Worker-%d", id);

    /* Increment the __thread counter multiple times */
    for (int i = 0; i < (id + 1) * 10; i++) {
        tls_counter++;
    }

    printf("[Thread %d] __thread: tls_name=\"%s\", tls_counter=%d "
           "(incremented %d times)\n",
           id, tls_name, tls_counter, (id + 1) * 10);

    /* --- pthread_key demonstration --- */

    /* Access per-thread data multiple times (lazy initialization) */
    for (int i = 0; i < 3; i++) {
        per_thread_data_t *data = get_thread_data(id);
        printf("[Thread %d] pthread_key: access #%d, total accesses=%d\n",
               id, i + 1, data->access_count);
    }

    /* Modify the pthread_key data */
    per_thread_data_t *data = get_thread_data(id);
    snprintf(data->description, sizeof(data->description),
             "Thread %d finished all work", id);

    printf("[Thread %d] Final __thread counter = %d\n", id, tls_counter);

    /*
     * When this thread exits, the key_destructor will be called
     * automatically for the data we stored with pthread_setspecific.
     * We do NOT need to free it manually.
     */
    return NULL;
}

/* ---------------------------------------------------------------------------
 * Verify that main thread has its own TLS copy
 * ---------------------------------------------------------------------------*/
static void verify_main_tls(void)
{
    printf("\n=== Main thread TLS verification ===\n");
    printf("Main: tls_counter = %d (should be 0, untouched by workers)\n",
           tls_counter);
    printf("Main: tls_name = \"%s\" (should be \"unnamed\")\n", tls_name);

    /* Main thread can also use pthread_key */
    per_thread_data_t *data = get_thread_data(99);
    printf("Main: pthread_key data created for thread_id=%d, desc=\"%s\"\n",
           data->thread_id, data->description);
    /*
     * Note: The destructor for the main thread's key data might not be
     * called automatically since the main thread typically exits via
     * return/exit, not pthread_exit. We can call pthread_exit(NULL)
     * from main, or free it manually.
     */
    data = pthread_getspecific(g_key);
    if (data != NULL) {
        printf("Main: Manually freeing main thread's key data.\n");
        free(data);
        pthread_setspecific(g_key, NULL);
    }
}

int main(void)
{
    pthread_t threads[NUM_THREADS];
    int       ids[NUM_THREADS];
    int       ret;

    printf("=== Thread-Local Storage (TLS) Demo ===\n");
    printf("Demonstrating __thread and pthread_key_* mechanisms.\n");

    /* Create the pthread key with a destructor */
    ret = pthread_key_create(&g_key, key_destructor);
    if (ret != 0) {
        fprintf(stderr, "pthread_key_create: %s\n", strerror(ret));
        exit(EXIT_FAILURE);
    }

    /* Create worker threads */
    for (int i = 0; i < NUM_THREADS; i++) {
        ids[i] = i;
        ret = pthread_create(&threads[i], NULL, worker, &ids[i]);
        if (ret != 0) {
            fprintf(stderr, "pthread_create (thread %d): %s\n",
                    i, strerror(ret));
            exit(EXIT_FAILURE);
        }
    }

    /* Join all threads (destructors run after thread exit) */
    for (int i = 0; i < NUM_THREADS; i++) {
        ret = pthread_join(threads[i], NULL);
        if (ret != 0) {
            fprintf(stderr, "pthread_join (thread %d): %s\n",
                    i, strerror(ret));
        }
    }

    /* Verify main thread's TLS is independent */
    verify_main_tls();

    /* Clean up the key (does NOT call destructors for remaining data) */
    pthread_key_delete(g_key);

    printf("\n=== All done ===\n");
    return 0;
}
