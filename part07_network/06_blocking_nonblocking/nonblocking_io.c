/*
 * nonblocking_io.c - Demonstrates non-blocking I/O with EAGAIN handling
 *
 * Sets the accepted socket to non-blocking mode using fcntl(O_NONBLOCK).
 * Uses a polling loop to check for data, demonstrating EAGAIN/EWOULDBLOCK.
 * This is intentionally inefficient (busy-waiting) to show why non-blocking
 * I/O alone is insufficient - you need I/O multiplexing (select/poll/epoll).
 *
 * Usage: ./nonblocking_io <port>
 * Example: ./nonblocking_io 9001
 * Then connect with: nc 127.0.0.1 9001
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o nonblocking_io nonblocking_io.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG     5
#define BUF_SIZE    1024
#define POLL_INTERVAL_US  500000  /* 500ms between polls (to limit output) */

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/*
 * set_nonblocking - Set a file descriptor to non-blocking mode using fcntl.
 */
static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        perror("fcntl(F_GETFL)");
        return -1;
    }

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        perror("fcntl(F_SETFL)");
        return -1;
    }

    return 0;
}

/*
 * get_timestamp - Get current time with milliseconds.
 */
static void get_timestamp(char *buf, size_t len)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm *tm = localtime(&ts.tv_sec);
    int n = (int)strftime(buf, len, "%H:%M:%S", tm);
    snprintf(buf + n, len - (size_t)n, ".%03ld", ts.tv_nsec / 1000000);
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: invalid port '%s'\n", argv[1]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    /* Create and setup listening socket */
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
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
        close(listen_fd);
        return EXIT_FAILURE;
    }

    if (listen(listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    char ts[32];
    get_timestamp(ts, sizeof(ts));
    printf("[%s] Non-blocking I/O demo listening on port %d\n", ts, port);
    printf("[%s] Note: This uses a POLLING LOOP which wastes CPU.\n", ts);
    printf("[%s] In production, use select/poll/epoll with non-blocking fds.\n\n", ts);

    /* Accept one client (blocking accept is fine for this demo) */
    get_timestamp(ts, sizeof(ts));
    printf("[%s] Waiting for client connection...\n", ts);

    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);
    int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
    if (conn_fd < 0) {
        perror("accept");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    char cli_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
    int cli_port = ntohs(cli_addr.sin_port);

    get_timestamp(ts, sizeof(ts));
    printf("[%s] Client connected: %s:%d\n", ts, cli_ip, cli_port);

    /* Set the connection socket to NON-BLOCKING mode */
    if (set_nonblocking(conn_fd) < 0) {
        close(conn_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }
    get_timestamp(ts, sizeof(ts));
    printf("[%s] Socket set to NON-BLOCKING mode (O_NONBLOCK)\n\n", ts);

    /* Polling loop: repeatedly try to read, handle EAGAIN */
    char buf[BUF_SIZE];
    int eagain_count = 0;

    while (g_running) {
        ssize_t nread = recv(conn_fd, buf, sizeof(buf) - 1, 0);

        if (nread > 0) {
            /* Data received */
            buf[nread] = '\0';
            get_timestamp(ts, sizeof(ts));
            printf("[%s] Received %zd bytes: \"%s\" (after %d EAGAIN polls)\n",
                   ts, nread, buf, eagain_count);
            eagain_count = 0;

            /* Echo back (also non-blocking, but for small data it usually succeeds) */
            ssize_t total_sent = 0;
            while (total_sent < nread) {
                ssize_t nsent = send(conn_fd, buf + total_sent,
                                     (size_t)(nread - total_sent), 0);
                if (nsent < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        /* Send buffer full, would need to wait.
                         * In production, register for EPOLLOUT. */
                        usleep(1000);  /* simple retry for demo */
                        continue;
                    }
                    perror("send");
                    goto done;
                }
                total_sent += nsent;
            }

        } else if (nread == 0) {
            /* Connection closed by peer */
            get_timestamp(ts, sizeof(ts));
            printf("[%s] Client disconnected (recv returned 0).\n", ts);
            break;

        } else {
            /* nread < 0: check errno */
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /*
                 * No data available right now.
                 * This is the NORMAL case for non-blocking I/O.
                 * In a real application, this is where you'd do other work
                 * or use select/poll/epoll to wait efficiently.
                 */
                eagain_count++;
                if (eagain_count <= 3 || eagain_count % 10 == 0) {
                    get_timestamp(ts, sizeof(ts));
                    printf("[%s] recv() returned EAGAIN (no data) - poll #%d\n",
                           ts, eagain_count);
                }

                /* Sleep to avoid 100% CPU usage in this demo */
                usleep(POLL_INTERVAL_US);
                continue;

            } else if (errno == EINTR) {
                /* Interrupted by signal, retry */
                continue;

            } else {
                /* Real error */
                perror("recv");
                break;
            }
        }
    }

done:
    close(conn_fd);
    close(listen_fd);
    get_timestamp(ts, sizeof(ts));
    printf("[%s] Server shut down.\n", ts);

    return EXIT_SUCCESS;
}
