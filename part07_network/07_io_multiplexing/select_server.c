/*
 * select_server.c - TCP echo server using select() for I/O multiplexing
 *
 * Handles multiple concurrent clients in a single thread using select().
 * Demonstrates fd_set management, FD_SETSIZE limitation, and the
 * need to rebuild fd_set on every select() call.
 *
 * Usage: ./select_server <port>
 * Example: ./select_server 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o select_server select_server.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG     5
#define BUF_SIZE    4096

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

    printf("select() echo server on port %d (FD_SETSIZE=%d)\n",
           port, FD_SETSIZE);

    /* Track all connected client fds */
    int client_fds[FD_SETSIZE];
    int num_clients = 0;

    for (int i = 0; i < FD_SETSIZE; i++) {
        client_fds[i] = -1;
    }

    while (g_running) {
        /*
         * IMPORTANT: fd_set must be rebuilt EVERY iteration because
         * select() modifies it to indicate which fds are ready.
         */
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(listen_fd, &read_fds);
        int max_fd = listen_fd;

        for (int i = 0; i < num_clients; i++) {
            if (client_fds[i] >= 0) {
                FD_SET(client_fds[i], &read_fds);
                if (client_fds[i] > max_fd) {
                    max_fd = client_fds[i];
                }
            }
        }

        /* Timeout: 1 second (so we can check g_running periodically) */
        struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };

        int ready = select(max_fd + 1, &read_fds, NULL, NULL, &tv);
        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("select");
            break;
        }
        if (ready == 0) {
            continue;  /* timeout, check g_running */
        }

        /* Check if listening socket has a new connection */
        if (FD_ISSET(listen_fd, &read_fds)) {
            struct sockaddr_in cli_addr;
            socklen_t cli_len = sizeof(cli_addr);
            int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
            if (conn_fd < 0) {
                if (errno != EINTR) perror("accept");
            } else if (conn_fd >= FD_SETSIZE) {
                /* Cannot monitor fd >= FD_SETSIZE with select */
                fprintf(stderr, "Warning: fd %d >= FD_SETSIZE (%d), rejecting\n",
                        conn_fd, FD_SETSIZE);
                close(conn_fd);
            } else {
                char cli_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
                printf("[+] New client: %s:%d (fd=%d)\n",
                       cli_ip, ntohs(cli_addr.sin_port), conn_fd);

                /* Add to client list */
                int added = 0;
                for (int i = 0; i < FD_SETSIZE; i++) {
                    if (i >= num_clients || client_fds[i] < 0) {
                        client_fds[i] = conn_fd;
                        if (i >= num_clients) num_clients = i + 1;
                        added = 1;
                        break;
                    }
                }
                if (!added) {
                    fprintf(stderr, "Warning: client array full, rejecting\n");
                    close(conn_fd);
                }
            }
        }

        /* Check all connected client fds for readable data */
        for (int i = 0; i < num_clients; i++) {
            int fd = client_fds[i];
            if (fd < 0) continue;

            if (FD_ISSET(fd, &read_fds)) {
                char buf[BUF_SIZE];
                ssize_t nread = recv(fd, buf, sizeof(buf) - 1, 0);

                if (nread <= 0) {
                    if (nread < 0 && errno != ECONNRESET) {
                        perror("recv");
                    }
                    printf("[-] Client fd=%d disconnected.\n", fd);
                    close(fd);
                    client_fds[i] = -1;
                } else {
                    /* Echo back */
                    buf[nread] = '\0';
                    ssize_t nsent = send(fd, buf, (size_t)nread, MSG_NOSIGNAL);
                    if (nsent < 0) {
                        perror("send");
                        close(fd);
                        client_fds[i] = -1;
                    }
                }
            }
        }

        /* Compact client array (remove trailing -1 entries) */
        while (num_clients > 0 && client_fds[num_clients - 1] < 0) {
            num_clients--;
        }
    }

    /* Cleanup */
    for (int i = 0; i < num_clients; i++) {
        if (client_fds[i] >= 0) {
            close(client_fds[i]);
        }
    }
    close(listen_fd);
    printf("\nServer shut down.\n");

    return EXIT_SUCCESS;
}
