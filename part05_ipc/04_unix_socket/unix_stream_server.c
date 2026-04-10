/*
 * unix_stream_server.c - Unix domain stream socket server (echo server)
 *
 * Demonstrates:
 *   1. Creating a Unix domain stream socket (AF_UNIX, SOCK_STREAM)
 *   2. Binding to a socket file path
 *   3. Listening for connections
 *   4. Accepting client connections
 *   5. Echo: reading data from client and sending it back
 *   6. Proper cleanup (close sockets, unlink socket file)
 *   7. Handling SIGINT for graceful shutdown
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o unix_stream_server unix_stream_server.c
 * Usage: ./unix_stream_server
 *        (then run unix_stream_client in another terminal)
 *
 * The server creates a socket file at /tmp/unix_stream_demo.sock,
 * accepts one client at a time, and echoes back all received data.
 * Press Ctrl+C to stop the server.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/unix_stream_demo.sock"
#define BACKLOG     5
#define BUF_SIZE    4096

/* ------------------------------------------------------------------ */
/* Globals for signal handler cleanup                                  */
/* ------------------------------------------------------------------ */
static volatile sig_atomic_t g_running = 1;
static int g_listen_fd = -1;

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        unlink(SOCKET_PATH);
    }
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Signal handler for graceful shutdown                                 */
/* ------------------------------------------------------------------ */
static void handle_sigint(int signo)
{
    (void)signo;
    g_running = 0;
}

/* ------------------------------------------------------------------ */
/* Handle a single client connection (echo loop)                       */
/* ------------------------------------------------------------------ */
static void handle_client(int client_fd)
{
    char buf[BUF_SIZE];
    ssize_t n;

    printf("  [server] Client connected (fd=%d)\n", client_fd);

    /* Echo loop: read from client, write back */
    while ((n = read(client_fd, buf, sizeof(buf))) > 0) {
        printf("  [server] Received %zd bytes: \"%.*s\"\n", n, (int)n, buf);

        /* Echo the data back to the client */
        ssize_t total_written = 0;
        while (total_written < n) {
            ssize_t nw = write(client_fd, buf + total_written,
                               (size_t)(n - total_written));
            if (nw == -1) {
                if (errno == EINTR)
                    continue;
                perror("write");
                break;
            }
            total_written += nw;
        }
    }

    if (n == -1 && errno != EINTR) {
        perror("read (client)");
    }

    printf("  [server] Client disconnected (fd=%d)\n", client_fd);
    close(client_fd);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("unix_stream_server - Unix Domain Stream Socket Server\n");
    printf("=====================================================\n\n");

    /*
     * Step 1: Set up signal handler for graceful shutdown.
     */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;  /* do NOT use SA_RESTART so accept() can be interrupted */
    if (sigaction(SIGINT, &sa, NULL) == -1)
        die("sigaction");

    /*
     * Step 2: Create the Unix domain stream socket.
     */
    g_listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (g_listen_fd == -1)
        die("socket");

    printf("Step 1: Created Unix domain stream socket (fd=%d)\n", g_listen_fd);

    /*
     * Step 3: Remove any leftover socket file from a previous run.
     *
     * If we don't do this, bind() will fail with EADDRINUSE.
     */
    unlink(SOCKET_PATH);

    /*
     * Step 4: Bind to the socket file path.
     */
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;

    /*
     * Check path length. sun_path is typically 108 bytes.
     * We use sizeof(addr.sun_path) - 1 to ensure null termination.
     */
    if (strlen(SOCKET_PATH) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "Socket path too long (max %zu)\n", sizeof(addr.sun_path) - 1);
        close(g_listen_fd);
        exit(EXIT_FAILURE);
    }
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (bind(g_listen_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1)
        die("bind");

    printf("Step 2: Bound to '%s'\n", SOCKET_PATH);

    /*
     * Step 5: Listen for incoming connections.
     */
    if (listen(g_listen_fd, BACKLOG) == -1)
        die("listen");

    printf("Step 3: Listening (backlog=%d)\n", BACKLOG);
    printf("\nServer ready. Waiting for connections...\n");
    printf("(Press Ctrl+C to stop)\n\n");

    /*
     * Step 6: Accept loop.
     *
     * This simple server handles one client at a time (iterative).
     * For concurrent handling, use fork() or I/O multiplexing.
     */
    while (g_running) {
        struct sockaddr_un client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_fd = accept(g_listen_fd, (struct sockaddr *)&client_addr, &client_len);
        if (client_fd == -1) {
            if (errno == EINTR) {
                /* Interrupted by signal (likely SIGINT) */
                continue;
            }
            perror("accept");
            continue;
        }

        handle_client(client_fd);
    }

    /*
     * Step 7: Cleanup.
     */
    printf("\nShutting down...\n");
    close(g_listen_fd);
    g_listen_fd = -1;

    if (unlink(SOCKET_PATH) == -1 && errno != ENOENT) {
        perror("unlink");
    } else {
        printf("Socket file '%s' removed.\n", SOCKET_PATH);
    }

    printf("Server stopped.\n");
    return 0;
}
