/*
 * multi_reactor.c - Master-Slave Reactor pattern
 *
 * Main reactor thread: accepts new connections using epoll.
 * Sub-reactor threads: each runs its own epoll loop handling assigned
 * connections for I/O and business logic.
 *
 * This is the architecture used by Netty, Nginx, and other high-performance
 * network frameworks.
 *
 * Usage: ./multi_reactor <port> [num_workers]
 * Example: ./multi_reactor 9000 4
 * Default workers: number of CPU cores
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o multi_reactor multi_reactor.c
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG       128
#define MAX_EVENTS    64
#define BUF_SIZE      4096
#define MAX_WORKERS   32

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/* ============================================================
 * Sub-Reactor (worker) structure
 * Each sub-reactor runs in its own thread with its own epoll.
 * ============================================================ */

typedef struct sub_reactor {
    int         epfd;           /* this sub-reactor's epoll fd */
    int         id;             /* worker id for logging */
    int         notify_pipe[2]; /* pipe for waking up from epoll_wait */
    int         conn_count;     /* number of active connections */
    pthread_t   thread;         /* worker thread */
} sub_reactor_t;

/* ============================================================
 * Utility
 * ============================================================ */

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/* ============================================================
 * Sub-Reactor: event processing
 * ============================================================ */

/*
 * handle_client_event - Process read/write events for a client connection.
 * Simple echo: read data, write it back immediately.
 */
static void handle_client_event(int epfd, int fd, uint32_t events, int worker_id)
{
    if (events & (EPOLLERR | EPOLLHUP)) {
        printf("[Worker %d] fd=%d error/hangup\n", worker_id, fd);
        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
        close(fd);
        return;
    }

    if (events & EPOLLIN) {
        char buf[BUF_SIZE];
        ssize_t nread = recv(fd, buf, sizeof(buf), 0);

        if (nread <= 0) {
            if (nread < 0 && errno != ECONNRESET && errno != EAGAIN) {
                perror("recv");
            }
            if (nread == 0 || (nread < 0 && errno != EAGAIN)) {
                printf("[Worker %d] fd=%d disconnected\n", worker_id, fd);
                epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                close(fd);
            }
            return;
        }

        /* Echo back */
        const char *p = buf;
        size_t remaining = (size_t)nread;
        while (remaining > 0) {
            ssize_t nsent = send(fd, p, remaining, MSG_NOSIGNAL);
            if (nsent < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    /* In production: register EPOLLOUT and buffer data */
                    break;
                }
                if (errno == EINTR) continue;
                perror("send");
                epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                close(fd);
                return;
            }
            p += nsent;
            remaining -= (size_t)nsent;
        }
    }
}

/*
 * sub_reactor_thread - Thread function for each sub-reactor.
 * Runs its own epoll event loop.
 */
static void *sub_reactor_thread(void *arg)
{
    sub_reactor_t *sub = (sub_reactor_t *)arg;
    struct epoll_event events[MAX_EVENTS];

    printf("[Worker %d] Sub-reactor thread started (epfd=%d)\n",
           sub->id, sub->epfd);

    while (g_running) {
        int nready = epoll_wait(sub->epfd, events, MAX_EVENTS, 1000);
        if (nready < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait (sub-reactor)");
            break;
        }

        for (int i = 0; i < nready; i++) {
            int fd = events[i].data.fd;

            if (fd == sub->notify_pipe[0]) {
                /* Wake-up notification: drain the pipe */
                char dummy[64];
                while (read(fd, dummy, sizeof(dummy)) > 0) { }
                continue;
            }

            /* Handle client I/O */
            handle_client_event(sub->epfd, fd, events[i].events, sub->id);
        }
    }

    printf("[Worker %d] Sub-reactor thread exiting\n", sub->id);
    return NULL;
}

/* ============================================================
 * Sub-Reactor lifecycle
 * ============================================================ */

static int sub_reactor_init(sub_reactor_t *sub, int id)
{
    memset(sub, 0, sizeof(*sub));
    sub->id = id;

    sub->epfd = epoll_create1(EPOLL_CLOEXEC);
    if (sub->epfd < 0) {
        perror("epoll_create1 (sub-reactor)");
        return -1;
    }

    /* Create notification pipe for waking up epoll_wait */
    if (pipe(sub->notify_pipe) < 0) {
        perror("pipe");
        close(sub->epfd);
        return -1;
    }
    set_nonblocking(sub->notify_pipe[0]);
    set_nonblocking(sub->notify_pipe[1]);

    /* Monitor the read end of the notification pipe */
    struct epoll_event ev = {
        .events  = EPOLLIN,
        .data.fd = sub->notify_pipe[0]
    };
    epoll_ctl(sub->epfd, EPOLL_CTL_ADD, sub->notify_pipe[0], &ev);

    return 0;
}

static int sub_reactor_start(sub_reactor_t *sub)
{
    return pthread_create(&sub->thread, NULL, sub_reactor_thread, sub);
}

/*
 * sub_reactor_add_conn - Assign a new connection fd to this sub-reactor.
 * Called from the main reactor thread.
 */
static int sub_reactor_add_conn(sub_reactor_t *sub, int conn_fd)
{
    set_nonblocking(conn_fd);

    struct epoll_event ev = {
        .events  = EPOLLIN,
        .data.fd = conn_fd
    };
    if (epoll_ctl(sub->epfd, EPOLL_CTL_ADD, conn_fd, &ev) < 0) {
        perror("epoll_ctl(ADD) in sub-reactor");
        return -1;
    }

    sub->conn_count++;

    /* Wake up sub-reactor if it's blocked in epoll_wait */
    char c = 1;
    ssize_t r = write(sub->notify_pipe[1], &c, 1);
    (void)r;  /* best effort notification */

    return 0;
}

static void sub_reactor_destroy(sub_reactor_t *sub)
{
    close(sub->notify_pipe[0]);
    close(sub->notify_pipe[1]);
    close(sub->epfd);
}

/* ============================================================
 * Main Reactor: accept loop
 * ============================================================ */

int main(int argc, char *argv[])
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage: %s <port> [num_workers]\n", argv[0]);
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: invalid port '%s'\n", argv[1]);
        return EXIT_FAILURE;
    }

    int num_workers = (argc == 3) ? atoi(argv[2]) : (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (num_workers <= 0) num_workers = 2;
    if (num_workers > MAX_WORKERS) num_workers = MAX_WORKERS;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    /* Create listening socket */
    int listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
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

    printf("=== Master-Slave Reactor Echo Server ===\n");
    printf("Port: %d, Workers: %d\n", port, num_workers);
    printf("Architecture:\n");
    printf("  Main Reactor (this thread) → accept()\n");
    printf("  Sub-Reactors (%d threads)  → read/process/write\n\n", num_workers);

    /* Initialize and start sub-reactors */
    sub_reactor_t workers[MAX_WORKERS];
    for (int i = 0; i < num_workers; i++) {
        if (sub_reactor_init(&workers[i], i) < 0) {
            fprintf(stderr, "Failed to init sub-reactor %d\n", i);
            return EXIT_FAILURE;
        }
        if (sub_reactor_start(&workers[i]) != 0) {
            fprintf(stderr, "Failed to start sub-reactor %d\n", i);
            return EXIT_FAILURE;
        }
    }

    /* Main Reactor: epoll on listening socket for new connections */
    int main_epfd = epoll_create1(EPOLL_CLOEXEC);
    if (main_epfd < 0) {
        perror("epoll_create1 (main)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    struct epoll_event ev = {
        .events  = EPOLLIN,
        .data.fd = listen_fd
    };
    epoll_ctl(main_epfd, EPOLL_CTL_ADD, listen_fd, &ev);

    struct epoll_event events[MAX_EVENTS];
    int next_worker = 0;  /* round-robin index */

    printf("Main Reactor running. Ctrl+C to stop.\n\n");

    while (g_running) {
        int nready = epoll_wait(main_epfd, events, MAX_EVENTS, 1000);
        if (nready < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait (main)");
            break;
        }

        for (int i = 0; i < nready; i++) {
            if (events[i].data.fd != listen_fd) continue;

            /* Accept all pending connections */
            for (;;) {
                struct sockaddr_in cli_addr;
                socklen_t cli_len = sizeof(cli_addr);
                int conn_fd = accept(listen_fd,
                                     (struct sockaddr *)&cli_addr, &cli_len);
                if (conn_fd < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    if (errno == EINTR) continue;
                    perror("accept");
                    break;
                }

                char cli_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));

                /* Round-robin assignment to sub-reactors */
                int worker_id = next_worker;
                next_worker = (next_worker + 1) % num_workers;

                printf("[Main] %s:%d → Worker %d (fd=%d)\n",
                       cli_ip, ntohs(cli_addr.sin_port), worker_id, conn_fd);

                if (sub_reactor_add_conn(&workers[worker_id], conn_fd) < 0) {
                    close(conn_fd);
                }
            }
        }
    }

    /* Shutdown */
    printf("\nShutting down...\n");

    /* Wait for worker threads */
    for (int i = 0; i < num_workers; i++) {
        pthread_join(workers[i].thread, NULL);
        sub_reactor_destroy(&workers[i]);
        printf("  Worker %d: %d connections handled\n", i, workers[i].conn_count);
    }

    close(main_epfd);
    close(listen_fd);
    printf("Server shut down.\n");

    return EXIT_SUCCESS;
}
