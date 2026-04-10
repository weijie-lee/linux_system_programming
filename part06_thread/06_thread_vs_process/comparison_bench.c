/*
 * comparison_bench.c - Benchmark: thread creation vs fork
 *
 * Measures the time to create and join/wait for a large number of:
 *   1. POSIX threads (pthread_create + pthread_join)
 *   2. Processes (fork + waitpid)
 *
 * This demonstrates the significant difference in creation overhead
 * between threads and processes.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o comparison_bench comparison_bench.c
 *
 * Note: Creating 10000 processes may hit system limits. The program
 *       adjusts the count if needed. Run as root or increase limits:
 *         ulimit -u 65535
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <time.h>
#include <errno.h>

/* Number of threads/processes to create in each test.
 * We create them in batches to avoid hitting resource limits. */
#define THREAD_COUNT    10000
#define PROCESS_COUNT   5000   /* fork is heavier, use fewer to be safe */
#define BATCH_SIZE      500    /* create this many before joining/waiting */

/*
 * get_elapsed_us - Get elapsed microseconds between two timespecs
 */
static long long get_elapsed_us(struct timespec *start, struct timespec *end)
{
    return (long long)(end->tv_sec - start->tv_sec) * 1000000LL
         + (long long)(end->tv_nsec - start->tv_nsec) / 1000LL;
}

/* ---------------------------------------------------------------------------
 * Thread benchmark
 * ---------------------------------------------------------------------------*/

/*
 * thread_noop - Minimal thread function (returns immediately)
 *
 * We measure pure creation + teardown overhead.
 */
static void *thread_noop(void *arg)
{
    (void)arg;
    return NULL;
}

static long long bench_threads(int count)
{
    struct timespec start, end;
    int ret;
    int created = 0;

    printf("  Creating and joining %d threads", count);
    fflush(stdout);

    clock_gettime(CLOCK_MONOTONIC, &start);

    /*
     * Create and join threads in batches to avoid running out of
     * resources (each thread needs a stack, typically 2MB default).
     */
    while (created < count) {
        int batch = BATCH_SIZE;
        if (created + batch > count) {
            batch = count - created;
        }

        pthread_t *threads = malloc(sizeof(pthread_t) * (size_t)batch);
        if (threads == NULL) {
            perror("malloc");
            break;
        }

        /* Create batch */
        int actually_created = 0;
        for (int i = 0; i < batch; i++) {
            ret = pthread_create(&threads[i], NULL, thread_noop, NULL);
            if (ret != 0) {
                fprintf(stderr, "\n  pthread_create failed after %d threads: %s\n",
                        created + i, strerror(ret));
                batch = i;  /* join only the ones we created */
                break;
            }
            actually_created++;
        }

        /* Join batch */
        for (int i = 0; i < actually_created; i++) {
            pthread_join(threads[i], NULL);
        }

        free(threads);
        created += actually_created;

        if (actually_created < batch) {
            break;  /* creation failed, stop */
        }

        /* Progress indicator */
        if (created % 2000 == 0) {
            printf(".");
            fflush(stdout);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    long long elapsed_us = get_elapsed_us(&start, &end);

    printf(" done.\n");
    return elapsed_us;
}

/* ---------------------------------------------------------------------------
 * Process (fork) benchmark
 * ---------------------------------------------------------------------------*/
static long long bench_processes(int count)
{
    struct timespec start, end;
    int created = 0;

    printf("  Creating and waiting %d processes", count);
    fflush(stdout);

    clock_gettime(CLOCK_MONOTONIC, &start);

    /*
     * Create and wait in batches. Unlike threads, each fork creates
     * a new address space (though Linux uses COW, the overhead of
     * setting up page tables etc. is still significant).
     */
    while (created < count) {
        int batch = BATCH_SIZE;
        if (created + batch > count) {
            batch = count - created;
        }

        pid_t *pids = malloc(sizeof(pid_t) * (size_t)batch);
        if (pids == NULL) {
            perror("malloc");
            break;
        }

        int actually_created = 0;
        for (int i = 0; i < batch; i++) {
            pid_t pid = fork();
            if (pid < 0) {
                fprintf(stderr, "\n  fork failed after %d processes: %s\n",
                        created + i, strerror(errno));
                batch = i;
                break;
            } else if (pid == 0) {
                /* Child: exit immediately (minimal work) */
                _exit(0);
            } else {
                pids[i] = pid;
                actually_created++;
            }
        }

        /* Wait for all children in this batch */
        for (int i = 0; i < actually_created; i++) {
            int status;
            if (waitpid(pids[i], &status, 0) < 0) {
                perror("waitpid");
            }
        }

        free(pids);
        created += actually_created;

        if (actually_created < batch) {
            break;
        }

        if (created % 1000 == 0) {
            printf(".");
            fflush(stdout);
        }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    long long elapsed_us = get_elapsed_us(&start, &end);

    printf(" done.\n");
    return elapsed_us;
}

/* ---------------------------------------------------------------------------
 * Thread with work benchmark
 *
 * More realistic: each thread/process does a small amount of work.
 * ---------------------------------------------------------------------------*/

static void *thread_with_work(void *arg)
{
    (void)arg;
    /* Simulate minimal work: compute something */
    volatile int sum = 0;
    for (int i = 0; i < 100; i++) {
        sum += i;
    }
    return NULL;
}

static long long bench_threads_with_work(int count)
{
    struct timespec start, end;
    int ret;
    int created = 0;

    printf("  Creating %d threads with work", count);
    fflush(stdout);

    clock_gettime(CLOCK_MONOTONIC, &start);

    while (created < count) {
        int batch = BATCH_SIZE;
        if (created + batch > count) {
            batch = count - created;
        }

        pthread_t *threads = malloc(sizeof(pthread_t) * (size_t)batch);
        if (threads == NULL) { perror("malloc"); break; }

        int n = 0;
        for (int i = 0; i < batch; i++) {
            ret = pthread_create(&threads[i], NULL, thread_with_work, NULL);
            if (ret != 0) { batch = i; break; }
            n++;
        }

        for (int i = 0; i < n; i++) {
            pthread_join(threads[i], NULL);
        }

        free(threads);
        created += n;
        if (n < batch) break;

        if (created % 2000 == 0) { printf("."); fflush(stdout); }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    printf(" done.\n");
    return get_elapsed_us(&start, &end);
}

static long long bench_processes_with_work(int count)
{
    struct timespec start, end;
    int created = 0;

    printf("  Creating %d processes with work", count);
    fflush(stdout);

    clock_gettime(CLOCK_MONOTONIC, &start);

    while (created < count) {
        int batch = BATCH_SIZE;
        if (created + batch > count) {
            batch = count - created;
        }

        pid_t *pids = malloc(sizeof(pid_t) * (size_t)batch);
        if (pids == NULL) { perror("malloc"); break; }

        int n = 0;
        for (int i = 0; i < batch; i++) {
            pid_t pid = fork();
            if (pid < 0) { batch = i; break; }
            else if (pid == 0) {
                /* Child: do the same work as the thread */
                volatile int sum = 0;
                for (int j = 0; j < 100; j++) {
                    sum += j;
                }
                _exit(0);
            } else {
                pids[i] = pid;
                n++;
            }
        }

        for (int i = 0; i < n; i++) {
            int status;
            waitpid(pids[i], &status, 0);
        }

        free(pids);
        created += n;
        if (n < batch) break;

        if (created % 1000 == 0) { printf("."); fflush(stdout); }
    }

    clock_gettime(CLOCK_MONOTONIC, &end);
    printf(" done.\n");
    return get_elapsed_us(&start, &end);
}

/* ---------------------------------------------------------------------------
 * Main
 * ---------------------------------------------------------------------------*/
int main(void)
{
    printf("=== Thread vs Process Creation Benchmark ===\n\n");

    /* Check resource limits */
    struct rlimit rlim;
    if (getrlimit(RLIMIT_NPROC, &rlim) == 0) {
        printf("RLIMIT_NPROC: soft=%lu, hard=%lu\n",
               (unsigned long)rlim.rlim_cur,
               (unsigned long)rlim.rlim_max);
    }
    printf("Page size: %ld bytes\n", sysconf(_SC_PAGESIZE));
    printf("CPU cores: %ld\n\n", sysconf(_SC_NPROCESSORS_ONLN));

    /* --- Test 1: Minimal (noop) --- */
    printf("--- Test 1: Minimal (create + exit immediately) ---\n");

    long long thread_us = bench_threads(THREAD_COUNT);
    long long proc_us   = bench_processes(PROCESS_COUNT);

    printf("\n  Threads (%d): %lld us total, %.1f us/thread\n",
           THREAD_COUNT, thread_us, (double)thread_us / THREAD_COUNT);
    printf("  Processes (%d): %lld us total, %.1f us/process\n",
           PROCESS_COUNT, proc_us, (double)proc_us / PROCESS_COUNT);

    double ratio1 = ((double)proc_us / PROCESS_COUNT) /
                    ((double)thread_us / THREAD_COUNT);
    printf("  → Process creation is ~%.1fx slower than thread creation\n", ratio1);

    /* --- Test 2: With work --- */
    printf("\n--- Test 2: With minimal work (100 iterations) ---\n");

    long long thread_work_us = bench_threads_with_work(THREAD_COUNT);
    long long proc_work_us   = bench_processes_with_work(PROCESS_COUNT);

    printf("\n  Threads (%d): %lld us total, %.1f us/thread\n",
           THREAD_COUNT, thread_work_us,
           (double)thread_work_us / THREAD_COUNT);
    printf("  Processes (%d): %lld us total, %.1f us/process\n",
           PROCESS_COUNT, proc_work_us,
           (double)proc_work_us / PROCESS_COUNT);

    double ratio2 = ((double)proc_work_us / PROCESS_COUNT) /
                    ((double)thread_work_us / THREAD_COUNT);
    printf("  → Process creation is ~%.1fx slower than thread creation\n", ratio2);

    /* --- Summary --- */
    printf("\n=== Summary ===\n\n");
    printf("Thread advantages:\n");
    printf("  - Much faster to create and destroy\n");
    printf("  - Shared memory space (no IPC needed)\n");
    printf("  - Lighter context switches (no TLB flush)\n");
    printf("\n");
    printf("Process advantages:\n");
    printf("  - Strong fault isolation (one crash doesn't kill all)\n");
    printf("  - Security isolation (separate address spaces)\n");
    printf("  - No need for synchronization if independent\n");
    printf("\n");
    printf("Coroutine advantages (not benchmarked here):\n");
    printf("  - Even lighter than threads (~KB stack, user-space switching)\n");
    printf("  - Can handle millions of concurrent I/O operations\n");
    printf("  - No kernel involvement in scheduling\n");
    printf("  - But: no true parallelism without multi-threaded runtime\n");

    return 0;
}
