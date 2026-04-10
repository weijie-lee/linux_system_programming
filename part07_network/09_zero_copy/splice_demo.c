/*
 * splice_demo.c - File server using splice() for zero-copy transfer via pipe
 *
 * Uses splice() to transfer data from a file to a socket through a kernel pipe
 * without any CPU-involved memory copies. The pipe acts as a conduit for
 * passing page references between the file and socket buffer.
 *
 * Usage: ./splice_demo <port> <file_path>
 * Example: ./splice_demo 9000 /tmp/testfile
 * Receive: nc 127.0.0.1 9000 > /tmp/received
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o splice_demo splice_demo.c
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>

#define BACKLOG       5
#define PIPE_BUF_SIZE (64 * 1024)  /* transfer chunk size */

static off_t get_file_size(int fd)
{
    struct stat st;
    if (fstat(fd, &st) < 0) return -1;
    return st.st_size;
}

static double get_elapsed_ms(struct timespec *start, struct timespec *end)
{
    double sec  = (double)(end->tv_sec  - start->tv_sec);
    double nsec = (double)(end->tv_nsec - start->tv_nsec);
    return sec * 1000.0 + nsec / 1000000.0;
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <port> <file_path>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: invalid port '%s'\n", argv[1]);
        return EXIT_FAILURE;
    }

    const char *file_path = argv[2];

    signal(SIGPIPE, SIG_IGN);

    /* Open file */
    int file_fd = open(file_path, O_RDONLY);
    if (file_fd < 0) {
        perror("open(file)");
        return EXIT_FAILURE;
    }

    off_t file_size = get_file_size(file_fd);
    if (file_size < 0) {
        close(file_fd);
        return EXIT_FAILURE;
    }

    printf("File: %s (%ld bytes / %.2f MB)\n",
           file_path, (long)file_size, (double)file_size / (1024.0 * 1024.0));

    /* Create listening socket */
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        close(file_fd);
        return EXIT_FAILURE;
    }

    int optval = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family      = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port        = htons((uint16_t)port);

    if (bind(listen_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("bind");
        close(file_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(file_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("Waiting for client on port %d...\n", port);

    /* Accept one client */
    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);
    int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
    if (conn_fd < 0) {
        perror("accept");
        close(file_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    char cli_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
    printf("Client connected: %s:%d\n", cli_ip, ntohs(cli_addr.sin_port));

    /*
     * Create a pipe as the conduit for splice().
     *
     * splice() requires at least one end to be a pipe:
     *   Step 1: splice(file_fd → pipe_write_end)
     *   Step 2: splice(pipe_read_end → socket)
     *
     * The pipe only holds page references, no actual data copy occurs.
     */
    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        close(conn_fd);
        close(file_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("Sending file using splice() (zero CPU copy via pipe)...\n");
    printf("  Data path: file → [pipe] → socket\n");
    printf("  Only DMA copies, no CPU-involved memory copies.\n\n");

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    size_t remaining = (size_t)file_size;
    size_t total_sent = 0;

    while (remaining > 0) {
        size_t chunk = (remaining > PIPE_BUF_SIZE) ? PIPE_BUF_SIZE : remaining;

        /*
         * Step 1: Splice from file to pipe.
         *
         * splice(fd_in, off_in, fd_out, off_out, len, flags)
         * - fd_in = file_fd, fd_out = pipefd[1] (write end)
         * - SPLICE_F_MOVE: hint to kernel to move pages instead of copying
         * - SPLICE_F_MORE: hint that more data follows
         */
        ssize_t nspliced = splice(file_fd, NULL, pipefd[1], NULL,
                                  chunk,
                                  SPLICE_F_MOVE | SPLICE_F_MORE);
        if (nspliced < 0) {
            if (errno == EINTR) continue;
            perror("splice(file → pipe)");
            break;
        }
        if (nspliced == 0) break;  /* EOF */

        /*
         * Step 2: Splice from pipe to socket.
         *
         * We must drain exactly what we put in the pipe.
         */
        size_t to_send = (size_t)nspliced;
        while (to_send > 0) {
            ssize_t nsent = splice(pipefd[0], NULL, conn_fd, NULL,
                                   to_send,
                                   SPLICE_F_MOVE | SPLICE_F_MORE);
            if (nsent < 0) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN) continue;
                perror("splice(pipe → socket)");
                goto done;
            }
            to_send -= (size_t)nsent;
            total_sent += (size_t)nsent;
        }

        remaining -= (size_t)nspliced;

        /* Progress report */
        if (file_size > 1024 * 1024) {
            double pct = 100.0 * (double)total_sent / (double)file_size;
            printf("\r  Sent: %zu / %ld bytes (%.1f%%)",
                   total_sent, (long)file_size, pct);
            fflush(stdout);
        }
    }

done:
    clock_gettime(CLOCK_MONOTONIC, &end);
    double elapsed_ms = get_elapsed_ms(&start, &end);

    printf("\n\nTransfer complete:\n");
    printf("  Bytes sent:  %zu\n", total_sent);
    printf("  Time:        %.2f ms\n", elapsed_ms);
    if (elapsed_ms > 0) {
        double mbps = ((double)total_sent / (1024.0 * 1024.0)) /
                      (elapsed_ms / 1000.0);
        printf("  Throughput:  %.2f MB/s\n", mbps);
    }

    printf("\nNote: splice() transferred data with ZERO CPU copies.\n");
    printf("The pipe only passed page references between file and socket.\n");

    close(pipefd[0]);
    close(pipefd[1]);
    close(conn_fd);
    close(file_fd);
    close(listen_fd);

    return EXIT_SUCCESS;
}
