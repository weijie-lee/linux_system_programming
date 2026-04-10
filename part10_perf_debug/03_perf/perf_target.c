/*
 * perf_target.c - CPU-intensive program for perf profiling
 *
 * Contains two matrix multiplication implementations:
 *   1. cache_friendly_multiply  - ijk order (good spatial locality)
 *   2. cache_unfriendly_multiply - ikj with column access (poor locality)
 *
 * Also includes a busy computation loop for perf sampling.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o perf_target perf_target.c -lm
 *
 * Usage:
 *   ./perf_target                    # Run both versions
 *   perf stat ./perf_target          # Hardware counters
 *   perf record -g ./perf_target     # Sample with call graphs
 *   perf report                      # Analyze
 */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Matrix size: large enough to overflow L1 cache but fit in memory.
 * N=512 -> each matrix is 512*512*8 = 2MB (double)
 * L1 cache is typically 32-64KB, L2 is 256KB-1MB */
#define N 512

/* Allocate matrices on the heap (too large for stack) */
static double *mat_a;
static double *mat_b;
static double *mat_c;

/* Access macros for row-major layout */
#define A(i, j)  mat_a[(i) * N + (j)]
#define B(i, j)  mat_b[(i) * N + (j)]
#define C(i, j)  mat_c[(i) * N + (j)]

/* ------------------------------------------------------------------
 * Helper: get time in seconds
 * ------------------------------------------------------------------ */
static double get_time(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* ------------------------------------------------------------------
 * Initialize matrices with random values
 * ------------------------------------------------------------------ */
static void init_matrices(void)
{
    srand(42);
    for (int i = 0; i < N * N; i++) {
        mat_a[i] = (double)(rand() % 100) / 100.0;
        mat_b[i] = (double)(rand() % 100) / 100.0;
    }
}

/* ------------------------------------------------------------------
 * Cache-friendly matrix multiply (ijk order)
 *
 * In row-major layout, accessing B[k][j] with j varying in the
 * inner loop has good spatial locality: consecutive j values
 * access consecutive memory locations.
 *
 * perf should show FEWER cache misses for this version.
 * ------------------------------------------------------------------ */
static void cache_friendly_multiply(void)
{
    memset(mat_c, 0, N * N * sizeof(double));

    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            double sum = 0.0;
            for (int k = 0; k < N; k++) {
                sum += A(i, k) * B(k, j);
            }
            C(i, j) = sum;
        }
    }
}

/* ------------------------------------------------------------------
 * Cache-UNFRIENDLY matrix multiply (column-first access pattern)
 *
 * This version accesses B column-by-column in the inner loop,
 * causing a cache miss on almost every access (stride = N * 8 bytes).
 *
 * perf should show MANY MORE cache misses for this version.
 * ------------------------------------------------------------------ */
static void cache_unfriendly_multiply(void)
{
    memset(mat_c, 0, N * N * sizeof(double));

    /* Intentionally bad access pattern:
     * Inner loop iterates over rows of B (stride = N),
     * causing one cache miss per access for large N. */
    for (int j = 0; j < N; j++) {           /* column first */
        for (int i = 0; i < N; i++) {       /* row second */
            double sum = 0.0;
            for (int k = 0; k < N; k++) {
                /* B(k, j): k varies, j fixed -> column access
                 * Each access jumps N*sizeof(double) bytes */
                sum += A(i, k) * B(k, j);
            }
            C(i, j) = sum;
        }
    }
}

/* ------------------------------------------------------------------
 * Compute-intensive function (shows up clearly in perf report)
 * Uses various math operations to keep the CPU busy.
 * ------------------------------------------------------------------ */
static double heavy_computation(int iterations)
{
    double result = 1.0;

    for (int i = 1; i <= iterations; i++) {
        /* A mix of floating-point operations */
        result += sin((double)i * 0.001) * cos((double)i * 0.002);
        result += sqrt(fabs(result)) * 0.001;

        /* Branch-heavy code (causes branch prediction misses) */
        if (i % 7 == 0) {
            result *= 1.0001;
        } else if (i % 3 == 0) {
            result /= 1.0001;
        } else {
            result += 0.0001;
        }
    }

    return result;
}

/* ------------------------------------------------------------------
 * Array sum with different stride patterns
 * Demonstrates TLB and cache line effects
 * ------------------------------------------------------------------ */
static long array_stride_demo(void)
{
    /* Large array: 16MB */
    size_t array_size = 16 * 1024 * 1024 / sizeof(int);
    int *arr = malloc(array_size * sizeof(int));
    if (!arr) return 0;

    /* Initialize */
    for (size_t i = 0; i < array_size; i++) {
        arr[i] = (int)(i & 0xFF);
    }

    long sum = 0;

    /* Stride-1 access (cache friendly) */
    printf("  Stride-1 access (cache friendly)...\n");
    for (size_t i = 0; i < array_size; i++) {
        sum += arr[i];
    }

    /* Stride-16 access (one access per cache line, 64 bytes / 4 = 16 ints) */
    printf("  Stride-16 access (one per cache line)...\n");
    for (size_t i = 0; i < array_size; i += 16) {
        sum += arr[i];
    }

    /* Stride-1024 access (cache unfriendly, TLB pressure) */
    printf("  Stride-1024 access (TLB pressure)...\n");
    for (size_t i = 0; i < array_size; i += 1024) {
        sum += arr[i];
    }

    /* Random access (worst case for cache and TLB) */
    printf("  Pseudo-random access (worst case)...\n");
    size_t index = 0;
    for (int i = 0; i < 1000000; i++) {
        sum += arr[index % array_size];
        index = (index * 2654435761UL + 1) % array_size; /* LCG */
    }

    free(arr);
    return sum;
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== perf Profiling Target ===\n");
    printf("Matrix size: %d x %d (%.1f MB per matrix)\n",
           N, N, (double)(N * N * sizeof(double)) / (1024 * 1024));
    printf("\n");

    /* Allocate matrices */
    mat_a = malloc(N * N * sizeof(double));
    mat_b = malloc(N * N * sizeof(double));
    mat_c = malloc(N * N * sizeof(double));

    if (!mat_a || !mat_b || !mat_c) {
        fprintf(stderr, "Failed to allocate matrices\n");
        return EXIT_FAILURE;
    }

    /* Test 1: Cache-friendly matrix multiply */
    printf("--- Test 1: Cache-friendly multiply (ijk order) ---\n");
    init_matrices();
    double t1 = get_time();
    cache_friendly_multiply();
    double t2 = get_time();
    printf("  Time: %.3f seconds\n", t2 - t1);
    printf("  C[0][0] = %.6f (checksum)\n\n", C(0, 0));

    /* Test 2: Cache-unfriendly matrix multiply */
    printf("--- Test 2: Cache-unfriendly multiply (column access) ---\n");
    init_matrices();
    t1 = get_time();
    cache_unfriendly_multiply();
    t2 = get_time();
    printf("  Time: %.3f seconds\n", t2 - t1);
    printf("  C[0][0] = %.6f (checksum)\n\n", C(0, 0));

    /* Test 3: Heavy computation */
    printf("--- Test 3: Heavy floating-point computation ---\n");
    t1 = get_time();
    double result = heavy_computation(5000000);
    t2 = get_time();
    printf("  Time: %.3f seconds, result = %.6f\n\n", t2 - t1, result);

    /* Test 4: Array stride patterns */
    printf("--- Test 4: Array stride access patterns ---\n");
    t1 = get_time();
    long sum = array_stride_demo();
    t2 = get_time();
    printf("  Time: %.3f seconds, sum = %ld\n\n", t2 - t1, sum);

    /* Cleanup */
    free(mat_a);
    free(mat_b);
    free(mat_c);

    printf("=== Done ===\n");
    printf("Profile with:\n");
    printf("  perf stat ./perf_target\n");
    printf("  perf stat -e cache-misses,cache-references ./perf_target\n");
    printf("  perf record -g ./perf_target && perf report\n");

    return EXIT_SUCCESS;
}
