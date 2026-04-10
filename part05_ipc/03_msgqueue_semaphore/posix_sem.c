/*
 * posix_sem.c - POSIX named semaphore demonstration
 *
 * Demonstrates:
 *   1. Creating a named semaphore with sem_open()
 *   2. sem_wait() (P operation) and sem_post() (V operation)
 *   3. Process synchronization using named semaphores
 *   4. Protecting a shared counter accessed by multiple processes
 *   5. sem_getvalue() to query semaphore state
 *   6. Cleanup with sem_close() and sem_unlink()
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o posix_sem posix_sem.c -lrt -lpthread
 * Usage: ./posix_sem
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define SEM_NAME     "/posix_sem_demo"
#define SHM_NAME     "/posix_sem_demo_shm"

#define NUM_CHILDREN   4
#define INCREMENTS     10000

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Robust sem_wait that handles EINTR                                  */
/* ------------------------------------------------------------------ */
static void safe_sem_wait(sem_t *sem)
{
    while (sem_wait(sem) == -1) {
        if (errno == EINTR)
            continue;  /* interrupted by signal, retry */
        die("sem_wait");
    }
}

/* ------------------------------------------------------------------ */
/* Demo 1: Mutex-style synchronization with named semaphore            */
/*                                                                     */
/* Multiple child processes increment a shared counter. Without the    */
/* semaphore, increments would be lost due to race conditions.         */
/* ------------------------------------------------------------------ */
static void demo_named_sem_mutex(void)
{
    printf("=== Demo 1: Named Semaphore as Mutex ===\n\n");

    /* Clean up any leftovers */
    sem_unlink(SEM_NAME);
    shm_unlink(SHM_NAME);

    /*
     * Step 1: Create a named semaphore (initial value = 1 = mutex).
     *
     * The name must start with '/'. On Linux, the semaphore appears
     * as /dev/shm/sem.posix_sem_demo
     */
    sem_t *sem = sem_open(SEM_NAME, O_CREAT | O_EXCL, 0666, 1);
    if (sem == SEM_FAILED)
        die("sem_open");

    int sval;
    sem_getvalue(sem, &sval);
    printf("  Created named semaphore '%s' (initial value=%d)\n", SEM_NAME, sval);

    /*
     * Step 2: Create POSIX shared memory for the counter.
     */
    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd == -1)
        die("shm_open");
    if (ftruncate(fd, sizeof(int)) == -1)
        die("ftruncate");

    int *counter = mmap(NULL, sizeof(int), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (counter == MAP_FAILED)
        die("mmap");
    close(fd);

    *counter = 0;

    int expected = NUM_CHILDREN * INCREMENTS;
    printf("  %d children x %d increments = expected %d\n\n", NUM_CHILDREN, INCREMENTS, expected);

    /*
     * Step 3: Fork child processes.
     */
    pid_t pids[NUM_CHILDREN];

    for (int i = 0; i < NUM_CHILDREN; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");

        if (pid == 0) {
            /*
             * Child: open the same named semaphore by name.
             * (After fork, the child inherits the parent's sem_t*,
             *  but we demonstrate sem_open() for clarity.)
             */
            sem_t *child_sem = sem_open(SEM_NAME, 0);
            if (child_sem == SEM_FAILED)
                die("sem_open (child)");

            for (int j = 0; j < INCREMENTS; j++) {
                safe_sem_wait(child_sem);   /* P: acquire mutex */
                (*counter)++;               /* critical section  */
                sem_post(child_sem);        /* V: release mutex  */
            }

            sem_close(child_sem);
            munmap(counter, sizeof(int));
            _exit(EXIT_SUCCESS);
        }

        pids[i] = pid;
    }

    /* Wait for all children */
    for (int i = 0; i < NUM_CHILDREN; i++) {
        waitpid(pids[i], NULL, 0);
    }

    printf("  Result: counter = %d (expected %d) %s\n",
           *counter, expected,
           *counter == expected ? "CORRECT" : "ERROR!");

    /* Cleanup */
    munmap(counter, sizeof(int));
    shm_unlink(SHM_NAME);
    sem_close(sem);
    sem_unlink(SEM_NAME);

    printf("  Semaphore and shared memory cleaned up.\n");
}

/* ------------------------------------------------------------------ */
/* Demo 2: Turnstile / rendezvous pattern                              */
/*                                                                     */
/* Two processes synchronize: Process A waits for Process B to reach   */
/* a certain point before continuing.                                  */
/* ------------------------------------------------------------------ */
static void demo_rendezvous(void)
{
    printf("\n=== Demo 2: Rendezvous (Synchronization Point) ===\n\n");

    #define SEM_READY_NAME "/posix_sem_ready"

    sem_unlink(SEM_READY_NAME);

    /* Semaphore starts at 0: Process A will block until Process B posts */
    sem_t *sem_ready = sem_open(SEM_READY_NAME, O_CREAT | O_EXCL, 0666, 0);
    if (sem_ready == SEM_FAILED)
        die("sem_open (ready)");

    printf("  Rendezvous semaphore '%s' created (value=0)\n\n", SEM_READY_NAME);

    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* ---- Process B: does some work, then signals readiness ---- */
        sem_t *sem = sem_open(SEM_READY_NAME, 0);
        if (sem == SEM_FAILED)
            die("sem_open (child)");

        printf("  [Process B] Starting preparation work...\n");
        usleep(200000);  /* simulate work */
        printf("  [Process B] Preparation done. Signaling Process A.\n");

        sem_post(sem);   /* V: signal that B is ready */

        sem_close(sem);
        _exit(EXIT_SUCCESS);
    }

    /* ---- Process A: waits for B to be ready ---- */
    printf("  [Process A] Waiting for Process B to be ready...\n");

    safe_sem_wait(sem_ready);  /* P: blocks until B posts */

    printf("  [Process A] Process B is ready! Continuing execution.\n");

    waitpid(pid, NULL, 0);

    sem_close(sem_ready);
    sem_unlink(SEM_READY_NAME);

    printf("  Rendezvous completed.\n");
}

/* ------------------------------------------------------------------ */
/* Demo 3: Counting semaphore - resource pool                          */
/*                                                                     */
/* Simulates a pool of N resources. Multiple processes compete for     */
/* access, but at most N can hold a resource simultaneously.           */
/* ------------------------------------------------------------------ */
static void demo_counting_semaphore(void)
{
    printf("\n=== Demo 3: Counting Semaphore (Resource Pool) ===\n\n");

    #define SEM_POOL_NAME "/posix_sem_pool"
    #define POOL_SIZE      2
    #define NUM_WORKERS    5

    sem_unlink(SEM_POOL_NAME);

    /* Semaphore value = number of available resources */
    sem_t *pool_sem = sem_open(SEM_POOL_NAME, O_CREAT | O_EXCL, 0666, POOL_SIZE);
    if (pool_sem == SEM_FAILED)
        die("sem_open (pool)");

    printf("  Resource pool size: %d, Workers: %d\n\n", POOL_SIZE, NUM_WORKERS);

    pid_t pids[NUM_WORKERS];

    for (int i = 0; i < NUM_WORKERS; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");

        if (pid == 0) {
            sem_t *sem = sem_open(SEM_POOL_NAME, 0);
            if (sem == SEM_FAILED)
                die("sem_open (worker)");

            printf("  [worker %d] Waiting for resource...\n", i);

            safe_sem_wait(sem);  /* acquire resource */

            int sval;
            sem_getvalue(sem, &sval);
            printf("  [worker %d] Acquired resource (remaining: %d). Working...\n",
                   i, sval);

            /* Simulate work */
            usleep((unsigned)(100000 + (i * 50000)));

            printf("  [worker %d] Done. Releasing resource.\n", i);
            sem_post(sem);  /* release resource */

            sem_close(sem);
            _exit(EXIT_SUCCESS);
        }

        pids[i] = pid;
    }

    /* Wait for all workers */
    for (int i = 0; i < NUM_WORKERS; i++) {
        waitpid(pids[i], NULL, 0);
    }

    sem_close(pool_sem);
    sem_unlink(SEM_POOL_NAME);

    printf("\n  All workers finished. Resource pool cleaned up.\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("posix_sem - POSIX Named Semaphore Demonstration\n");
    printf("================================================\n\n");

    demo_named_sem_mutex();
    demo_rendezvous();
    demo_counting_semaphore();

    printf("\nAll demos completed.\n");
    printf("Tip: Named semaphores appear in /dev/shm/ as 'sem.<name>'\n");
    return 0;
}
