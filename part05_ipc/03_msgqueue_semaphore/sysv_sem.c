/*
 * sysv_sem.c - System V semaphore demonstration
 *
 * Demonstrates:
 *   1. Creating a semaphore set with semget()
 *   2. Initializing with semctl(SETVAL)
 *   3. P (wait) and V (signal) operations with semop()
 *   4. Producer-consumer synchronization
 *   5. SEM_UNDO for crash safety
 *   6. Cleanup with semctl(IPC_RMID)
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o sysv_sem sysv_sem.c
 * Usage: ./sysv_sem
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

/* Required union for semctl() on some systems */
union semun {
    int              val;
    struct semid_ds *buf;
    unsigned short  *array;
};

/* Semaphore indices in our set */
#define SEM_MUTEX 0   /* binary semaphore for mutual exclusion */
#define SEM_EMPTY 1   /* counting semaphore: empty buffer slots */
#define SEM_FULL  2   /* counting semaphore: full buffer slots  */
#define NUM_SEMS  3

/* Buffer parameters */
#define BUF_SIZE    5
#define NUM_ITEMS   10
#define NUM_PRODUCERS 2
#define NUM_CONSUMERS 2

/* Shared buffer structure (placed in System V shared memory) */
struct shared_buffer {
    int  items[BUF_SIZE];
    int  in;     /* next write position */
    int  out;    /* next read position  */
    int  count;  /* number of items in buffer */
};

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* P (wait/down) operation on a semaphore                              */
/* ------------------------------------------------------------------ */
static void sem_p(int semid, int sem_num)
{
    struct sembuf op = {
        .sem_num = (unsigned short)sem_num,
        .sem_op  = -1,       /* decrement (wait) */
        .sem_flg = SEM_UNDO  /* auto-undo if process dies */
    };

    while (semop(semid, &op, 1) == -1) {
        if (errno == EINTR)
            continue;  /* interrupted by signal, retry */
        die("semop P");
    }
}

/* ------------------------------------------------------------------ */
/* V (signal/up) operation on a semaphore                              */
/* ------------------------------------------------------------------ */
static void sem_v(int semid, int sem_num)
{
    struct sembuf op = {
        .sem_num = (unsigned short)sem_num,
        .sem_op  = +1,       /* increment (signal) */
        .sem_flg = SEM_UNDO
    };

    if (semop(semid, &op, 1) == -1)
        die("semop V");
}

/* ------------------------------------------------------------------ */
/* Producer: produce items and place them in the buffer                */
/* ------------------------------------------------------------------ */
static void producer(int semid, struct shared_buffer *buf, int producer_id,
                     int num_items)
{
    for (int i = 0; i < num_items; i++) {
        int item = producer_id * 1000 + i;  /* unique item value */

        /* Wait for an empty slot */
        sem_p(semid, SEM_EMPTY);

        /* Lock the buffer (mutual exclusion) */
        sem_p(semid, SEM_MUTEX);

        /* Critical section: place item in buffer */
        buf->items[buf->in] = item;
        buf->in = (buf->in + 1) % BUF_SIZE;
        buf->count++;

        printf("  [producer %d] produced item %d (buffer: %d/%d)\n",
               producer_id, item, buf->count, BUF_SIZE);

        /* Unlock the buffer */
        sem_v(semid, SEM_MUTEX);

        /* Signal that a new item is available */
        sem_v(semid, SEM_FULL);

        /* Simulate variable production time */
        usleep((unsigned)(10000 + rand() % 50000));
    }
}

/* ------------------------------------------------------------------ */
/* Consumer: take items from the buffer and consume them               */
/* ------------------------------------------------------------------ */
static void consumer(int semid, struct shared_buffer *buf, int consumer_id,
                     int num_items)
{
    for (int i = 0; i < num_items; i++) {
        /* Wait for an available item */
        sem_p(semid, SEM_FULL);

        /* Lock the buffer (mutual exclusion) */
        sem_p(semid, SEM_MUTEX);

        /* Critical section: take item from buffer */
        int item = buf->items[buf->out];
        buf->out = (buf->out + 1) % BUF_SIZE;
        buf->count--;

        printf("  [consumer %d] consumed item %d (buffer: %d/%d)\n",
               consumer_id, item, buf->count, BUF_SIZE);

        /* Unlock the buffer */
        sem_v(semid, SEM_MUTEX);

        /* Signal that a slot is now empty */
        sem_v(semid, SEM_EMPTY);

        /* Simulate variable consumption time */
        usleep((unsigned)(10000 + rand() % 50000));
    }
}

/* ------------------------------------------------------------------ */
/* Demo: Producer-Consumer with System V semaphores                    */
/* ------------------------------------------------------------------ */
static void demo_producer_consumer(void)
{
    printf("=== Producer-Consumer with System V Semaphores ===\n\n");
    printf("  Buffer size: %d, Producers: %d, Consumers: %d, Items per producer: %d\n\n",
           BUF_SIZE, NUM_PRODUCERS, NUM_CONSUMERS, NUM_ITEMS);

    /*
     * Step 1: Create shared memory for the buffer.
     */
    int shmid = shmget(IPC_PRIVATE, sizeof(struct shared_buffer), IPC_CREAT | 0666);
    if (shmid == -1)
        die("shmget");

    struct shared_buffer *buf = shmat(shmid, NULL, 0);
    if (buf == (void *)-1)
        die("shmat");

    /* Initialize buffer */
    memset(buf, 0, sizeof(*buf));

    /*
     * Step 2: Create semaphore set with 3 semaphores.
     */
    int semid = semget(IPC_PRIVATE, NUM_SEMS, IPC_CREAT | 0666);
    if (semid == -1)
        die("semget");

    /* Initialize semaphore values */
    union semun arg;

    /* SEM_MUTEX = 1 (binary semaphore, initially unlocked) */
    arg.val = 1;
    if (semctl(semid, SEM_MUTEX, SETVAL, arg) == -1)
        die("semctl SETVAL SEM_MUTEX");

    /* SEM_EMPTY = BUF_SIZE (all slots initially empty) */
    arg.val = BUF_SIZE;
    if (semctl(semid, SEM_EMPTY, SETVAL, arg) == -1)
        die("semctl SETVAL SEM_EMPTY");

    /* SEM_FULL = 0 (no items initially) */
    arg.val = 0;
    if (semctl(semid, SEM_FULL, SETVAL, arg) == -1)
        die("semctl SETVAL SEM_FULL");

    printf("  Semaphores initialized: MUTEX=%d, EMPTY=%d, FULL=%d\n\n",
           semctl(semid, SEM_MUTEX, GETVAL),
           semctl(semid, SEM_EMPTY, GETVAL),
           semctl(semid, SEM_FULL, GETVAL));

    /*
     * Step 3: Fork producers and consumers.
     *
     * Total items produced = NUM_PRODUCERS * NUM_ITEMS
     * Total items consumed = NUM_CONSUMERS * items_per_consumer
     * We distribute items evenly among consumers.
     */
    int total_items = NUM_PRODUCERS * NUM_ITEMS;
    int items_per_consumer = total_items / NUM_CONSUMERS;

    pid_t pids[NUM_PRODUCERS + NUM_CONSUMERS];
    int nproc = 0;

    /* Fork producers */
    for (int i = 0; i < NUM_PRODUCERS; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");
        if (pid == 0) {
            srand((unsigned)(getpid() + i));
            producer(semid, buf, i, NUM_ITEMS);
            shmdt(buf);
            _exit(EXIT_SUCCESS);
        }
        pids[nproc++] = pid;
    }

    /* Fork consumers */
    for (int i = 0; i < NUM_CONSUMERS; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");
        if (pid == 0) {
            srand((unsigned)(getpid() + i + 100));
            consumer(semid, buf, i, items_per_consumer);
            shmdt(buf);
            _exit(EXIT_SUCCESS);
        }
        pids[nproc++] = pid;
    }

    /*
     * Step 4: Wait for all children.
     */
    for (int i = 0; i < nproc; i++) {
        int status;
        if (waitpid(pids[i], &status, 0) == -1)
            die("waitpid");
    }

    printf("\n  All producers and consumers finished.\n");
    printf("  Final buffer count: %d (should be 0)\n", buf->count);

    /*
     * Step 5: Cleanup.
     */
    shmdt(buf);
    shmctl(shmid, IPC_RMID, NULL);
    semctl(semid, 0, IPC_RMID);

    printf("  Shared memory and semaphores cleaned up.\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("sysv_sem - System V Semaphore Demonstration\n");
    printf("============================================\n\n");

    demo_producer_consumer();

    printf("\nAll demos completed.\n");
    printf("Tip: Use 'ipcs -s' to list System V semaphore sets.\n");
    printf("     Use 'ipcrm -s <semid>' to remove a leaked set.\n");
    return 0;
}
