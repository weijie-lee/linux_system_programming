/*
 * sysv_shm.c - System V shared memory demonstration
 *
 * Demonstrates:
 *   1. Creating a shared memory segment with shmget()
 *   2. Attaching with shmat() and writing data
 *   3. Fork: child reads data from the same segment
 *   4. Detaching with shmdt()
 *   5. Cleaning up with shmctl(IPC_RMID)
 *   6. Querying segment info with shmctl(IPC_STAT)
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o sysv_shm sysv_shm.c
 * Usage: ./sysv_shm
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/wait.h>
#include <unistd.h>

/* Shared data structure placed in the shared memory segment */
struct shared_data {
    int    counter;
    char   message[256];
    pid_t  writer_pid;
};

#define SHM_SIZE sizeof(struct shared_data)

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Print shared memory segment info via shmctl(IPC_STAT)               */
/* ------------------------------------------------------------------ */
static void print_shm_info(int shmid)
{
    struct shmid_ds info;
    if (shmctl(shmid, IPC_STAT, &info) == -1)
        die("shmctl IPC_STAT");

    printf("  Shared Memory Segment Info:\n");
    printf("    shmid         : %d\n", shmid);
    printf("    size           : %zu bytes\n", info.shm_segsz);
    printf("    # attached     : %lu\n", (unsigned long)info.shm_nattch);
    printf("    creator pid    : %d\n", (int)info.shm_cpid);
    printf("    last op pid    : %d\n", (int)info.shm_lpid);
    printf("    permissions    : 0%o\n", info.shm_perm.mode & 0777);
}

/* ------------------------------------------------------------------ */
/* Demo: System V shared memory parent-child communication             */
/* ------------------------------------------------------------------ */
static void demo_sysv_shm(void)
{
    printf("=== System V Shared Memory Demo ===\n\n");

    /*
     * Step 1: Create a shared memory segment.
     *
     * IPC_PRIVATE means a new unique key is generated automatically.
     * This is convenient for parent-child communication (the child
     * inherits the shmid after fork).
     */
    int shmid = shmget(IPC_PRIVATE, SHM_SIZE, IPC_CREAT | 0666);
    if (shmid == -1)
        die("shmget");

    printf("Step 1: Created shared memory segment (shmid=%d, size=%zu)\n", shmid, SHM_SIZE);
    print_shm_info(shmid);
    printf("\n");

    /*
     * Step 2: Attach the segment to our address space.
     *
     * Passing NULL for shmaddr lets the kernel choose the address.
     * shmat() returns the mapped address.
     */
    struct shared_data *shm = (struct shared_data *)shmat(shmid, NULL, 0);
    if (shm == (void *)-1)
        die("shmat");

    printf("Step 2: Attached shared memory at address %p\n\n", (void *)shm);

    /*
     * Step 3: Parent writes data into shared memory.
     */
    shm->counter = 42;
    shm->writer_pid = getpid();
    snprintf(shm->message, sizeof(shm->message),
             "Hello from parent (PID %d)!", getpid());

    printf("Step 3: Parent wrote data:\n");
    printf("  counter    = %d\n", shm->counter);
    printf("  message    = \"%s\"\n", shm->message);
    printf("  writer_pid = %d\n\n", shm->writer_pid);

    /*
     * Step 4: Fork child to read the shared memory.
     *
     * After fork, the child has the same shm mapping (same virtual
     * address, same physical pages). No copy is made.
     */
    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* ---- Child process ---- */
        printf("Step 4: [child PID %d] Reading shared memory:\n", getpid());
        printf("  counter    = %d\n", shm->counter);
        printf("  message    = \"%s\"\n", shm->message);
        printf("  writer_pid = %d\n", shm->writer_pid);

        /* Child modifies the data */
        shm->counter = 100;
        snprintf(shm->message, sizeof(shm->message),
                 "Modified by child (PID %d)", getpid());
        shm->writer_pid = getpid();

        printf("  [child] Modified counter to %d\n\n", shm->counter);

        /* Detach (not strictly necessary before _exit, but good practice) */
        if (shmdt(shm) == -1)
            die("shmdt (child)");

        _exit(EXIT_SUCCESS);
    }

    /* ---- Parent: wait for child ---- */
    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    /*
     * Step 5: Parent reads the child's modifications.
     *
     * Since both processes share the same physical memory, the parent
     * sees the changes made by the child.
     */
    printf("Step 5: [parent] Reading data after child modified it:\n");
    printf("  counter    = %d\n", shm->counter);
    printf("  message    = \"%s\"\n", shm->message);
    printf("  writer_pid = %d\n\n", shm->writer_pid);

    /* Query segment info again (nattch should be 1 now) */
    print_shm_info(shmid);
    printf("\n");

    /*
     * Step 6: Detach and destroy.
     */
    if (shmdt(shm) == -1)
        die("shmdt (parent)");
    printf("Step 6: Detached shared memory\n");

    /* Mark segment for removal. It will be destroyed when nattch reaches 0. */
    if (shmctl(shmid, IPC_RMID, NULL) == -1)
        die("shmctl IPC_RMID");
    printf("  Marked segment for removal (IPC_RMID)\n");
}

/* ------------------------------------------------------------------ */
/* Demo: Using ftok() for key generation                               */
/* ------------------------------------------------------------------ */
static void demo_ftok(void)
{
    printf("\n=== ftok() Key Generation Demo ===\n\n");

    /*
     * ftok() generates a key based on a pathname and a project id.
     * This allows unrelated processes to agree on a key without
     * hardcoding it.
     */
    key_t key = ftok("/tmp", 'A');
    if (key == -1)
        die("ftok");

    printf("  ftok(\"/tmp\", 'A') = 0x%08x\n", key);

    /*
     * In practice, both the server and client would call:
     *   key_t key = ftok("/tmp", 'A');
     *   int shmid = shmget(key, size, ...);
     * to access the same shared memory segment.
     */

    /* Create a segment with this key */
    int shmid = shmget(key, 64, IPC_CREAT | IPC_EXCL | 0666);
    if (shmid == -1) {
        if (errno == EEXIST) {
            printf("  Segment with key 0x%08x already exists (from a previous run).\n", key);
            printf("  Use 'ipcrm -M 0x%08x' to remove it.\n", key);
            /* Try to get the existing one and remove it */
            shmid = shmget(key, 0, 0);
            if (shmid != -1) {
                shmctl(shmid, IPC_RMID, NULL);
                printf("  Cleaned up existing segment.\n");
            }
            return;
        }
        die("shmget (ftok demo)");
    }

    printf("  Created segment with key=0x%08x, shmid=%d\n", key, shmid);

    /* Clean up */
    shmctl(shmid, IPC_RMID, NULL);
    printf("  Cleaned up.\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("sysv_shm - System V Shared Memory Demonstration\n");
    printf("================================================\n\n");

    demo_sysv_shm();
    demo_ftok();

    printf("\nAll demos completed.\n");
    printf("Tip: Use 'ipcs -m' to list System V shared memory segments.\n");
    printf("     Use 'ipcrm -m <shmid>' to remove a leaked segment.\n");
    return 0;
}
