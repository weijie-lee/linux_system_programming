/*
 * sendfile_demo.c - File server using sendfile() for zero-copy transfer
 *
 * Accepts a single TCP connection and sends the specified file using
 * sendfile(), which avoids copying data through user space.
 *
 * Usage: ./sendfile_demo <port> <file_path>
 * Example: ./sendfile_demo 9000 /tmp/testfile
 * Receive: nc 127.0.0.1 9000 > /tmp/received
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o sendfile_demo sendfile_demo.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <time.h>

#define BACKLOG     5

/*
 * get_file_size - Return the size of a file in bytes.
 */
static off_t get_file_size(int fd)
{
    struct stat st;
    if (fstat(fd, &st) < 0) {
        perror("fstat");
        return -1;
    }
    return st.st_size;
}

/*
 * get_elapsed_ms - Return elapsed time in milliseconds.
 */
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

    /* Open the file to be sent */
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
     * Send the file using sendfile().
     *
     * sendfile() transfers data from file_fd directly to conn_fd
     * within the kernel, without copying through user space.
     *
     * Prototype:
     *   ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count);
     *
     * - out_fd: destination (must be a socket in Linux < 2.6.33)
     * - in_fd:  source (must support mmap, i.e., regular file)
     * - offset: starting offset in file (NULL = use current file offset)
     * - count:  number of bytes to transfer
     */
    printf("Sending file using sendfile() (zero-copy)...\n");

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    off_t offset = 0;
    size_t remaining = (size_t)file_size;
    size_t total_sent = 0;

    while (remaining > 0) {
        /*
         * sendfile may not transfer all bytes at once (especially for
         * large files), so we need to loop.
         */
        ssize_t nsent = sendfile(conn_fd, file_fd, &offset, remaining);
        if (nsent < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN) continue;
            perror("sendfile");
            break;
        }
        if (nsent == 0) break;  /* should not happen for regular files */

        remaining -= (size_t)nsent;
        total_sent += (size_t)nsent;

        /* Progress report for large files */
        if (file_size > 1024 * 1024) {
            double pct = 100.0 * (double)total_sent / (double)file_size;
            printf("\r  Sent: %zu / %ld bytes (%.1f%%)",
                   total_sent, (long)file_size, pct);
            fflush(stdout);
        }
    }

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

    printf("\nNote: sendfile() achieved this with ZERO user-space copies.\n");
    printf("Traditional read()+write() would have required 2 extra CPU copies.\n");

    close(conn_fd);
    close(file_fd);
    close(listen_fd);

    return EXIT_SUCCESS;
}
