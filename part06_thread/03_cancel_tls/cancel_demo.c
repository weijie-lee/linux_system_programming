/*
 * cancel_demo.c - Demonstrate thread cancellation and cleanup handlers
 *
 * This program demonstrates:
 *   1. Cancelling a thread with pthread_cancel()
 *   2. Cleanup handlers (pthread_cleanup_push/pop) to release resources
 *   3. Cancellation points (where deferred cancellation takes effect)
 *   4. Disabling cancellation in critical sections
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o cancel_demo cancel_demo.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

/* ---------------------------------------------------------------------------
 * Cleanup handlers
 * ---------------------------------------------------------------------------*/

/*
 * cleanup_mutex - Cleanup handler to unlock a mutex
 *
 * If a thread is cancelled while holding a mutex, this ensures the mutex
 * is released so other threads don't deadlock.
 */
static void cleanup_mutex(void *arg)
{
    pthread_mutex_t *mutex = (pthread_mutex_t *)arg;
    printf("  [Cleanup] Unlocking mutex at %p\n", (void *)mutex);
    pthread_mutex_unlock(mutex);
}

/*
 * cleanup_memory - Cleanup handler to free dynamically allocated memory
 */
static void cleanup_memory(void *arg)
{
    printf("  [Cleanup] Freeing memory at %p\n", arg);
    free(arg);
}

/*
 * cleanup_file - Cleanup handler to close a file
 */
static void cleanup_file(void *arg)
{
    FILE *fp = (FILE *)arg;
    printf("  [Cleanup] Closing file %p\n", (void *)fp);
    fclose(fp);
}

/* ---------------------------------------------------------------------------
 * Thread function that can be cancelled
 * ---------------------------------------------------------------------------*/

static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

/*
 * cancelable_worker - A thread that performs interruptible work
 *
 * It allocates resources and registers cleanup handlers to ensure proper
 * cleanup if cancelled.
 */
static void *cancelable_worker(void *arg)
{
    int id = *(int *)arg;

    printf("[Thread %d] Started (cancelable).\n", id);

    /*
     * Allocate a resource on the heap.
     * Register a cleanup handler to free it if we get cancelled.
     *
     * NOTE: pthread_cleanup_push is a macro that opens a { block.
     *       pthread_cleanup_pop closes it. They MUST be paired.
     */
    char *buffer = malloc(256);
    if (buffer == NULL) {
        perror("malloc");
        return NULL;
    }
    snprintf(buffer, 256, "Thread %d's buffer", id);
    pthread_cleanup_push(cleanup_memory, buffer);

    /* Open a temporary file */
    FILE *fp = tmpfile();
    if (fp != NULL) {
        pthread_cleanup_push(cleanup_file, fp);

        /* Lock a mutex */
        pthread_mutex_lock(&g_mutex);
        pthread_cleanup_push(cleanup_mutex, &g_mutex);

        printf("[Thread %d] Holding mutex, buffer='%s', file=%p\n",
               id, buffer, (void *)fp);

        /*
         * Simulate work with a cancellation point.
         *
         * usleep() is a cancellation point. If pthread_cancel() was called
         * on this thread, cancellation will be acted upon here.
         */
        for (int i = 0; i < 20; i++) {
            printf("[Thread %d] Working... iteration %d/20\n", id, i + 1);

            /*
             * Critical section: temporarily disable cancellation
             * to ensure atomic operations are not interrupted.
             */
            if (i == 5) {
                int old_state;
                pthread_setcancelstate(PTHREAD_CANCEL_DISABLE, &old_state);

                printf("[Thread %d] Cancellation DISABLED for critical work\n", id);
                fprintf(fp, "Critical data from iteration %d\n", i);
                fflush(fp);

                pthread_setcancelstate(old_state, NULL);
                printf("[Thread %d] Cancellation re-enabled\n", id);
            }

            /*
             * usleep() is a cancellation point.
             * If a cancel request is pending, the thread will be cancelled here.
             * The cleanup handlers will be called in LIFO order:
             *   1. cleanup_mutex (unlock g_mutex)
             *   2. cleanup_file  (close fp)
             *   3. cleanup_memory (free buffer)
             */
            usleep(200000);  /* 200ms - cancellation point */
        }

        printf("[Thread %d] Completed all work (not cancelled).\n", id);

        /* Pop cleanup handlers, execute=1 to clean up normally */
        pthread_cleanup_pop(1);  /* unlock mutex */
        pthread_cleanup_pop(1);  /* close file */
    } else {
        perror("tmpfile");
    }

    /*
     * Pop the buffer cleanup handler. Execute=1 so cleanup_memory(buffer)
     * is called whether we succeeded or failed to open the temp file.
     */
    pthread_cleanup_pop(1);  /* free buffer */

    return (void *)(long)id;
}

/* ---------------------------------------------------------------------------
 * Demonstrate cancelling a thread
 * ---------------------------------------------------------------------------*/
static void demo_cancel(void)
{
    pthread_t thread;
    int id = 1;
    int ret;

    printf("\n=== Demo: Cancel a thread ===\n\n");

    ret = pthread_create(&thread, NULL, cancelable_worker, &id);
    if (ret != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(ret));
        return;
    }

    /* Let the thread run for a bit, then cancel it */
    usleep(800000);  /* 800ms */

    printf("\n[Main] Sending cancel request to thread %d...\n\n", id);
    ret = pthread_cancel(thread);
    if (ret != 0) {
        fprintf(stderr, "pthread_cancel: %s\n", strerror(ret));
        return;
    }

    /* Join the cancelled thread to get its exit status */
    void *retval = NULL;
    ret = pthread_join(thread, &retval);
    if (ret != 0) {
        fprintf(stderr, "pthread_join: %s\n", strerror(ret));
        return;
    }

    if (retval == PTHREAD_CANCELED) {
        printf("[Main] Thread was CANCELLED (retval == PTHREAD_CANCELED).\n");
    } else {
        printf("[Main] Thread exited normally with value %ld.\n",
               (long)retval);
    }
}

/* ---------------------------------------------------------------------------
 * Demonstrate a thread that completes before being cancelled
 * ---------------------------------------------------------------------------*/

static void *quick_worker(void *arg)
{
    int id = *(int *)arg;
    printf("[Thread %d] Quick work, finishing before cancel...\n", id);
    usleep(50000);  /* 50ms */
    printf("[Thread %d] Done!\n", id);
    return (void *)(long)42;
}

static void demo_no_cancel(void)
{
    pthread_t thread;
    int id = 2;
    int ret;

    printf("\n=== Demo: Thread completes before cancel ===\n\n");

    ret = pthread_create(&thread, NULL, quick_worker, &id);
    if (ret != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(ret));
        return;
    }

    /* Wait longer than the thread needs */
    usleep(200000);  /* 200ms */

    /* Thread already finished; cancel has no effect */
    printf("[Main] Sending cancel to already-finished thread...\n");
    ret = pthread_cancel(thread);
    /* This might return ESRCH if thread already exited, or succeed
     * but have no effect since thread already terminated. */
    if (ret != 0) {
        printf("[Main] pthread_cancel returned: %s (thread already gone)\n",
               strerror(ret));
    }

    void *retval = NULL;
    ret = pthread_join(thread, &retval);
    if (ret != 0) {
        fprintf(stderr, "pthread_join: %s\n", strerror(ret));
        return;
    }

    if (retval == PTHREAD_CANCELED) {
        printf("[Main] Thread was cancelled.\n");
    } else {
        printf("[Main] Thread exited normally with value %ld.\n",
               (long)retval);
    }
}

/* ---------------------------------------------------------------------------
 * Demonstrate pthread_testcancel() as explicit cancellation point
 * ---------------------------------------------------------------------------*/

static void *compute_worker(void *arg)
{
    (void)arg;
    long sum = 0;

    printf("[Compute] Starting CPU-bound work with manual cancel checks...\n");

    for (long i = 0; i < 100000000L; i++) {
        sum += i;

        /* Check for cancellation every 10 million iterations.
         *
         * Without this, the loop has no cancellation points and
         * a deferred cancel request would never be acted upon until
         * the thread calls a function that is a cancellation point.
         */
        if (i % 10000000 == 0) {
            printf("[Compute] Progress: %ld%%, sum=%ld\n",
                   i * 100 / 100000000L, sum);
            pthread_testcancel();  /* Explicit cancellation point */
        }
    }

    printf("[Compute] Finished, sum=%ld\n", sum);
    return (void *)sum;
}

static void demo_testcancel(void)
{
    pthread_t thread;
    int ret;

    printf("\n=== Demo: pthread_testcancel() ===\n\n");

    ret = pthread_create(&thread, NULL, compute_worker, NULL);
    if (ret != 0) {
        fprintf(stderr, "pthread_create: %s\n", strerror(ret));
        return;
    }

    /* Let it run briefly, then cancel */
    usleep(100000);  /* 100ms */

    printf("[Main] Cancelling compute thread...\n");
    pthread_cancel(thread);

    void *retval = NULL;
    pthread_join(thread, &retval);
    if (retval == PTHREAD_CANCELED) {
        printf("[Main] Compute thread was cancelled at a testcancel() point.\n");
    } else {
        printf("[Main] Compute thread completed with sum=%ld.\n", (long)retval);
    }
}

int main(void)
{
    printf("=== Thread Cancellation and Cleanup Demo ===\n");

    demo_cancel();
    demo_no_cancel();
    demo_testcancel();

    printf("\n=== All demos complete ===\n");
    return 0;
}
