/*
 * io_uring_raw.c - Raw io_uring file read using syscalls directly
 *
 * This program demonstrates io_uring without liburing, using the raw
 * system calls (io_uring_setup, io_uring_enter) to perform an async
 * file read. It manually manages the SQ/CQ ring buffers.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o io_uring_raw io_uring_raw.c
 *
 * Usage:
 *   echo "Hello io_uring!" > /tmp/io_uring_test.txt
 *   ./io_uring_raw /tmp/io_uring_test.txt
 *
 * Requires: Linux 5.1+
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/io_uring.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define QUEUE_DEPTH  4
#define BUF_SIZE     4096

/* ------------------------------------------------------------------
 * System call wrappers (no glibc wrappers for io_uring syscalls)
 * ------------------------------------------------------------------ */
static int io_uring_setup(unsigned entries, struct io_uring_params *p)
{
    return (int)syscall(__NR_io_uring_setup, entries, p);
}

static int io_uring_enter(int ring_fd, unsigned to_submit,
                          unsigned min_complete, unsigned flags)
{
    return (int)syscall(__NR_io_uring_enter, ring_fd, to_submit,
                        min_complete, flags, NULL, 0);
}

/* ------------------------------------------------------------------
 * Ring buffer management structures
 * ------------------------------------------------------------------ */
struct sq_ring {
    unsigned *head;
    unsigned *tail;
    unsigned *ring_mask;
    unsigned *ring_entries;
    unsigned *flags;
    unsigned *array;       /* SQ index array */
};

struct cq_ring {
    unsigned *head;
    unsigned *tail;
    unsigned *ring_mask;
    unsigned *ring_entries;
    struct io_uring_cqe *cqes;
};

struct io_uring_ctx {
    int                  ring_fd;
    struct sq_ring       sq;
    struct cq_ring       cq;
    struct io_uring_sqe *sqes;      /* SQE array */
    void                *sq_mmap;
    void                *cq_mmap;
    void                *sqe_mmap;
    size_t               sq_mmap_sz;
    size_t               cq_mmap_sz;
    size_t               sqe_mmap_sz;
};

/* ------------------------------------------------------------------
 * Setup the io_uring instance and mmap the ring buffers
 * ------------------------------------------------------------------ */
static int setup_io_uring(struct io_uring_ctx *ctx)
{
    struct io_uring_params params;
    memset(&params, 0, sizeof(params));
    memset(ctx, 0, sizeof(*ctx));

    /* Step 1: Create io_uring instance */
    ctx->ring_fd = io_uring_setup(QUEUE_DEPTH, &params);
    if (ctx->ring_fd < 0) {
        perror("io_uring_setup");
        return -1;
    }

    printf("io_uring created: fd=%d, sq_entries=%u, cq_entries=%u\n",
           ctx->ring_fd, params.sq_entries, params.cq_entries);

    /* Step 2: mmap the SQ ring */
    ctx->sq_mmap_sz = params.sq_off.array +
                      params.sq_entries * sizeof(unsigned);
    ctx->sq_mmap = mmap(NULL, ctx->sq_mmap_sz,
                        PROT_READ | PROT_WRITE,
                        MAP_SHARED | MAP_POPULATE,
                        ctx->ring_fd, IORING_OFF_SQ_RING);
    if (ctx->sq_mmap == MAP_FAILED) {
        perror("mmap sq_ring");
        return -1;
    }

    /* Map SQ ring fields using offsets from params */
    struct sq_ring *sq = &ctx->sq;
    sq->head         = ctx->sq_mmap + params.sq_off.head;
    sq->tail         = ctx->sq_mmap + params.sq_off.tail;
    sq->ring_mask    = ctx->sq_mmap + params.sq_off.ring_mask;
    sq->ring_entries = ctx->sq_mmap + params.sq_off.ring_entries;
    sq->flags        = ctx->sq_mmap + params.sq_off.flags;
    sq->array        = ctx->sq_mmap + params.sq_off.array;

    /* Step 3: mmap the SQE array (separate from the SQ ring) */
    ctx->sqe_mmap_sz = params.sq_entries * sizeof(struct io_uring_sqe);
    ctx->sqe_mmap = mmap(NULL, ctx->sqe_mmap_sz,
                         PROT_READ | PROT_WRITE,
                         MAP_SHARED | MAP_POPULATE,
                         ctx->ring_fd, IORING_OFF_SQES);
    if (ctx->sqe_mmap == MAP_FAILED) {
        perror("mmap sqes");
        return -1;
    }
    ctx->sqes = (struct io_uring_sqe *)ctx->sqe_mmap;

    /* Step 4: mmap the CQ ring
     * Since kernel 5.4, the CQ ring is mapped together with the SQ ring
     * when using IORING_OFF_SQ_RING. For older kernels or clarity,
     * we map it separately. */
    ctx->cq_mmap_sz = params.cq_off.cqes +
                      params.cq_entries * sizeof(struct io_uring_cqe);
    ctx->cq_mmap = mmap(NULL, ctx->cq_mmap_sz,
                        PROT_READ | PROT_WRITE,
                        MAP_SHARED | MAP_POPULATE,
                        ctx->ring_fd, IORING_OFF_CQ_RING);
    if (ctx->cq_mmap == MAP_FAILED) {
        perror("mmap cq_ring");
        return -1;
    }

    /* Map CQ ring fields */
    struct cq_ring *cq = &ctx->cq;
    cq->head         = ctx->cq_mmap + params.cq_off.head;
    cq->tail         = ctx->cq_mmap + params.cq_off.tail;
    cq->ring_mask    = ctx->cq_mmap + params.cq_off.ring_mask;
    cq->ring_entries = ctx->cq_mmap + params.cq_off.ring_entries;
    cq->cqes         = ctx->cq_mmap + params.cq_off.cqes;

    return 0;
}

/* ------------------------------------------------------------------
 * Submit a read request through the SQ ring
 * ------------------------------------------------------------------ */
static int submit_read(struct io_uring_ctx *ctx, int file_fd,
                       void *buf, unsigned len, off_t offset,
                       uint64_t user_data)
{
    struct sq_ring *sq = &ctx->sq;

    unsigned tail = *sq->tail;
    unsigned index = tail & *sq->ring_mask;

    /* Fill the SQE */
    struct io_uring_sqe *sqe = &ctx->sqes[index];
    memset(sqe, 0, sizeof(*sqe));

    sqe->opcode    = IORING_OP_READ;
    sqe->fd        = file_fd;
    sqe->off       = offset;
    sqe->addr      = (unsigned long)buf;
    sqe->len       = len;
    sqe->user_data = user_data;

    /* Update the SQ array: tell the kernel which SQE index to consume */
    sq->array[index] = index;

    /* Memory barrier: ensure SQE writes are visible before updating tail.
     * On x86, a compiler barrier suffices; on ARM, this would be a
     * store-release. We use atomic_store_explicit for portability. */
    atomic_store_explicit((_Atomic unsigned *)sq->tail,
                          tail + 1, memory_order_release);

    printf("Submitted read request: user_data=%lu, offset=%ld, len=%u\n",
           (unsigned long)user_data, (long)offset, len);

    return 0;
}

/* ------------------------------------------------------------------
 * Wait for completion and harvest CQEs
 * ------------------------------------------------------------------ */
static int wait_and_reap(struct io_uring_ctx *ctx, int count)
{
    /* Tell the kernel to submit pending SQEs and wait for completions */
    int ret = io_uring_enter(ctx->ring_fd, count, count,
                             IORING_ENTER_GETEVENTS);
    if (ret < 0) {
        perror("io_uring_enter");
        return -1;
    }

    /* Harvest CQEs from the CQ ring */
    struct cq_ring *cq = &ctx->cq;

    /* Memory barrier: ensure we see the latest tail written by kernel */
    unsigned head = atomic_load_explicit((_Atomic unsigned *)cq->head,
                                         memory_order_acquire);
    unsigned tail = atomic_load_explicit((_Atomic unsigned *)cq->tail,
                                         memory_order_acquire);

    int reaped = 0;
    while (head != tail) {
        unsigned index = head & *cq->ring_mask;
        struct io_uring_cqe *cqe = &cq->cqes[index];

        printf("CQE: user_data=%lu, res=%d",
               (unsigned long)cqe->user_data, cqe->res);

        if (cqe->res < 0) {
            printf(" (error: %s)", strerror(-cqe->res));
        } else {
            printf(" (%d bytes read)", cqe->res);
        }
        printf("\n");

        head++;
        reaped++;
    }

    /* Advance CQ head to mark CQEs as consumed */
    atomic_store_explicit((_Atomic unsigned *)cq->head,
                          head, memory_order_release);

    return reaped;
}

/* ------------------------------------------------------------------
 * Cleanup
 * ------------------------------------------------------------------ */
static void cleanup_io_uring(struct io_uring_ctx *ctx)
{
    if (ctx->sq_mmap && ctx->sq_mmap != MAP_FAILED)
        munmap(ctx->sq_mmap, ctx->sq_mmap_sz);
    if (ctx->cq_mmap && ctx->cq_mmap != MAP_FAILED)
        munmap(ctx->cq_mmap, ctx->cq_mmap_sz);
    if (ctx->sqe_mmap && ctx->sqe_mmap != MAP_FAILED)
        munmap(ctx->sqe_mmap, ctx->sqe_mmap_sz);
    if (ctx->ring_fd >= 0)
        close(ctx->ring_fd);
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file_path>\n", argv[0]);
        fprintf(stderr, "Example:\n");
        fprintf(stderr, "  echo 'Hello io_uring!' > /tmp/test.txt\n");
        fprintf(stderr, "  %s /tmp/test.txt\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *file_path = argv[1];

    printf("=== Raw io_uring File Read Demo ===\n\n");

    /* Open the file to read */
    int file_fd = open(file_path, O_RDONLY);
    if (file_fd < 0) {
        perror("open");
        return EXIT_FAILURE;
    }

    /* Get file size */
    struct stat st;
    if (fstat(file_fd, &st) < 0) {
        perror("fstat");
        close(file_fd);
        return EXIT_FAILURE;
    }
    printf("File: %s (%ld bytes)\n\n", file_path, (long)st.st_size);

    /* Set up io_uring */
    struct io_uring_ctx ctx;
    if (setup_io_uring(&ctx) < 0) {
        close(file_fd);
        return EXIT_FAILURE;
    }

    /* Allocate a read buffer */
    size_t read_sz = (size_t)st.st_size < BUF_SIZE ? (size_t)st.st_size : BUF_SIZE;
    char *buf = calloc(1, read_sz + 1);
    if (!buf) {
        perror("calloc");
        cleanup_io_uring(&ctx);
        close(file_fd);
        return EXIT_FAILURE;
    }

    /* Submit a read request */
    printf("--- Submitting read ---\n");
    if (submit_read(&ctx, file_fd, buf, (unsigned)read_sz, 0,
                    0xDEADBEEF) < 0) {
        free(buf);
        cleanup_io_uring(&ctx);
        close(file_fd);
        return EXIT_FAILURE;
    }

    /* Wait for completion */
    printf("\n--- Waiting for completion ---\n");
    int reaped = wait_and_reap(&ctx, 1);
    if (reaped < 0) {
        free(buf);
        cleanup_io_uring(&ctx);
        close(file_fd);
        return EXIT_FAILURE;
    }

    /* Display the result */
    printf("\n--- Data Read ---\n");
    buf[read_sz] = '\0';
    printf("%s", buf);
    if (read_sz > 0 && buf[read_sz - 1] != '\n') {
        printf("\n");
    }

    /* Demonstrate multiple reads (if file is large enough) */
    if (st.st_size > (off_t)BUF_SIZE) {
        printf("\n--- Submitting second read (offset %d) ---\n", BUF_SIZE);
        char *buf2 = calloc(1, BUF_SIZE + 1);
        if (buf2) {
            submit_read(&ctx, file_fd, buf2, BUF_SIZE, BUF_SIZE, 0xCAFEBABE);
            wait_and_reap(&ctx, 1);
            printf("Second chunk: %.64s...\n", buf2);
            free(buf2);
        }
    }

    /* Cleanup */
    free(buf);
    cleanup_io_uring(&ctx);
    close(file_fd);

    printf("\n=== Done ===\n");
    printf("Key takeaway: raw io_uring requires manual ring management.\n");
    printf("Use liburing in production for a much simpler API.\n");

    return EXIT_SUCCESS;
}
