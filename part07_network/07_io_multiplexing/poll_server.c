/*
 * poll_server.c - TCP echo server using poll() for I/O multiplexing
 *
 * Handles multiple concurrent clients using poll(). Compared to select(),
 * poll() uses a struct pollfd array (no FD_SETSIZE limit) and separates
 * requested events (events) from returned events (revents).
 *
 * Usage: ./poll_server <port>
 * Example: ./poll_server 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o poll_server poll_server.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG       5
#define BUF_SIZE      4096
#define INIT_POLLFD   64   /* initial capacity of pollfd array */

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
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

    /* Create listening socket */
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

    printf("poll() echo server on port %d (no FD_SETSIZE limit)\n", port);

    /* Dynamic pollfd array */
    size_t pfds_capacity = INIT_POLLFD;
    nfds_t pfds_count = 0;
    struct pollfd *pfds = calloc(pfds_capacity, sizeof(struct pollfd));
    if (!pfds) {
        perror("calloc");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* First entry: listening socket */
    pfds[0].fd     = listen_fd;
    pfds[0].events = POLLIN;
    pfds_count = 1;

    while (g_running) {
        int ready = poll(pfds, pfds_count, 1000 /* 1s timeout */);
        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }
        if (ready == 0) {
            continue;  /* timeout */
        }

        /*
         * Check the listening socket first.
         * Unlike select(), we don't need to rebuild pfds each time
         * because poll() only modifies revents, not events.
         */
        if (pfds[0].revents & POLLIN) {
            struct sockaddr_in cli_addr;
            socklen_t cli_len = sizeof(cli_addr);
            int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
            if (conn_fd < 0) {
                if (errno != EINTR) perror("accept");
            } else {
                char cli_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
                printf("[+] New client: %s:%d (fd=%d)\n",
                       cli_ip, ntohs(cli_addr.sin_port), conn_fd);

                /* Grow array if needed */
                if (pfds_count >= pfds_capacity) {
                    pfds_capacity *= 2;
                    struct pollfd *tmp = realloc(pfds,
                                                 pfds_capacity * sizeof(struct pollfd));
                    if (!tmp) {
                        perror("realloc");
                        close(conn_fd);
                        goto next;
                    }
                    pfds = tmp;
                }

                pfds[pfds_count].fd     = conn_fd;
                pfds[pfds_count].events = POLLIN;
                pfds_count++;
            }
        }

next:
        /* Check all client sockets */
        for (nfds_t i = 1; i < pfds_count; i++) {
            if (pfds[i].fd < 0) continue;

            if (pfds[i].revents & (POLLIN | POLLERR | POLLHUP)) {
                char buf[BUF_SIZE];
                ssize_t nread = recv(pfds[i].fd, buf, sizeof(buf) - 1, 0);

                if (nread <= 0) {
                    if (nread < 0 && errno != ECONNRESET) {
                        perror("recv");
                    }
                    printf("[-] Client fd=%d disconnected.\n", pfds[i].fd);
                    close(pfds[i].fd);
                    pfds[i].fd = -1;  /* mark as unused, poll ignores fd < 0 */
                } else {
                    buf[nread] = '\0';
                    ssize_t nsent = send(pfds[i].fd, buf, (size_t)nread,
                                         MSG_NOSIGNAL);
                    if (nsent < 0) {
                        perror("send");
                        close(pfds[i].fd);
                        pfds[i].fd = -1;
                    }
                }
            }
        }

        /* Compact: remove trailing entries with fd == -1 */
        while (pfds_count > 1 && pfds[pfds_count - 1].fd < 0) {
            pfds_count--;
        }
    }

    /* Cleanup */
    for (nfds_t i = 0; i < pfds_count; i++) {
        if (pfds[i].fd >= 0) {
            close(pfds[i].fd);
        }
    }
    free(pfds);
    printf("\nServer shut down.\n");

    return EXIT_SUCCESS;
}
