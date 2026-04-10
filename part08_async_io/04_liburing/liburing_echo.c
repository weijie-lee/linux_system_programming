/*
 * liburing_echo.c - Echo server using liburing for async I/O
 *
 * This server uses io_uring for all network operations:
 *   - Accept new connections (IORING_OP_ACCEPT)
 *   - Read from clients     (IORING_OP_RECV)
 *   - Write back to clients (IORING_OP_SEND)
 *
 * This demonstrates io_uring's ability to handle network I/O,
 * replacing the traditional epoll + read/write pattern with a
 * unified completion-based model.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o liburing_echo liburing_echo.c -luring
 *
 * Usage:
 *   ./liburing_echo [port]     # default port 9000
 *
 * Test:
 *   nc localhost 9000
 *   # Type messages, they will be echoed back
 *
 * Requires: liburing-dev, Linux 5.5+ (for IORING_OP_ACCEPT)
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <liburing.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define QUEUE_DEPTH     256
#define MAX_CONNECTIONS 1024
#define BUF_SIZE        1024
#define DEFAULT_PORT    9000

/* Event types for tracking what each CQE corresponds to */
enum event_type {
    EVENT_ACCEPT,
    EVENT_RECV,
    EVENT_SEND,
};

/* Per-connection context */
struct conn_info {
    int             fd;
    enum event_type type;
    char            buf[BUF_SIZE];
    size_t          buf_len;   /* bytes to send */
};

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int signo)
{
    (void)signo;
    g_running = 0;
}

/* ------------------------------------------------------------------
 * Create and bind the listening socket
 * ------------------------------------------------------------------ */
static int create_listen_socket(int port)
{
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return -1;
    }

    int optval = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval));

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return -1;
    }

    if (listen(listen_fd, SOMAXCONN) < 0) {
        perror("listen");
        close(listen_fd);
        return -1;
    }

    return listen_fd;
}

/* ------------------------------------------------------------------
 * Submit an ACCEPT request to io_uring
 * ------------------------------------------------------------------ */
static int submit_accept(struct io_uring *ring, int listen_fd,
                         struct sockaddr_in *client_addr,
                         socklen_t *addr_len)
{
    struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
    if (!sqe) {
        fprintf(stderr, "SQ ring full (accept)\n");
        return -1;
    }

    io_uring_prep_accept(sqe, listen_fd,
                         (struct sockaddr *)client_addr, addr_len, 0);

    /* Allocate context for the accept event */
    struct conn_info *info = calloc(1, sizeof(struct conn_info));
    if (!info) {
        perror("calloc");
        return -1;
    }
    info->fd   = listen_fd;
    info->type = EVENT_ACCEPT;

    io_uring_sqe_set_data(sqe, info);
    return 0;
}

/* ------------------------------------------------------------------
 * Submit a RECV request
 * ------------------------------------------------------------------ */
static int submit_recv(struct io_uring *ring, int client_fd)
{
    struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
    if (!sqe) {
        fprintf(stderr, "SQ ring full (recv)\n");
        return -1;
    }

    struct conn_info *info = calloc(1, sizeof(struct conn_info));
    if (!info) {
        perror("calloc");
        return -1;
    }
    info->fd   = client_fd;
    info->type = EVENT_RECV;

    io_uring_prep_recv(sqe, client_fd, info->buf, BUF_SIZE, 0);
    io_uring_sqe_set_data(sqe, info);
    return 0;
}

/* ------------------------------------------------------------------
 * Submit a SEND request (echo back)
 * ------------------------------------------------------------------ */
static int submit_send(struct io_uring *ring, int client_fd,
                       const char *data, size_t len)
{
    struct io_uring_sqe *sqe = io_uring_get_sqe(ring);
    if (!sqe) {
        fprintf(stderr, "SQ ring full (send)\n");
        return -1;
    }

    struct conn_info *info = calloc(1, sizeof(struct conn_info));
    if (!info) {
        perror("calloc");
        return -1;
    }
    info->fd      = client_fd;
    info->type    = EVENT_SEND;
    info->buf_len = len;
    memcpy(info->buf, data, len);

    io_uring_prep_send(sqe, client_fd, info->buf, len, 0);
    io_uring_sqe_set_data(sqe, info);
    return 0;
}

/* ------------------------------------------------------------------
 * Main event loop
 * ------------------------------------------------------------------ */
int main(int argc, char *argv[])
{
    int port = DEFAULT_PORT;
    if (argc > 1) {
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Invalid port: %s\n", argv[1]);
            return EXIT_FAILURE;
        }
    }

    /* Set up signal handling for graceful shutdown */
    struct sigaction sa = { .sa_handler = signal_handler };
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    /* Create listening socket */
    int listen_fd = create_listen_socket(port);
    if (listen_fd < 0) {
        return EXIT_FAILURE;
    }
    printf("Echo server listening on port %d\n", port);
    printf("Press Ctrl+C to stop\n\n");

    /* Initialize io_uring */
    struct io_uring ring;
    int ret = io_uring_queue_init(QUEUE_DEPTH, &ring, 0);
    if (ret < 0) {
        fprintf(stderr, "io_uring_queue_init: %s\n", strerror(-ret));
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* Submit the first accept request */
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);

    if (submit_accept(&ring, listen_fd, &client_addr, &addr_len) < 0) {
        io_uring_queue_exit(&ring);
        close(listen_fd);
        return EXIT_FAILURE;
    }
    io_uring_submit(&ring);

    /* Event loop: process CQEs and submit new requests */
    while (g_running) {
        struct io_uring_cqe *cqe;

        /* Wait for at least one completion */
        ret = io_uring_wait_cqe(&ring, &cqe);
        if (ret < 0) {
            if (ret == -EINTR) {
                /* Interrupted by signal (Ctrl+C) */
                break;
            }
            fprintf(stderr, "io_uring_wait_cqe: %s\n", strerror(-ret));
            break;
        }

        struct conn_info *info = io_uring_cqe_get_data(cqe);
        if (!info) {
            io_uring_cqe_seen(&ring, cqe);
            continue;
        }

        switch (info->type) {
        case EVENT_ACCEPT: {
            int client_fd = cqe->res;
            if (client_fd >= 0) {
                char addr_str[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr,
                          addr_str, sizeof(addr_str));
                printf("[ACCEPT] New connection: fd=%d from %s:%d\n",
                       client_fd, addr_str, ntohs(client_addr.sin_port));

                /* Submit a recv for the new connection */
                submit_recv(&ring, client_fd);
            } else {
                fprintf(stderr, "[ACCEPT] Error: %s\n",
                        strerror(-client_fd));
            }

            /* Re-arm accept for the next connection */
            addr_len = sizeof(client_addr);
            submit_accept(&ring, listen_fd, &client_addr, &addr_len);
            free(info);
            break;
        }

        case EVENT_RECV: {
            int bytes = cqe->res;
            int fd = info->fd;

            if (bytes > 0) {
                printf("[RECV ] fd=%d, %d bytes\n", fd, bytes);

                /* Echo back: submit a send with the received data */
                submit_send(&ring, fd, info->buf, (size_t)bytes);

                free(info);
            } else {
                /* Connection closed or error */
                if (bytes == 0) {
                    printf("[CLOSE] fd=%d disconnected\n", fd);
                } else {
                    printf("[RECV ] fd=%d error: %s\n",
                           fd, strerror(-bytes));
                }
                close(fd);
                free(info);
            }
            break;
        }

        case EVENT_SEND: {
            int bytes = cqe->res;
            int fd = info->fd;

            if (bytes > 0) {
                printf("[SEND ] fd=%d, %d bytes echoed\n", fd, bytes);
                /* After sending, wait for more data */
                submit_recv(&ring, fd);
            } else {
                printf("[SEND ] fd=%d error: %s\n",
                       fd, strerror(-bytes));
                close(fd);
            }
            free(info);
            break;
        }
        }

        io_uring_cqe_seen(&ring, cqe);

        /* Submit any newly queued SQEs */
        io_uring_submit(&ring);
    }

    printf("\nShutting down...\n");

    io_uring_queue_exit(&ring);
    close(listen_fd);

    printf("Server stopped.\n");
    return EXIT_SUCCESS;
}
