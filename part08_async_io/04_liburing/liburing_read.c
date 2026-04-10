/*
 * liburing_read.c - File read using liburing
 *
 * Demonstrates the liburing API for asynchronous file reading:
 *   - io_uring_queue_init / io_uring_queue_exit
 *   - io_uring_get_sqe / io_uring_prep_read / io_uring_prep_readv
 *   - io_uring_submit / io_uring_wait_cqe / io_uring_cqe_seen
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o liburing_read liburing_read.c -luring
 *
 * Usage:
 *   ./liburing_read <file_path>
 *   ./liburing_read /etc/hostname
 *
 * Requires: liburing-dev, Linux 5.1+
 */

#define _GNU_SOURCE
#include <fcntl.h>
#include <liburing.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define QUEUE_DEPTH  8
#define BUF_SIZE     4096

/* Context structure passed through user_data */
struct read_ctx {
    int      id;
    off_t    offset;
    size_t   len;
    char    *buf;
};

/* ------------------------------------------------------------------
 * Demo 1: Simple single-block read
 * ------------------------------------------------------------------ */
static int demo_simple_read(const char *path)
{
    struct io_uring ring;
    int ret;

    printf("--- Demo 1: Simple Read ---\n");

    /* Initialize io_uring with default settings */
    ret = io_uring_queue_init(QUEUE_DEPTH, &ring, 0);
    if (ret < 0) {
        fprintf(stderr, "io_uring_queue_init: %s\n", strerror(-ret));
        return -1;
    }

    /* Open the file */
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("open");
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* Allocate buffer */
    char *buf = calloc(1, BUF_SIZE + 1);
    if (!buf) {
        perror("calloc");
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* Step 1: Get an SQE from the submission ring */
    struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
    if (!sqe) {
        fprintf(stderr, "io_uring_get_sqe: SQ ring full\n");
        free(buf);
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* Step 2: Prepare the read operation */
    io_uring_prep_read(sqe, fd, buf, BUF_SIZE, 0);

    /* Step 3: Set user_data for request identification */
    io_uring_sqe_set_data(sqe, buf);

    /* Step 4: Submit to the kernel */
    ret = io_uring_submit(&ring);
    if (ret < 0) {
        fprintf(stderr, "io_uring_submit: %s\n", strerror(-ret));
        free(buf);
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }
    printf("Submitted %d request(s)\n", ret);

    /* Step 5: Wait for completion */
    struct io_uring_cqe *cqe;
    ret = io_uring_wait_cqe(&ring, &cqe);
    if (ret < 0) {
        fprintf(stderr, "io_uring_wait_cqe: %s\n", strerror(-ret));
        free(buf);
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* Step 6: Process the result */
    if (cqe->res < 0) {
        fprintf(stderr, "Read failed: %s\n", strerror(-cqe->res));
    } else {
        printf("Read %d bytes:\n", cqe->res);
        buf[cqe->res] = '\0';
        printf("%s", buf);
        if (cqe->res > 0 && buf[cqe->res - 1] != '\n')
            printf("\n");
    }

    /* Step 7: Mark the CQE as consumed (advances CQ head) */
    io_uring_cqe_seen(&ring, cqe);

    free(buf);
    close(fd);
    io_uring_queue_exit(&ring);

    return 0;
}

/* ------------------------------------------------------------------
 * Demo 2: Multi-block read with vectored I/O (readv)
 * ------------------------------------------------------------------ */
static int demo_readv(const char *path)
{
    struct io_uring ring;
    int ret;

    printf("\n--- Demo 2: Vectored Read (readv) ---\n");

    ret = io_uring_queue_init(QUEUE_DEPTH, &ring, 0);
    if (ret < 0) {
        fprintf(stderr, "io_uring_queue_init: %s\n", strerror(-ret));
        return -1;
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("open");
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* Prepare scatter buffers */
    #define NR_VECS 3
    char bufs[NR_VECS][128];
    struct iovec iovecs[NR_VECS];

    for (int i = 0; i < NR_VECS; i++) {
        memset(bufs[i], 0, sizeof(bufs[i]));
        iovecs[i].iov_base = bufs[i];
        iovecs[i].iov_len  = sizeof(bufs[i]) - 1;
    }

    struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
    if (!sqe) {
        fprintf(stderr, "SQ ring full\n");
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }

    /* prep_readv: scatter-read into multiple buffers */
    io_uring_prep_readv(sqe, fd, iovecs, NR_VECS, 0);
    io_uring_sqe_set_data(sqe, iovecs);

    ret = io_uring_submit(&ring);
    printf("Submitted readv request (%d iovecs)\n", NR_VECS);

    struct io_uring_cqe *cqe;
    ret = io_uring_wait_cqe(&ring, &cqe);
    if (ret < 0) {
        fprintf(stderr, "wait_cqe: %s\n", strerror(-ret));
        close(fd);
        io_uring_queue_exit(&ring);
        return -1;
    }

    if (cqe->res < 0) {
        fprintf(stderr, "Readv failed: %s\n", strerror(-cqe->res));
    } else {
        printf("Readv returned %d bytes total\n", cqe->res);
        int remaining = cqe->res;
        for (int i = 0; i < NR_VECS && remaining > 0; i++) {
            int chunk = remaining < (int)(sizeof(bufs[i]) - 1)
                        ? remaining : (int)(sizeof(bufs[i]) - 1);
            bufs[i][chunk] = '\0';
            printf("  iovec[%d]: \"%.*s\"\n", i, 40, bufs[i]);
            remaining -= chunk;
        }
    }

    io_uring_cqe_seen(&ring, cqe);

    close(fd);
    io_uring_queue_exit(&ring);

    return 0;
}

/* ------------------------------------------------------------------
 * Demo 3: Multiple concurrent reads with batch submission
 * ------------------------------------------------------------------ */
static int demo_batch_reads(const char *path)
{
    struct io_uring ring;
    int ret;

    printf("\n--- Demo 3: Batch Concurrent Reads ---\n");

    ret = io_uring_queue_init(QUEUE_DEPTH, &ring, 0);
    if (ret < 0) {
        fprintf(stderr, "io_uring_queue_init: %s\n", strerror(-ret));
        return -1;
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        perror("open");
        io_uring_queue_exit(&ring);
        return -1;
    }

    struct stat st;
    fstat(fd, &st);

    /* Submit multiple reads at different offsets */
    #define NUM_READS 3
    struct read_ctx contexts[NUM_READS];
    size_t chunk_size = 64;

    for (int i = 0; i < NUM_READS; i++) {
        contexts[i].id     = i;
        contexts[i].offset = i * (off_t)chunk_size;
        contexts[i].len    = chunk_size;
        contexts[i].buf    = calloc(1, chunk_size + 1);

        if (!contexts[i].buf) {
            perror("calloc");
            /* Cleanup previously allocated buffers */
            for (int j = 0; j < i; j++)
                free(contexts[j].buf);
            close(fd);
            io_uring_queue_exit(&ring);
            return -1;
        }

        struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);
        if (!sqe) {
            fprintf(stderr, "SQ full at request %d\n", i);
            break;
        }

        io_uring_prep_read(sqe, fd, contexts[i].buf,
                           (unsigned)contexts[i].len,
                           contexts[i].offset);
        io_uring_sqe_set_data(sqe, &contexts[i]);
    }

    /* Single submit call sends all SQEs at once - this is the
     * batch submission advantage over POSIX AIO */
    ret = io_uring_submit(&ring);
    printf("Batch submitted %d requests\n", ret);

    /* Reap all completions */
    for (int i = 0; i < NUM_READS; i++) {
        struct io_uring_cqe *cqe;
        ret = io_uring_wait_cqe(&ring, &cqe);
        if (ret < 0) {
            fprintf(stderr, "wait_cqe: %s\n", strerror(-ret));
            break;
        }

        struct read_ctx *ctx = io_uring_cqe_get_data(cqe);
        if (cqe->res < 0) {
            printf("  Request %d (offset %ld): error %s\n",
                   ctx->id, (long)ctx->offset, strerror(-cqe->res));
        } else {
            ctx->buf[cqe->res] = '\0';
            printf("  Request %d (offset %ld): %d bytes -> \"%.32s%s\"\n",
                   ctx->id, (long)ctx->offset, cqe->res,
                   ctx->buf, cqe->res > 32 ? "..." : "");
        }

        io_uring_cqe_seen(&ring, cqe);
    }

    /* Cleanup */
    for (int i = 0; i < NUM_READS; i++)
        free(contexts[i].buf);

    close(fd);
    io_uring_queue_exit(&ring);

    return 0;
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file_path>\n", argv[0]);
        fprintf(stderr, "Example: %s /etc/hostname\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *path = argv[1];
    printf("=== liburing File Read Demo ===\n");
    printf("File: %s\n\n", path);

    if (demo_simple_read(path) < 0)
        return EXIT_FAILURE;

    if (demo_readv(path) < 0)
        return EXIT_FAILURE;

    if (demo_batch_reads(path) < 0)
        return EXIT_FAILURE;

    printf("\n=== Done ===\n");
    return EXIT_SUCCESS;
}
