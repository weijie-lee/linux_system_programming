/*
 * epoll_server.c - TCP echo server using epoll (level-triggered mode)
 *
 * Handles multiple concurrent clients using epoll, the most efficient I/O
 * multiplexing mechanism on Linux. Uses level-triggered (LT) mode which is
 * the default and simpler to program correctly.
 *
 * Usage: ./epoll_server <port>
 * Example: ./epoll_server 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o epoll_server epoll_server.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG       128
#define BUF_SIZE      4096
#define MAX_EVENTS    64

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

    /* Create epoll instance */
    int epfd = epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) {
        perror("epoll_create1");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* Add listening socket to epoll (level-triggered, which is the default) */
    struct epoll_event ev;
    ev.events  = EPOLLIN;       /* LT mode (no EPOLLET flag) */
    ev.data.fd = listen_fd;

    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev) < 0) {
        perror("epoll_ctl(listen_fd)");
        close(epfd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("epoll (LT) echo server on port %d\n", port);
    printf("Kernel uses: red-black tree + ready list (O(1) per event)\n\n");

    struct epoll_event events[MAX_EVENTS];
    int num_clients = 0;

    while (g_running) {
        /*
         * epoll_wait: O(1) — only returns fds that are actually ready.
         * Compare with select/poll which scan ALL monitored fds.
         */
        int nready = epoll_wait(epfd, events, MAX_EVENTS, 1000 /* 1s timeout */);
        if (nready < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }

        /* Process only the ready fds (O(nready), not O(total_fds)) */
        for (int i = 0; i < nready; i++) {
            int fd = events[i].data.fd;

            if (fd == listen_fd) {
                /* New incoming connection */
                struct sockaddr_in cli_addr;
                socklen_t cli_len = sizeof(cli_addr);
                int conn_fd = accept(listen_fd,
                                     (struct sockaddr *)&cli_addr, &cli_len);
                if (conn_fd < 0) {
                    if (errno != EINTR) perror("accept");
                    continue;
                }

                char cli_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
                printf("[+] Client %s:%d connected (fd=%d, total=%d)\n",
                       cli_ip, ntohs(cli_addr.sin_port), conn_fd, ++num_clients);

                /* Add new connection to epoll monitoring */
                ev.events  = EPOLLIN;  /* LT mode */
                ev.data.fd = conn_fd;
                if (epoll_ctl(epfd, EPOLL_CTL_ADD, conn_fd, &ev) < 0) {
                    perror("epoll_ctl(ADD)");
                    close(conn_fd);
                    num_clients--;
                }

            } else {
                /* Data from an existing client */
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    printf("[-] Client fd=%d error/hangup (total=%d)\n",
                           fd, --num_clients);
                    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                    continue;
                }

                if (events[i].events & EPOLLIN) {
                    char buf[BUF_SIZE];
                    ssize_t nread = recv(fd, buf, sizeof(buf) - 1, 0);

                    if (nread <= 0) {
                        if (nread < 0 && errno != ECONNRESET) {
                            perror("recv");
                        }
                        printf("[-] Client fd=%d disconnected (total=%d)\n",
                               fd, --num_clients);
                        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                        close(fd);
                    } else {
                        /* Echo back */
                        buf[nread] = '\0';
                        ssize_t nsent = send(fd, buf, (size_t)nread,
                                             MSG_NOSIGNAL);
                        if (nsent < 0) {
                            perror("send");
                            epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                            close(fd);
                            num_clients--;
                        }
                    }
                }
            }
        }
    }

    close(epfd);
    close(listen_fd);
    printf("\nServer shut down. (%d clients were connected)\n", num_clients);

    return EXIT_SUCCESS;
}
