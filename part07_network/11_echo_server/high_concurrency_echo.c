/*
 * high_concurrency_echo.c - Production-quality high-concurrency echo server
 *
 * Combines all knowledge from Part 7: epoll edge-triggered mode, non-blocking
 * I/O, per-connection buffers, and graceful shutdown on SIGINT/SIGTERM.
 *
 * Architecture:
 *   - Single-threaded event loop (Reactor pattern)
 *   - epoll ET mode for high-efficiency event notification
 *   - All fds set to O_NONBLOCK
 *   - Read/write loops until EAGAIN (required for ET mode)
 *   - Per-connection state management with read/write buffers
 *   - Graceful shutdown: close all connections on signal
 *
 * Usage: ./high_concurrency_echo <port>
 * Example: ./high_concurrency_echo 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o high_concurrency_echo high_concurrency_echo.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define BACKLOG         128
#define MAX_EVENTS      256
#define CONN_BUF_SIZE   8192
#define MAX_CONNS       65536

/* ============================================================
 * Global state
 * ============================================================ */

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/* ============================================================
 * Per-connection structure
 * ============================================================ */

typedef struct connection {
    int     fd;
    char    rbuf[CONN_BUF_SIZE];  /* read buffer */
    int     rlen;                  /* bytes in read buffer */
    char    wbuf[CONN_BUF_SIZE];  /* write buffer */
    int     wlen;                  /* total bytes to write */
    int     wpos;                  /* bytes already written */
} connection_t;

/* Connection table indexed by fd */
static connection_t *g_conns[MAX_CONNS];
static int g_conn_count = 0;

/* ============================================================
 * Utility functions
 * ============================================================ */

/*
 * set_nonblocking - Set a file descriptor to non-blocking mode.
 */
static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/*
 * conn_new - Allocate and initialize a new connection.
 */
static connection_t *conn_new(int fd)
{
    if (fd < 0 || fd >= MAX_CONNS) return NULL;

    connection_t *conn = calloc(1, sizeof(connection_t));
    if (!conn) return NULL;

    conn->fd = fd;
    g_conns[fd] = conn;
    g_conn_count++;
    return conn;
}

/*
 * conn_close - Close and clean up a connection.
 */
static void conn_close(int epfd, int fd)
{
    if (fd < 0 || fd >= MAX_CONNS) return;

    connection_t *conn = g_conns[fd];
    if (conn) {
        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
        close(fd);
        free(conn);
        g_conns[fd] = NULL;
        g_conn_count--;
    }
}

/* ============================================================
 * Event handlers
 * ============================================================ */

/*
 * handle_accept - Accept all pending connections (ET mode requires draining).
 *
 * In ET mode, we must accept in a loop until EAGAIN, because we only
 * get ONE notification when the listening socket becomes readable.
 */
static void handle_accept(int epfd, int listen_fd)
{
    for (;;) {
        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);

        int conn_fd = accept(listen_fd,
                             (struct sockaddr *)&cli_addr, &cli_len);
        if (conn_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;  /* all pending connections accepted */
            }
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        if (conn_fd >= MAX_CONNS) {
            fprintf(stderr, "Too many connections (fd=%d >= %d)\n",
                    conn_fd, MAX_CONNS);
            close(conn_fd);
            continue;
        }

        /* Set new connection to non-blocking */
        if (set_nonblocking(conn_fd) < 0) {
            perror("set_nonblocking");
            close(conn_fd);
            continue;
        }

        /* Disable Nagle's algorithm for lower latency */
        int nodelay = 1;
        setsockopt(conn_fd, IPPROTO_TCP, TCP_NODELAY,
                   &nodelay, sizeof(nodelay));

        /* Create connection object */
        connection_t *conn = conn_new(conn_fd);
        if (!conn) {
            fprintf(stderr, "conn_new failed for fd=%d\n", conn_fd);
            close(conn_fd);
            continue;
        }

        /* Register with epoll: ET mode, initially interested in reads */
        struct epoll_event ev;
        ev.events  = EPOLLIN | EPOLLET;  /* Edge-Triggered! */
        ev.data.fd = conn_fd;
        if (epoll_ctl(epfd, EPOLL_CTL_ADD, conn_fd, &ev) < 0) {
            perror("epoll_ctl(ADD)");
            conn_close(epfd, conn_fd);
            continue;
        }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, ip, sizeof(ip));
        printf("[+] %s:%d connected (fd=%d, total=%d)\n",
               ip, ntohs(cli_addr.sin_port), conn_fd, g_conn_count);
    }
}

/*
 * handle_read - Read all available data from a connection (ET mode).
 *
 * ET mode: MUST loop until EAGAIN. If we stop early, we won't get
 * another EPOLLIN notification until new data arrives.
 */
static void handle_read(int epfd, int fd)
{
    connection_t *conn = g_conns[fd];
    if (!conn) return;

    for (;;) {
        /* Check if read buffer has space */
        int space = CONN_BUF_SIZE - conn->rlen;
        if (space <= 0) {
            /*
             * Buffer full. In a real server, you'd either:
             * 1. Process the data and make room, or
             * 2. Reject the client (request too large)
             *
             * For echo, process what we have (copy to write buffer).
             */
            break;
        }

        ssize_t nread = recv(fd, conn->rbuf + conn->rlen, (size_t)space, 0);

        if (nread > 0) {
            conn->rlen += (int)nread;
        } else if (nread == 0) {
            /* Peer closed connection */
            printf("[-] fd=%d disconnected (total=%d)\n",
                   fd, g_conn_count - 1);
            conn_close(epfd, fd);
            return;
        } else {
            /* nread < 0 */
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;  /* all available data read */
            }
            if (errno == EINTR) {
                continue;
            }
            /* Real error */
            printf("[-] fd=%d recv error: %s (total=%d)\n",
                   fd, strerror(errno), g_conn_count - 1);
            conn_close(epfd, fd);
            return;
        }
    }

    /* If we read any data, prepare it for echo (copy to write buffer) */
    if (conn->rlen > 0) {
        /*
         * Move data from read buffer to write buffer.
         * Handle the case where write buffer already has pending data.
         */
        int space = CONN_BUF_SIZE - conn->wlen;
        int to_copy = (conn->rlen < space) ? conn->rlen : space;

        if (to_copy > 0) {
            memcpy(conn->wbuf + conn->wlen, conn->rbuf, (size_t)to_copy);
            conn->wlen += to_copy;

            /* Remove copied data from read buffer */
            int remaining = conn->rlen - to_copy;
            if (remaining > 0) {
                memmove(conn->rbuf, conn->rbuf + to_copy, (size_t)remaining);
            }
            conn->rlen = remaining;
        }

        /*
         * Enable EPOLLOUT to start writing.
         * We keep EPOLLIN so we can still read while writing.
         */
        struct epoll_event ev;
        ev.events  = EPOLLIN | EPOLLOUT | EPOLLET;
        ev.data.fd = fd;
        if (epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
            perror("epoll_ctl(MOD → EPOLLIN|EPOLLOUT)");
            conn_close(epfd, fd);
        }
    }
}

/*
 * handle_write - Write all pending data to a connection (ET mode).
 *
 * ET mode: MUST loop until EAGAIN or all data is sent.
 */
static void handle_write(int epfd, int fd)
{
    connection_t *conn = g_conns[fd];
    if (!conn) return;

    while (conn->wpos < conn->wlen) {
        int remaining = conn->wlen - conn->wpos;
        ssize_t nsent = send(fd, conn->wbuf + conn->wpos,
                             (size_t)remaining, MSG_NOSIGNAL);

        if (nsent > 0) {
            conn->wpos += (int)nsent;
        } else if (nsent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /*
                 * Send buffer full. Will get EPOLLOUT when space available.
                 * This is the normal case for large writes.
                 */
                return;
            }
            if (errno == EINTR) {
                continue;
            }
            /* Real error (e.g., EPIPE, ECONNRESET) */
            printf("[-] fd=%d send error: %s (total=%d)\n",
                   fd, strerror(errno), g_conn_count - 1);
            conn_close(epfd, fd);
            return;
        }
    }

    /*
     * All data written successfully.
     * Reset write buffer and disable EPOLLOUT to avoid busy-looping
     * (an empty write buffer means socket is always writable in LT,
     *  and ET would fire once needlessly).
     */
    conn->wlen = 0;
    conn->wpos = 0;

    struct epoll_event ev;
    ev.events  = EPOLLIN | EPOLLET;  /* EPOLLOUT removed */
    ev.data.fd = fd;
    if (epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
        perror("epoll_ctl(MOD → EPOLLIN only)");
        conn_close(epfd, fd);
    }
}

/* ============================================================
 * Main event loop
 * ============================================================ */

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

    /* Signal handling for graceful shutdown */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    /* Create listening socket: non-blocking from the start */
    int listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (listen_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Essential socket options for a server */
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

    /* Register listening socket with epoll (ET mode) */
    struct epoll_event ev;
    ev.events  = EPOLLIN | EPOLLET;
    ev.data.fd = listen_fd;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev) < 0) {
        perror("epoll_ctl(ADD listen_fd)");
        close(epfd);
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("╔══════════════════════════════════════════╗\n");
    printf("║  High-Concurrency Echo Server            ║\n");
    printf("║  Port: %-6d                            ║\n", port);
    printf("║  Mode: epoll ET + non-blocking I/O       ║\n");
    printf("║  Max connections: %d                  ║\n", MAX_CONNS);
    printf("║  Press Ctrl+C for graceful shutdown      ║\n");
    printf("╚══════════════════════════════════════════╝\n\n");

    /* Main event loop */
    struct epoll_event events[MAX_EVENTS];

    while (g_running) {
        int nready = epoll_wait(epfd, events, MAX_EVENTS, 1000);
        if (nready < 0) {
            if (errno == EINTR) {
                continue;  /* signal received, check g_running */
            }
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < nready; i++) {
            int fd = events[i].data.fd;
            uint32_t ev_mask = events[i].events;

            if (fd == listen_fd) {
                /* New connections available */
                handle_accept(epfd, listen_fd);
                continue;
            }

            /* Error or hangup on client socket */
            if (ev_mask & (EPOLLERR | EPOLLHUP)) {
                /*
                 * EPOLLERR: socket error
                 * EPOLLHUP: peer performed orderly shutdown or connection reset
                 *
                 * Note: EPOLLHUP and EPOLLERR may come with EPOLLIN.
                 * We should try to read any remaining data first.
                 */
                if (ev_mask & EPOLLIN) {
                    handle_read(epfd, fd);
                    /* handle_read may have closed the fd */
                    if (!g_conns[fd]) continue;
                }
                printf("[-] fd=%d error/hangup (total=%d)\n",
                       fd, g_conn_count - 1);
                conn_close(epfd, fd);
                continue;
            }

            /* Readable data */
            if (ev_mask & EPOLLIN) {
                handle_read(epfd, fd);
                if (!g_conns[fd]) continue;  /* connection was closed */
            }

            /* Writable (send buffer has space) */
            if (ev_mask & EPOLLOUT) {
                handle_write(epfd, fd);
            }
        }
    }

    /* ============================================================
     * Graceful shutdown
     * ============================================================ */
    printf("\nShutting down gracefully...\n");

    /* Close all client connections */
    int closed = 0;
    for (int i = 0; i < MAX_CONNS; i++) {
        if (g_conns[i]) {
            conn_close(epfd, i);
            closed++;
        }
    }
    printf("  Closed %d active connections.\n", closed);

    close(epfd);
    close(listen_fd);

    printf("Server shut down. Goodbye.\n");
    return EXIT_SUCCESS;
}
