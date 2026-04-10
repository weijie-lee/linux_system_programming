/*
 * blocking_io.c - Demonstrates blocking I/O on a TCP socket
 *
 * Creates a TCP server that uses default blocking I/O. The recv() call will
 * block (hang) the entire process until data arrives from the client.
 * This demonstrates why blocking I/O cannot handle multiple clients in a
 * single thread.
 *
 * Usage: ./blocking_io <port>
 * Example: ./blocking_io 9000
 * Then connect with: nc 127.0.0.1 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o blocking_io blocking_io.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG     5
#define BUF_SIZE    1024

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/*
 * get_timestamp - Get current time as a formatted string.
 */
static void get_timestamp(char *buf, size_t len)
{
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    strftime(buf, len, "%H:%M:%S", tm);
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
    printf("[%s] Blocking I/O server listening on port %d\n", ts, port);
    printf("[%s] Notice: accept() and recv() will BLOCK the process.\n", ts);
    printf("[%s] While handling one client, no other client can be accepted.\n\n", ts);

    while (g_running) {
        /* accept() BLOCKS here until a client connects */
        get_timestamp(ts, sizeof(ts));
        printf("[%s] Waiting in accept() (BLOCKING)...\n", ts);

        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);
        int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
        if (conn_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        char cli_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
        int cli_port = ntohs(cli_addr.sin_port);

        get_timestamp(ts, sizeof(ts));
        printf("[%s] Accepted client %s:%d\n", ts, cli_ip, cli_port);

        /* Echo loop: recv() BLOCKS until data arrives */
        char buf[BUF_SIZE];
        for (;;) {
            get_timestamp(ts, sizeof(ts));
            printf("[%s] Waiting in recv() (BLOCKING)...\n", ts);

            ssize_t nread = recv(conn_fd, buf, sizeof(buf) - 1, 0);
            if (nread < 0) {
                if (errno == EINTR) continue;
                get_timestamp(ts, sizeof(ts));
                printf("[%s] recv error: %s\n", ts, strerror(errno));
                break;
            }
            if (nread == 0) {
                get_timestamp(ts, sizeof(ts));
                printf("[%s] Client %s:%d disconnected.\n", ts, cli_ip, cli_port);
                break;
            }

            get_timestamp(ts, sizeof(ts));
            buf[nread] = '\0';
            printf("[%s] Received %zd bytes from %s:%d: \"%s\"\n",
                   ts, nread, cli_ip, cli_port, buf);

            /* Echo back */
            ssize_t nsent = send(conn_fd, buf, (size_t)nread, 0);
            if (nsent < 0) {
                perror("send");
                break;
            }
        }

        close(conn_fd);
        get_timestamp(ts, sizeof(ts));
        printf("[%s] Connection closed, returning to accept().\n\n", ts);
    }

    close(listen_fd);
    printf("\nServer shut down.\n");
    return EXIT_SUCCESS;
}
