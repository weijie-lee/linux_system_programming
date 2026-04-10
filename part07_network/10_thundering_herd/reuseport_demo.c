/*
 * reuseport_demo.c - Multiple worker processes with SO_REUSEPORT
 *
 * Demonstrates SO_REUSEPORT: each worker process creates its own socket,
 * binds to the same port, and accepts connections independently.
 * The kernel distributes incoming connections across workers using a hash
 * of the 4-tuple (src_ip, src_port, dst_ip, dst_port).
 *
 * Usage: ./reuseport_demo <port> [num_workers]
 * Example: ./reuseport_demo 9000 4
 * Default workers: 4
 *
 * Test: for i in $(seq 1 20); do echo "hello $i" | nc 127.0.0.1 9000 & done; wait
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o reuseport_demo reuseport_demo.c
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BACKLOG         128
#define BUF_SIZE        1024
#define DEFAULT_WORKERS 4

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int sig)
{
    (void)sig;
    g_running = 0;
}

/*
 * create_reuseport_socket - Create a TCP socket with SO_REUSEPORT and
 * bind+listen on the specified port.
 *
 * Each worker process calls this independently. With SO_REUSEPORT,
 * multiple processes can bind to the exact same address:port.
 */
static int create_reuseport_socket(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }

    /* SO_REUSEPORT is the key: allows multiple sockets on same port */
    int optval = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEPORT)");
        close(fd);
        return -1;
    }

    /* Also set SO_REUSEADDR for good measure */
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons((uint16_t)port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(fd);
        return -1;
    }

    if (listen(fd, BACKLOG) < 0) {
        perror("listen");
        close(fd);
        return -1;
    }

    return fd;
}

/*
 * worker_process - Each worker creates its own socket, binds to the same port
 * (thanks to SO_REUSEPORT), and accepts/handles connections independently.
 *
 * The kernel distributes new connections across all workers' accept queues.
 */
static void worker_process(int worker_id, int port)
{
    /* Each worker creates its own socket (not sharing fd from parent!) */
    int listen_fd = create_reuseport_socket(port);
    if (listen_fd < 0) {
        fprintf(stderr, "[Worker %d] Failed to create socket\n", worker_id);
        _exit(EXIT_FAILURE);
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    printf("[Worker %d] PID=%d, listening on port %d (own socket fd=%d)\n",
           worker_id, getpid(), port, listen_fd);

    int conn_count = 0;

    while (g_running) {
        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);

        int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
        if (conn_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        conn_count++;

        char cli_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
        printf("[Worker %d] Accepted connection #%d from %s:%d\n",
               worker_id, conn_count, cli_ip, ntohs(cli_addr.sin_port));

        /* Simple echo: read and send back */
        char buf[BUF_SIZE];
        for (;;) {
            ssize_t nread = recv(conn_fd, buf, sizeof(buf) - 1, 0);
            if (nread <= 0) break;

            /* Prepend worker ID to echo response so we can see distribution */
            char response[BUF_SIZE + 64];
            buf[nread] = '\0';
            int rlen = snprintf(response, sizeof(response),
                                "[Worker %d, PID %d] %s",
                                worker_id, getpid(), buf);

            ssize_t nsent = send(conn_fd, response, (size_t)rlen, MSG_NOSIGNAL);
            if (nsent < 0) break;
        }

        close(conn_fd);
    }

    printf("[Worker %d] Exiting. Handled %d connections.\n",
           worker_id, conn_count);
    close(listen_fd);
    _exit(EXIT_SUCCESS);
}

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

    int num_workers = (argc == 3) ? atoi(argv[2]) : DEFAULT_WORKERS;
    if (num_workers <= 0 || num_workers > 64) {
        fprintf(stderr, "Error: num_workers must be 1-64\n");
        return EXIT_FAILURE;
    }

    printf("=== SO_REUSEPORT Demo ===\n");
    printf("Port: %d, Workers: %d\n", port, num_workers);
    printf("Each worker creates its own socket bound to the same port.\n");
    printf("The kernel distributes connections across workers.\n\n");

    /* Install signal handler in parent */
    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    /* Fork worker processes */
    pid_t pids[64];
    for (int i = 0; i < num_workers; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            /* Kill already-started workers */
            for (int j = 0; j < i; j++) {
                kill(pids[j], SIGTERM);
            }
            return EXIT_FAILURE;
        }
        if (pid == 0) {
            /* Child process: become a worker */
            worker_process(i, port);
            /* worker_process calls _exit(), should not reach here */
            _exit(EXIT_SUCCESS);
        }
        pids[i] = pid;
    }

    printf("\n[Master] All %d workers started. Press Ctrl+C to stop.\n\n", num_workers);

    /* Parent: wait for signal, then terminate workers */
    while (g_running) {
        /* Check if any child exited unexpectedly */
        int status;
        pid_t pid = waitpid(-1, &status, WNOHANG);
        if (pid > 0) {
            printf("[Master] Worker PID=%d exited (status=%d)\n",
                   pid, WEXITSTATUS(status));
        }
        usleep(100000);  /* 100ms check interval */
    }

    printf("\n[Master] Shutting down workers...\n");

    /* Send SIGTERM to all workers */
    for (int i = 0; i < num_workers; i++) {
        kill(pids[i], SIGTERM);
    }

    /* Wait for all workers to exit */
    for (int i = 0; i < num_workers; i++) {
        int status;
        waitpid(pids[i], &status, 0);
    }

    printf("[Master] All workers terminated. Goodbye.\n");
    return EXIT_SUCCESS;
}
