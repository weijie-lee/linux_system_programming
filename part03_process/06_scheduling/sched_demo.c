/*
 * sched_demo.c - Process scheduling demonstration
 *
 * Demonstrates:
 *   1. Getting/setting scheduling policy and priority
 *   2. Nice value manipulation with getpriority/setpriority
 *   3. Querying scheduling priority ranges
 *   4. CPU affinity (binding to specific CPUs)
 *   5. Measuring scheduling behavior differences
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o sched_demo sched_demo.c
 *
 * Usage:
 *   ./sched_demo           # normal user (some operations require root)
 *   sudo ./sched_demo      # root for full functionality
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sched.h>
#include <time.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>

/*
 * policy_name - Return a human-readable name for a scheduling policy.
 */
static const char *policy_name(int policy)
{
    switch (policy) {
    case SCHED_OTHER:    return "SCHED_OTHER (CFS)";
    case SCHED_FIFO:     return "SCHED_FIFO";
    case SCHED_RR:       return "SCHED_RR";
#ifdef SCHED_BATCH
    case SCHED_BATCH:    return "SCHED_BATCH";
#endif
#ifdef SCHED_IDLE
    case SCHED_IDLE:     return "SCHED_IDLE";
#endif
#ifdef SCHED_DEADLINE
    case SCHED_DEADLINE: return "SCHED_DEADLINE";
#endif
    default:             return "UNKNOWN";
    }
}

/*
 * print_separator - Print a visual separator.
 */
static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/*
 * demo_current_scheduling - Show current scheduling info for this process.
 */
static void demo_current_scheduling(void)
{
    print_separator("Current Scheduling Info");

    pid_t pid = getpid();
    printf("PID: %d\n\n", pid);

    /* Get current scheduling policy */
    int policy = sched_getscheduler(pid);
    if (policy == -1) {
        perror("sched_getscheduler");
        return;
    }
    printf("  Scheduling policy: %s (%d)\n", policy_name(policy), policy);

    /* Get current scheduling parameters */
    struct sched_param sp;
    if (sched_getparam(pid, &sp) == -1) {
        perror("sched_getparam");
        return;
    }
    printf("  Scheduling priority: %d\n", sp.sched_priority);

    /* Get nice value */
    errno = 0;
    int nice_val = getpriority(PRIO_PROCESS, (id_t)pid);
    if (nice_val == -1 && errno != 0) {
        perror("getpriority");
    } else {
        printf("  Nice value: %d\n", nice_val);
    }

    /* Get time quantum (for SCHED_RR) */
    struct timespec ts;
    if (sched_rr_get_interval(pid, &ts) == 0) {
        printf("  RR time quantum: %ld.%09ld seconds\n",
               (long)ts.tv_sec, ts.tv_nsec);
    }
}

/*
 * demo_priority_ranges - Show the valid priority ranges for each policy.
 */
static void demo_priority_ranges(void)
{
    print_separator("Priority Ranges");

    int policies[] = {
        SCHED_OTHER, SCHED_FIFO, SCHED_RR,
#ifdef SCHED_BATCH
        SCHED_BATCH,
#endif
#ifdef SCHED_IDLE
        SCHED_IDLE,
#endif
    };
    int num_policies = (int)(sizeof(policies) / sizeof(policies[0]));

    printf("  %-25s  Min  Max\n", "Policy");
    printf("  %-25s  ---  ---\n", "------");

    for (int i = 0; i < num_policies; i++) {
        int min_prio = sched_get_priority_min(policies[i]);
        int max_prio = sched_get_priority_max(policies[i]);

        if (min_prio == -1 || max_prio == -1) {
            printf("  %-25s  (error)\n", policy_name(policies[i]));
            continue;
        }

        printf("  %-25s  %-3d  %-3d\n",
               policy_name(policies[i]), min_prio, max_prio);
    }

    printf("\n  Note: SCHED_OTHER uses nice values (-20 to +19) instead of\n");
    printf("        sched_priority. Its sched_priority must be 0.\n");
}

/*
 * demo_nice_value - Demonstrate nice value manipulation.
 */
static void demo_nice_value(void)
{
    print_separator("Nice Value Manipulation");

    /* Fork a child to manipulate its nice value without affecting parent */
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child process */
        printf("[Child PID=%d] Original nice value: ", getpid());

        errno = 0;
        int nice_val = getpriority(PRIO_PROCESS, 0);
        if (nice_val == -1 && errno != 0) {
            perror("getpriority");
            _exit(EXIT_FAILURE);
        }
        printf("%d\n", nice_val);

        /* Increase nice value (lower priority) - any user can do this */
        printf("[Child] Calling nice(5) to lower priority...\n");
        errno = 0;
        int new_nice = nice(5);
        if (new_nice == -1 && errno != 0) {
            perror("nice(5)");
        } else {
            printf("[Child] Nice value after nice(5): %d\n", new_nice);
        }

        /* Try to increase nice again */
        printf("[Child] Calling nice(5) again...\n");
        errno = 0;
        new_nice = nice(5);
        if (new_nice == -1 && errno != 0) {
            perror("nice(5)");
        } else {
            printf("[Child] Nice value after second nice(5): %d\n", new_nice);
        }

        /* Try to decrease nice value (increase priority) - needs root */
        printf("[Child] Trying setpriority to nice=-5 (may need root)...\n");
        if (setpriority(PRIO_PROCESS, 0, -5) == -1) {
            printf("[Child] setpriority(-5) failed: %s\n", strerror(errno));
            printf("[Child] (This is expected for non-root users)\n");
        } else {
            errno = 0;
            nice_val = getpriority(PRIO_PROCESS, 0);
            printf("[Child] Nice value after setpriority(-5): %d\n", nice_val);
        }

        _exit(EXIT_SUCCESS);
    }

    waitpid(pid, NULL, 0);
}

/*
 * demo_set_scheduler - Demonstrate changing scheduling policy.
 *                      Requires root for real-time policies.
 */
static void demo_set_scheduler(void)
{
    print_separator("Set Scheduling Policy (requires root for RT)");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] Attempting to set scheduling policies...\n\n",
               getpid());

        /* Try SCHED_FIFO with priority 10 */
        struct sched_param sp;
        sp.sched_priority = 10;

        printf("  Trying SCHED_FIFO (priority 10)...\n");
        if (sched_setscheduler(0, SCHED_FIFO, &sp) == -1) {
            printf("    Failed: %s\n", strerror(errno));
            if (errno == EPERM) {
                printf("    (Need root or CAP_SYS_NICE capability)\n");
            }
        } else {
            int p = sched_getscheduler(0);
            struct sched_param current_sp;
            sched_getparam(0, &current_sp);
            printf("    Success! Policy: %s, Priority: %d\n",
                   policy_name(p), current_sp.sched_priority);

            /* Get RR interval (applicable to SCHED_RR, but let's check) */
            struct timespec ts;
            if (sched_rr_get_interval(0, &ts) == 0) {
                printf("    Time quantum: %ld.%09ld s\n",
                       (long)ts.tv_sec, ts.tv_nsec);
            }
        }

        /* Try SCHED_RR with priority 20 */
        sp.sched_priority = 20;
        printf("\n  Trying SCHED_RR (priority 20)...\n");
        if (sched_setscheduler(0, SCHED_RR, &sp) == -1) {
            printf("    Failed: %s\n", strerror(errno));
        } else {
            int p = sched_getscheduler(0);
            struct sched_param current_sp;
            sched_getparam(0, &current_sp);
            printf("    Success! Policy: %s, Priority: %d\n",
                   policy_name(p), current_sp.sched_priority);

            struct timespec ts;
            if (sched_rr_get_interval(0, &ts) == 0) {
                printf("    RR time quantum: %ld.%09ld s\n",
                       (long)ts.tv_sec, ts.tv_nsec);
            }
        }

#ifdef SCHED_BATCH
        /* Try SCHED_BATCH (doesn't require root) */
        sp.sched_priority = 0;  /* SCHED_BATCH requires priority 0 */
        printf("\n  Trying SCHED_BATCH (priority 0)...\n");
        if (sched_setscheduler(0, SCHED_BATCH, &sp) == -1) {
            printf("    Failed: %s\n", strerror(errno));
        } else {
            printf("    Success! Policy: %s\n",
                   policy_name(sched_getscheduler(0)));
        }
#endif

        /* Restore to SCHED_OTHER */
        sp.sched_priority = 0;
        sched_setscheduler(0, SCHED_OTHER, &sp);

        _exit(EXIT_SUCCESS);
    }

    waitpid(pid, NULL, 0);
}

/*
 * demo_cpu_affinity - Demonstrate CPU affinity (binding to specific CPUs).
 */
static void demo_cpu_affinity(void)
{
    print_separator("CPU Affinity");

    /* Get number of CPUs */
    long num_cpus = sysconf(_SC_NPROCESSORS_ONLN);
    printf("  Online CPUs: %ld\n\n", num_cpus);

    /* Get current affinity */
    cpu_set_t current_set;
    CPU_ZERO(&current_set);

    if (sched_getaffinity(0, sizeof(current_set), &current_set) == -1) {
        perror("sched_getaffinity");
        return;
    }

    printf("  Current affinity mask: ");
    for (long i = 0; i < num_cpus && i < 64; i++) {
        if (CPU_ISSET((int)i, &current_set)) {
            printf("%ld ", i);
        }
    }
    printf("\n");
    printf("  Number of CPUs in set: %d\n", CPU_COUNT(&current_set));

    /* Try to bind to CPU 0 only */
    if (num_cpus >= 1) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            return;
        }

        if (pid == 0) {
            cpu_set_t new_set;
            CPU_ZERO(&new_set);
            CPU_SET(0, &new_set);  /* Only CPU 0 */

            printf("\n  [Child] Setting affinity to CPU 0 only...\n");
            if (sched_setaffinity(0, sizeof(new_set), &new_set) == -1) {
                printf("  [Child] sched_setaffinity failed: %s\n",
                       strerror(errno));
            } else {
                /* Verify */
                cpu_set_t verify_set;
                CPU_ZERO(&verify_set);
                sched_getaffinity(0, sizeof(verify_set), &verify_set);

                printf("  [Child] New affinity mask: ");
                for (long i = 0; i < num_cpus && i < 64; i++) {
                    if (CPU_ISSET((int)i, &verify_set)) {
                        printf("%ld ", i);
                    }
                }
                printf("\n");

                /* Show which CPU we're actually running on */
                int cpu = sched_getcpu();
                if (cpu >= 0) {
                    printf("  [Child] Currently running on CPU: %d\n", cpu);
                }
            }

            _exit(EXIT_SUCCESS);
        }

        waitpid(pid, NULL, 0);
    }
}

/*
 * demo_scheduling_measurement - Measure how scheduling affects CPU time
 *                                distribution between processes with
 *                                different nice values.
 */
static void demo_scheduling_measurement(void)
{
    print_separator("Scheduling Behavior Measurement");

    printf("  Creating two children with different nice values.\n");
    printf("  Each child counts iterations for ~2 seconds.\n");
    printf("  The child with lower nice (higher priority) should get more CPU.\n\n");

    /* We need a shared way to start both at the same time */
    pid_t child_nice0, child_nice10;

    child_nice0 = fork();
    if (child_nice0 < 0) {
        perror("fork");
        return;
    }

    if (child_nice0 == 0) {
        /* Child with nice 0 (default priority) */
        volatile unsigned long count = 0;
        struct timespec start, now;

        clock_gettime(CLOCK_MONOTONIC, &start);

        /* Count for approximately 2 seconds */
        do {
            count++;
            if (count % 1000000 == 0) {
                clock_gettime(CLOCK_MONOTONIC, &now);
            }
        } while ((now.tv_sec - start.tv_sec) < 2);

        printf("  [Nice  0] PID=%d iterations: %lu\n", getpid(), count);
        _exit(EXIT_SUCCESS);
    }

    child_nice10 = fork();
    if (child_nice10 < 0) {
        perror("fork");
        waitpid(child_nice0, NULL, 0);
        return;
    }

    if (child_nice10 == 0) {
        /* Child with nice 10 (lower priority) */
        errno = 0;
        if (nice(10) == -1 && errno != 0) {
            perror("nice(10)");
        }

        volatile unsigned long count = 0;
        struct timespec start, now;

        clock_gettime(CLOCK_MONOTONIC, &start);

        /* Count for approximately 2 seconds */
        do {
            count++;
            if (count % 1000000 == 0) {
                clock_gettime(CLOCK_MONOTONIC, &now);
            }
        } while ((now.tv_sec - start.tv_sec) < 2);

        printf("  [Nice 10] PID=%d iterations: %lu\n", getpid(), count);
        _exit(EXIT_SUCCESS);
    }

    /* Wait for both children */
    waitpid(child_nice0, NULL, 0);
    waitpid(child_nice10, NULL, 0);

    printf("\n  Note: On multi-core systems, both may get similar counts\n");
    printf("  since they can run on different CPUs simultaneously.\n");
    printf("  Use 'taskset -c 0 ./sched_demo' to pin to one CPU\n");
    printf("  for a more visible difference.\n");
}

/*
 * demo_sched_yield - Demonstrate voluntarily yielding the CPU.
 */
static void demo_sched_yield(void)
{
    print_separator("sched_yield()");

    printf("  sched_yield() voluntarily gives up the CPU.\n");
    printf("  For SCHED_OTHER: moves to the end of the ready queue.\n");
    printf("  For SCHED_RR:    gives remainder of time slice to next process.\n");
    printf("  For SCHED_FIFO:  same as RR.\n\n");

    struct timespec start, end;

    /* Measure the cost of sched_yield */
    clock_gettime(CLOCK_MONOTONIC, &start);

    int iterations = 10000;
    for (int i = 0; i < iterations; i++) {
        sched_yield();
    }

    clock_gettime(CLOCK_MONOTONIC, &end);

    long elapsed_ns = (end.tv_sec - start.tv_sec) * 1000000000L +
                      (end.tv_nsec - start.tv_nsec);

    printf("  %d sched_yield() calls took: %ld ns\n", iterations, elapsed_ns);
    printf("  Average per yield: %ld ns\n", elapsed_ns / iterations);
    printf("\n  Note: sched_yield() should rarely be used in production.\n");
    printf("  Prefer proper synchronization (mutexes, condition variables).\n");
}

int main(void)
{
    printf("=== Process Scheduling Demo ===\n");
    printf("PID: %d, UID: %d%s\n", getpid(), getuid(),
           getuid() == 0 ? " (root - full access)" : " (non-root - limited)");

    demo_current_scheduling();
    demo_priority_ranges();
    demo_nice_value();
    demo_set_scheduler();
    demo_cpu_affinity();
    demo_scheduling_measurement();
    demo_sched_yield();

    printf("\n=== Summary ===\n");
    printf("  SCHED_OTHER: default CFS, uses nice (-20 to +19)\n");
    printf("  SCHED_FIFO:  real-time FIFO, priority 1-99, needs root\n");
    printf("  SCHED_RR:    real-time round-robin, priority 1-99, needs root\n");
    printf("  SCHED_BATCH: batch processing, reduced preemption\n");
    printf("  SCHED_IDLE:  lowest priority, only when CPU is idle\n");
    printf("\n  WARNING: Misconfigured real-time processes can freeze your system!\n");
    printf("  Always test RT scheduling with care.\n");

    return EXIT_SUCCESS;
}
