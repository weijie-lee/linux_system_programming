/*
 * posix_shm.c - POSIX shared memory demonstration
 *
 * Demonstrates:
 *   1. Creating shared memory with shm_open()
 *   2. Setting size with ftruncate()
 *   3. Memory-mapping with mmap()
 *   4. Parent-child communication through shared memory
 *   5. Using a POSIX process-shared mutex for synchronization
 *   6. Cleanup with munmap() and shm_unlink()
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o posix_shm posix_shm.c -lrt -lpthread
 * Usage: ./posix_shm
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define SHM_NAME "/posix_shm_demo"

/* Shared data structure placed in the POSIX shared memory object */
struct shared_region {
    pthread_mutex_t mutex;   /* process-shared mutex for synchronization */
    int             counter;
    char            message[256];
    pid_t           last_writer;
};

#define SHM_SIZE sizeof(struct shared_region)

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    /* Best-effort cleanup */
    shm_unlink(SHM_NAME);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Initialize a process-shared mutex in the shared region              */
/* ------------------------------------------------------------------ */
static void init_shared_mutex(pthread_mutex_t *mtx)
{
    pthread_mutexattr_t attr;

    if (pthread_mutexattr_init(&attr) != 0)
        die("pthread_mutexattr_init");

    /* PTHREAD_PROCESS_SHARED allows the mutex to work across processes */
    if (pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED) != 0)
        die("pthread_mutexattr_setpshared");

    if (pthread_mutex_init(mtx, &attr) != 0)
        die("pthread_mutex_init");

    pthread_mutexattr_destroy(&attr);
}

/* ------------------------------------------------------------------ */
/* Demo 1: Basic POSIX shared memory with parent-child                 */
/* ------------------------------------------------------------------ */
static void demo_basic_posix_shm(void)
{
    printf("=== Demo 1: Basic POSIX Shared Memory ===\n\n");

    /*
     * Step 1: Create the shared memory object.
     *
     * shm_open() creates a file in /dev/shm/ (Linux-specific).
     * O_CREAT | O_EXCL ensures we create a new one (fail if exists).
     */
    /* First, remove any leftover from previous runs */
    shm_unlink(SHM_NAME);

    int fd = shm_open(SHM_NAME, O_CREAT | O_EXCL | O_RDWR, 0666);
    if (fd == -1)
        die("shm_open");

    printf("Step 1: Created shared memory object '%s' (fd=%d)\n", SHM_NAME, fd);

    /*
     * Step 2: Set the size with ftruncate().
     *
     * Newly created shared memory objects have size 0.
     * We must set the size before mapping.
     */
    if (ftruncate(fd, (off_t)SHM_SIZE) == -1)
        die("ftruncate");

    printf("Step 2: Set size to %zu bytes\n", SHM_SIZE);

    /*
     * Step 3: Map into our address space.
     */
    struct shared_region *shm = mmap(NULL, SHM_SIZE,
                                     PROT_READ | PROT_WRITE,
                                     MAP_SHARED, fd, 0);
    if (shm == MAP_FAILED)
        die("mmap");

    printf("Step 3: Mapped at address %p\n", (void *)shm);

    /* We can close fd now - the mapping keeps the object alive */
    close(fd);

    /*
     * Step 4: Initialize shared data.
     */
    init_shared_mutex(&shm->mutex);
    shm->counter = 0;
    snprintf(shm->message, sizeof(shm->message), "(empty)");
    shm->last_writer = 0;

    printf("Step 4: Initialized shared data (counter=0)\n\n");

    /* Verify the file exists in /dev/shm */
    printf("  Shared memory visible in filesystem:\n");
    printf("  $ ls -la /dev/shm%s\n", SHM_NAME);

    struct stat st;
    char path[256];
    snprintf(path, sizeof(path), "/dev/shm%s", SHM_NAME);
    if (stat(path, &st) == 0) {
        printf("    size: %ld bytes, mode: 0%o\n\n", (long)st.st_size, st.st_mode & 0777);
    }

    /*
     * Step 5: Fork child processes to increment the counter.
     *
     * Each child increments the counter 1000 times with mutex protection.
     */
    #define NUM_CHILDREN  4
    #define INCREMENTS    1000

    printf("Step 5: Forking %d children, each incrementing counter %d times\n",
           NUM_CHILDREN, INCREMENTS);

    pid_t children[NUM_CHILDREN];

    for (int i = 0; i < NUM_CHILDREN; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");

        if (pid == 0) {
            /* ---- Child process ---- */
            for (int j = 0; j < INCREMENTS; j++) {
                pthread_mutex_lock(&shm->mutex);
                shm->counter++;
                shm->last_writer = getpid();
                pthread_mutex_unlock(&shm->mutex);
            }

            /* Write a final message */
            pthread_mutex_lock(&shm->mutex);
            snprintf(shm->message, sizeof(shm->message),
                     "Last write by child %d (PID %d)", i, getpid());
            pthread_mutex_unlock(&shm->mutex);

            /* Unmap (good practice, though _exit would clean up) */
            munmap(shm, SHM_SIZE);
            _exit(EXIT_SUCCESS);
        }

        children[i] = pid;
    }

    /* ---- Parent: wait for all children ---- */
    for (int i = 0; i < NUM_CHILDREN; i++) {
        int status;
        if (waitpid(children[i], &status, 0) == -1)
            die("waitpid");
    }

    /*
     * Step 6: Read final state.
     *
     * With mutex synchronization, the counter should be exactly
     * NUM_CHILDREN * INCREMENTS.
     */
    int expected = NUM_CHILDREN * INCREMENTS;
    printf("\nStep 6: Results after all children completed:\n");
    printf("  counter      = %d (expected %d) %s\n",
           shm->counter, expected,
           shm->counter == expected ? "✓ CORRECT" : "✗ RACE CONDITION!");
    printf("  message      = \"%s\"\n", shm->message);
    printf("  last_writer  = PID %d\n\n", shm->last_writer);

    /*
     * Step 7: Cleanup.
     */
    pthread_mutex_destroy(&shm->mutex);

    if (munmap(shm, SHM_SIZE) == -1)
        die("munmap");
    printf("Step 7: Unmapped shared memory\n");

    if (shm_unlink(SHM_NAME) == -1)
        die("shm_unlink");
    printf("  Unlinked '%s'\n", SHM_NAME);
}

/* ------------------------------------------------------------------ */
/* Demo 2: Demonstrate race condition without synchronization          */
/* ------------------------------------------------------------------ */
static void demo_race_condition(void)
{
    printf("\n=== Demo 2: Race Condition Without Synchronization ===\n\n");

    shm_unlink(SHM_NAME);

    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (fd == -1)
        die("shm_open");

    /* Just need a single int for this demo */
    size_t size = sizeof(int);
    if (ftruncate(fd, (off_t)size) == -1)
        die("ftruncate");

    int *counter = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (counter == MAP_FAILED)
        die("mmap");
    close(fd);

    *counter = 0;

    #define RACE_CHILDREN   4
    #define RACE_INCREMENTS 100000

    int expected = RACE_CHILDREN * RACE_INCREMENTS;
    printf("  %d children x %d increments = expected %d\n",
           RACE_CHILDREN, RACE_INCREMENTS, expected);
    printf("  NO synchronization - expecting race condition...\n\n");

    pid_t pids[RACE_CHILDREN];
    for (int i = 0; i < RACE_CHILDREN; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");
        if (pid == 0) {
            /*
             * Deliberately NO mutex. The read-modify-write of counter++
             * is not atomic, so increments will be lost.
             */
            for (int j = 0; j < RACE_INCREMENTS; j++) {
                (*counter)++;
            }
            munmap(counter, size);
            _exit(EXIT_SUCCESS);
        }
        pids[i] = pid;
    }

    for (int i = 0; i < RACE_CHILDREN; i++) {
        waitpid(pids[i], NULL, 0);
    }

    printf("  Final counter = %d (expected %d)\n", *counter, expected);
    if (*counter != expected) {
        printf("  Lost %d increments due to race condition!\n",
               expected - *counter);
    } else {
        printf("  (Got lucky this time - race conditions are non-deterministic)\n");
    }

    munmap(counter, size);
    shm_unlink(SHM_NAME);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("posix_shm - POSIX Shared Memory Demonstration\n");
    printf("==============================================\n\n");

    demo_basic_posix_shm();
    demo_race_condition();

    printf("\nAll demos completed.\n");
    printf("Tip: Use 'ls -la /dev/shm/' to see POSIX shared memory objects.\n");
    return 0;
}
