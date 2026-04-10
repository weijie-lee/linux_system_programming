/*
 * mmap_shared.c - IPC using MAP_SHARED|MAP_ANONYMOUS between parent and child
 *
 * This program demonstrates:
 *   1. Creating anonymous shared memory with MAP_SHARED|MAP_ANONYMOUS
 *   2. Parent and child processes communicating through shared memory
 *   3. Using atomic operations to safely update shared counters
 *   4. A producer-consumer pattern using shared memory
 *   5. Comparison with pipe-based IPC
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o mmap_shared mmap_shared.c
 * Usage: ./mmap_shared
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <stdatomic.h>
#include <errno.h>
#include <time.h>

/*
 * Part 1: Basic shared memory between parent and child
 */
static void demo_basic_shared(void)
{
    printf("=== Part 1: Basic Shared Memory (Parent <-> Child) ===\n\n");

    /* Create shared anonymous mapping */
    size_t map_size = 4096;
    char *shared = mmap(NULL, map_size,
                        PROT_READ | PROT_WRITE,
                        MAP_SHARED | MAP_ANONYMOUS,
                        -1,     /* fd = -1 for anonymous */
                        0);     /* offset = 0 */

    if (shared == MAP_FAILED) {
        perror("mmap");
        return;
    }

    /* Initialize shared memory */
    memset(shared, 0, map_size);
    strcpy(shared, "Initial message from parent");

    printf("  Shared memory at %p, size %zu\n", (void *)shared, map_size);
    printf("  Initial content: \"%s\"\n\n", shared);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        munmap(shared, map_size);
        return;
    }

    if (pid == 0) {
        /* Child process */
        printf("  [Child PID %d] Reading shared memory: \"%s\"\n", getpid(), shared);

        /* Modify shared memory */
        strcpy(shared, "Message from child process!");
        printf("  [Child] Wrote new message to shared memory.\n");

        /* Also write a number at a fixed offset */
        int *num_ptr = (int *)(shared + 256);
        *num_ptr = 42;

        _exit(0);
    }

    /* Parent waits for child to finish */
    int status;
    waitpid(pid, &status, 0);

    /* Read what child wrote */
    printf("  [Parent] After child exit, shared memory: \"%s\"\n", shared);
    int *num_ptr = (int *)(shared + 256);
    printf("  [Parent] Number at offset 256: %d\n\n", *num_ptr);

    munmap(shared, map_size);
}

/*
 * Part 2: Shared counter with atomic operations
 */
static void demo_atomic_counter(void)
{
    printf("=== Part 2: Shared Atomic Counter (Multiple Children) ===\n\n");

    /* Allocate shared memory for an atomic counter */
    size_t map_size = sizeof(atomic_int);
    atomic_int *counter = mmap(NULL, map_size,
                               PROT_READ | PROT_WRITE,
                               MAP_SHARED | MAP_ANONYMOUS,
                               -1, 0);

    if (counter == MAP_FAILED) {
        perror("mmap");
        return;
    }

    atomic_init(counter, 0);

    int num_children = 5;
    int increments_per_child = 10000;

    printf("  Starting %d children, each incrementing counter %d times\n",
           num_children, increments_per_child);
    printf("  Expected final value: %d\n\n",
           num_children * increments_per_child);

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    /* Fork children */
    for (int i = 0; i < num_children; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            break;
        }

        if (pid == 0) {
            /* Child: increment counter atomically */
            for (int j = 0; j < increments_per_child; j++) {
                atomic_fetch_add(counter, 1);
            }
            _exit(0);
        }
    }

    /* Wait for all children */
    for (int i = 0; i < num_children; i++) {
        wait(NULL);
    }

    clock_gettime(CLOCK_MONOTONIC, &end);

    int final_value = atomic_load(counter);
    double elapsed = (double)(end.tv_sec - start.tv_sec) +
                     (double)(end.tv_nsec - start.tv_nsec) / 1e9;

    printf("  Final counter value: %d\n", final_value);
    printf("  Expected value:      %d\n", num_children * increments_per_child);
    printf("  Correct: %s\n", final_value == num_children * increments_per_child ?
           "YES (atomic operations worked!)" : "NO (race condition!)");
    printf("  Time: %.4f seconds\n\n", elapsed);

    munmap(counter, map_size);
}

/*
 * Part 3: Producer-consumer with shared ring buffer
 */

struct ring_buffer {
    atomic_int read_pos;
    atomic_int write_pos;
    atomic_int done;        /* producer sets this when done */
    int data[1024];         /* ring buffer */
};

#define RING_SIZE 1024
#define RING_MASK (RING_SIZE - 1)

static void demo_producer_consumer(void)
{
    printf("=== Part 3: Producer-Consumer via Shared Ring Buffer ===\n\n");

    size_t map_size = sizeof(struct ring_buffer);
    struct ring_buffer *rb = mmap(NULL, map_size,
                                  PROT_READ | PROT_WRITE,
                                  MAP_SHARED | MAP_ANONYMOUS,
                                  -1, 0);

    if (rb == MAP_FAILED) {
        perror("mmap");
        return;
    }

    atomic_init(&rb->read_pos, 0);
    atomic_init(&rb->write_pos, 0);
    atomic_init(&rb->done, 0);
    memset(rb->data, 0, sizeof(rb->data));

    int num_items = 10000;
    printf("  Producer will write %d items to shared ring buffer.\n", num_items);
    printf("  Consumer will read and verify them.\n\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        munmap(rb, map_size);
        return;
    }

    if (pid == 0) {
        /* Child = Producer */
        for (int i = 0; i < num_items; i++) {
            /* Wait for space (simple spin) */
            int wp, rp;
            do {
                wp = atomic_load(&rb->write_pos);
                rp = atomic_load(&rb->read_pos);
            } while (wp - rp >= RING_SIZE);

            rb->data[wp & RING_MASK] = i + 1;  /* values 1..num_items */
            atomic_store(&rb->write_pos, wp + 1);
        }

        atomic_store(&rb->done, 1);
        _exit(0);
    }

    /* Parent = Consumer */
    int consumed = 0;
    int sum = 0;
    int errors = 0;

    while (1) {
        int rp = atomic_load(&rb->read_pos);
        int wp = atomic_load(&rb->write_pos);

        if (rp < wp) {
            /* Data available */
            int value = rb->data[rp & RING_MASK];
            atomic_store(&rb->read_pos, rp + 1);

            if (value != consumed + 1) {
                errors++;
            }
            sum += value;
            consumed++;
        } else if (atomic_load(&rb->done) && rp >= wp) {
            break;  /* producer done and buffer empty */
        }
        /* else: spin-wait (simple busy-wait, not production-quality) */
    }

    waitpid(pid, NULL, 0);

    /* Verify: sum of 1..n = n*(n+1)/2 */
    int expected_sum = num_items * (num_items + 1) / 2;
    printf("  Consumed: %d items\n", consumed);
    printf("  Sum:      %d (expected: %d)\n", sum, expected_sum);
    printf("  Errors:   %d\n", errors);
    printf("  Result:   %s\n\n",
           (consumed == num_items && sum == expected_sum && errors == 0) ?
           "PASS" : "FAIL");

    munmap(rb, map_size);
}

/*
 * Part 4: Shared struct between parent and child
 */
struct shared_data {
    int     counter;
    double  value;
    char    message[256];
    int     ready;          /* simple flag for synchronization */
};

static void demo_shared_struct(void)
{
    printf("=== Part 4: Shared Struct Between Processes ===\n\n");

    size_t map_size = sizeof(struct shared_data);
    struct shared_data *sd = mmap(NULL, map_size,
                                  PROT_READ | PROT_WRITE,
                                  MAP_SHARED | MAP_ANONYMOUS,
                                  -1, 0);

    if (sd == MAP_FAILED) {
        perror("mmap");
        return;
    }

    /* Initialize */
    sd->counter = 0;
    sd->value = 0.0;
    sd->message[0] = '\0';
    sd->ready = 0;

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        munmap(sd, map_size);
        return;
    }

    if (pid == 0) {
        /* Child: populate the shared struct */
        sd->counter = 42;
        sd->value = 3.14159265358979;
        snprintf(sd->message, sizeof(sd->message),
                 "Hello from child PID %d at %ld",
                 getpid(), (long)time(NULL));

        /* Signal ready (simple approach - not fully safe, for demo only) */
        __sync_synchronize();  /* memory barrier */
        sd->ready = 1;

        _exit(0);
    }

    /* Parent: wait for child to populate */
    printf("  [Parent] Waiting for child to populate shared struct...\n");

    /* Simple spin-wait for ready flag */
    while (!sd->ready) {
        usleep(1000);  /* yield CPU */
    }
    __sync_synchronize();  /* memory barrier */

    waitpid(pid, NULL, 0);

    printf("  [Parent] Shared struct contents:\n");
    printf("    counter: %d\n", sd->counter);
    printf("    value:   %.15f\n", sd->value);
    printf("    message: \"%s\"\n\n", sd->message);

    munmap(sd, map_size);
}

/*
 * Part 5: Compare MAP_SHARED (inherited) vs MAP_PRIVATE (independent)
 */
static void demo_shared_vs_private(void)
{
    printf("=== Part 5: MAP_SHARED vs MAP_PRIVATE After fork ===\n\n");

    /* Create one shared and one private mapping */
    int *shared_val = mmap(NULL, sizeof(int), PROT_READ | PROT_WRITE,
                           MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    int *private_val = mmap(NULL, sizeof(int), PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (shared_val == MAP_FAILED || private_val == MAP_FAILED) {
        perror("mmap");
        return;
    }

    *shared_val = 100;
    *private_val = 100;

    printf("  Before fork: shared=%d, private=%d\n\n", *shared_val, *private_val);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        munmap(shared_val, sizeof(int));
        munmap(private_val, sizeof(int));
        return;
    }

    if (pid == 0) {
        /* Child modifies both */
        *shared_val = 999;
        *private_val = 999;
        printf("  [Child] Set both to 999\n");
        printf("  [Child] shared=%d, private=%d\n", *shared_val, *private_val);
        _exit(0);
    }

    waitpid(pid, NULL, 0);

    printf("\n  [Parent] After child modified both:\n");
    printf("    shared_val  = %d (child's change IS visible - MAP_SHARED)\n",
           *shared_val);
    printf("    private_val = %d (child's change NOT visible - MAP_PRIVATE/COW)\n",
           *private_val);
    printf("\n");

    munmap(shared_val, sizeof(int));
    munmap(private_val, sizeof(int));
}

int main(void)
{
    printf("==================================================\n");
    printf("  Shared Memory IPC via MAP_SHARED|MAP_ANONYMOUS\n");
    printf("==================================================\n\n");

    demo_basic_shared();
    demo_atomic_counter();
    demo_producer_consumer();
    demo_shared_struct();
    demo_shared_vs_private();

    printf("==================================================\n");
    printf("  Key takeaways:\n");
    printf("  - MAP_SHARED|MAP_ANONYMOUS = shared memory IPC\n");
    printf("  - No file needed (fd = -1, offset = 0)\n");
    printf("  - Shared pages survive fork\n");
    printf("  - MAP_PRIVATE pages are COW after fork\n");
    printf("  - Use atomic ops or locks for safety\n");
    printf("  - munmap to release when done\n");
    printf("==================================================\n");

    return EXIT_SUCCESS;
}
