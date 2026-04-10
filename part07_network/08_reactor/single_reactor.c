/*
 * single_reactor.c - Single-threaded Reactor pattern using epoll
 *
 * Implements the Reactor pattern with callback functions for different event
 * types (accept, read, write). All I/O and business logic runs in one thread.
 *
 * Usage: ./single_reactor <port>
 * Example: ./single_reactor 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o single_reactor single_reactor.c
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
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG       128
#define MAX_EVENTS    64
#define BUF_SIZE      4096
#define MAX_CONNS     10240

/* ============================================================
 * Connection (handler) structure
 * Each connection has its own buffer and callback function.
 * ============================================================ */

struct reactor;  /* forward declaration */

typedef void (*event_callback_t)(struct reactor *r, int fd, uint32_t events);

typedef struct connection {
    int             fd;
    event_callback_t callback;    /* current event handler */
    char            rbuf[BUF_SIZE]; /* read buffer */
    size_t          rlen;           /* bytes in read buffer */
    char            wbuf[BUF_SIZE]; /* write buffer */
    size_t          wlen;           /* bytes in write buffer */
    size_t          wpos;           /* write position */
} connection_t;

/* ============================================================
 * Reactor structure
 * ============================================================ */

typedef struct reactor {
    int            epfd;
    int            listen_fd;
    int            running;
    connection_t  *conns[MAX_CONNS];  /* fd-indexed connection table */
} reactor_t;

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/* ============================================================
 * Utility functions
 * ============================================================ */

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static connection_t *conn_create(int fd, event_callback_t cb)
{
    connection_t *conn = calloc(1, sizeof(connection_t));
    if (!conn) return NULL;
    conn->fd = fd;
    conn->callback = cb;
    return conn;
}

static void conn_destroy(reactor_t *r, connection_t *conn)
{
    if (!conn) return;
    int fd = conn->fd;
    epoll_ctl(r->epfd, EPOLL_CTL_DEL, fd, NULL);
    close(fd);
    r->conns[fd] = NULL;
    free(conn);
}

/* ============================================================
 * Event handler callbacks
 * ============================================================ */

/* Forward declarations */
static void on_read(reactor_t *r, int fd, uint32_t events);
static void on_write(reactor_t *r, int fd, uint32_t events);

/*
 * on_accept - Accept handler: called when listening socket is readable.
 * Accepts new connections and registers them with the reactor.
 */
static void on_accept(reactor_t *r, int fd, uint32_t events)
{
    (void)events;

    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);

    /* Accept all pending connections (non-blocking) */
    for (;;) {
        int conn_fd = accept(fd, (struct sockaddr *)&cli_addr, &cli_len);
        if (conn_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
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

        set_nonblocking(conn_fd);

        /* Create connection object with read handler as initial callback */
        connection_t *conn = conn_create(conn_fd, on_read);
        if (!conn) {
            close(conn_fd);
            continue;
        }
        r->conns[conn_fd] = conn;

        /* Register with epoll for read events */
        struct epoll_event ev = {
            .events  = EPOLLIN,
            .data.fd = conn_fd
        };
        if (epoll_ctl(r->epfd, EPOLL_CTL_ADD, conn_fd, &ev) < 0) {
            perror("epoll_ctl(ADD)");
            conn_destroy(r, conn);
            continue;
        }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, ip, sizeof(ip));
        printf("[+] %s:%d connected (fd=%d)\n",
               ip, ntohs(cli_addr.sin_port), conn_fd);
    }
}

/*
 * on_read - Read handler: called when a client socket is readable.
 * Reads data into the connection buffer, then switches to write mode.
 */
static void on_read(reactor_t *r, int fd, uint32_t events)
{
    connection_t *conn = r->conns[fd];
    if (!conn) return;

    if (events & (EPOLLERR | EPOLLHUP)) {
        printf("[-] fd=%d error/hangup\n", fd);
        conn_destroy(r, conn);
        return;
    }

    ssize_t nread = recv(fd, conn->rbuf, sizeof(conn->rbuf) - 1, 0);
    if (nread <= 0) {
        if (nread < 0 && errno != ECONNRESET) {
            perror("recv");
        }
        printf("[-] fd=%d disconnected\n", fd);
        conn_destroy(r, conn);
        return;
    }

    conn->rbuf[nread] = '\0';
    conn->rlen = (size_t)nread;

    /*
     * "Business logic": For echo, just copy read buffer to write buffer.
     * In a real server, this is where you'd decode, process, and encode.
     */
    memcpy(conn->wbuf, conn->rbuf, conn->rlen);
    conn->wlen = conn->rlen;
    conn->wpos = 0;

    /* Switch to write handler */
    conn->callback = on_write;

    struct epoll_event ev = {
        .events  = EPOLLOUT,
        .data.fd = fd
    };
    if (epoll_ctl(r->epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
        perror("epoll_ctl(MOD → EPOLLOUT)");
        conn_destroy(r, conn);
    }
}

/*
 * on_write - Write handler: called when a client socket is writable.
 * Sends buffered data, then switches back to read mode.
 */
static void on_write(reactor_t *r, int fd, uint32_t events)
{
    connection_t *conn = r->conns[fd];
    if (!conn) return;

    if (events & EPOLLERR) {
        printf("[-] fd=%d write error\n", fd);
        conn_destroy(r, conn);
        return;
    }

    /* Send remaining data from write buffer */
    while (conn->wpos < conn->wlen) {
        ssize_t nsent = send(fd, conn->wbuf + conn->wpos,
                             conn->wlen - conn->wpos, MSG_NOSIGNAL);
        if (nsent < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return;  /* will be called again when writable */
            }
            if (errno == EINTR) continue;
            perror("send");
            conn_destroy(r, conn);
            return;
        }
        conn->wpos += (size_t)nsent;
    }

    /* All data sent, switch back to read handler */
    conn->callback = on_read;
    conn->rlen = 0;
    conn->wlen = 0;
    conn->wpos = 0;

    struct epoll_event ev = {
        .events  = EPOLLIN,
        .data.fd = fd
    };
    if (epoll_ctl(r->epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
        perror("epoll_ctl(MOD → EPOLLIN)");
        conn_destroy(r, conn);
    }
}

/* ============================================================
 * Reactor event loop
 * ============================================================ */

static int reactor_init(reactor_t *r, int port)
{
    memset(r, 0, sizeof(*r));
    r->running = 1;

    /* Create epoll instance */
    r->epfd = epoll_create1(EPOLL_CLOEXEC);
    if (r->epfd < 0) {
        perror("epoll_create1");
        return -1;
    }

    /* Create listening socket */
    r->listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
    if (r->listen_fd < 0) {
        perror("socket");
        close(r->epfd);
        return -1;
    }

    int optval = 1;
    setsockopt(r->listen_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons((uint16_t)port);

    if (bind(r->listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(r->listen_fd);
        close(r->epfd);
        return -1;
    }

    if (listen(r->listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(r->listen_fd);
        close(r->epfd);
        return -1;
    }

    /* Register listening socket with accept handler */
    connection_t *listen_conn = conn_create(r->listen_fd, on_accept);
    if (!listen_conn) {
        close(r->listen_fd);
        close(r->epfd);
        return -1;
    }
    r->conns[r->listen_fd] = listen_conn;

    struct epoll_event ev = {
        .events  = EPOLLIN,
        .data.fd = r->listen_fd
    };
    if (epoll_ctl(r->epfd, EPOLL_CTL_ADD, r->listen_fd, &ev) < 0) {
        perror("epoll_ctl(ADD listen_fd)");
        free(listen_conn);
        close(r->listen_fd);
        close(r->epfd);
        return -1;
    }

    return 0;
}

static void reactor_run(reactor_t *r)
{
    struct epoll_event events[MAX_EVENTS];

    while (r->running && g_running) {
        int nready = epoll_wait(r->epfd, events, MAX_EVENTS, 1000);
        if (nready < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < nready; i++) {
            int fd = events[i].data.fd;
            connection_t *conn = r->conns[fd];
            if (conn && conn->callback) {
                /* Dispatch to the connection's current callback */
                conn->callback(r, fd, events[i].events);
            }
        }
    }
}

static void reactor_destroy(reactor_t *r)
{
    for (int i = 0; i < MAX_CONNS; i++) {
        if (r->conns[i]) {
            close(r->conns[i]->fd);
            free(r->conns[i]);
            r->conns[i] = NULL;
        }
    }
    if (r->epfd >= 0) close(r->epfd);
}

/* ============================================================
 * Main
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

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    reactor_t reactor;
    if (reactor_init(&reactor, port) < 0) {
        return EXIT_FAILURE;
    }

    printf("Single Reactor/Single Thread echo server on port %d\n", port);
    printf("Architecture: [epoll] → [accept_handler | read_handler | write_handler]\n\n");

    reactor_run(&reactor);
    reactor_destroy(&reactor);

    printf("\nReactor shut down.\n");
    return EXIT_SUCCESS;
}
