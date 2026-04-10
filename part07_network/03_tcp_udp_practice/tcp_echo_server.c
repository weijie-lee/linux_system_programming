/*
 * tcp_echo_server.c - TCP echo server handling multiple clients sequentially
 *
 * Accepts clients in a loop. For each client, echoes back whatever it sends
 * until the client disconnects, then accepts the next client.
 *
 * Usage: ./tcp_echo_server <port>
 * Example: ./tcp_echo_server 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_echo_server tcp_echo_server.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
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

/*
 * handle_client - Echo loop for a single client connection.
 * Reads data and sends it back until the client disconnects or an error occurs.
 */
static void handle_client(int conn_fd, const char *cli_ip, int cli_port)
{
    char buf[BUF_SIZE];

    printf("[%s:%d] Client connected.\n", cli_ip, cli_port);

    for (;;) {
        ssize_t nread = recv(conn_fd, buf, sizeof(buf), 0);
        if (nread < 0) {
            if (errno == EINTR) {
                continue;  /* interrupted by signal, retry */
            }
            perror("recv");
            break;
        }
        if (nread == 0) {
            printf("[%s:%d] Client disconnected.\n", cli_ip, cli_port);
            break;
        }

        /* Echo the received data back to the client */
        const char *p = buf;
        size_t remaining = (size_t)nread;

        while (remaining > 0) {
            ssize_t nwritten = send(conn_fd, p, remaining, 0);
            if (nwritten < 0) {
                if (errno == EINTR) {
                    continue;
                }
                perror("send");
                goto done;
            }
            p += nwritten;
            remaining -= (size_t)nwritten;
        }

        /* Print a preview of the echoed data */
        buf[nread] = '\0';  /* safe: nread < BUF_SIZE guaranteed */
        printf("[%s:%d] Echoed %zd bytes: \"%.*s%s\"\n",
               cli_ip, cli_port, nread,
               (nread > 64) ? 64 : (int)nread, buf,
               (nread > 64) ? "..." : "");
    }

done:
    close(conn_fd);
    printf("[%s:%d] Connection closed.\n", cli_ip, cli_port);
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: invalid port number '%s'\n", argv[1]);
        return EXIT_FAILURE;
    }

    /* Ignore SIGPIPE, handle SIGINT/SIGTERM for graceful shutdown */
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
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEADDR)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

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

    printf("TCP echo server listening on port %d (Ctrl+C to stop)\n", port);

    /* Main accept loop: handle one client at a time */
    while (g_running) {
        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);

        int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
        if (conn_fd < 0) {
            if (errno == EINTR) {
                continue;  /* interrupted by signal */
            }
            perror("accept");
            break;
        }

        char cli_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
        int cli_port = ntohs(cli_addr.sin_port);

        handle_client(conn_fd, cli_ip, cli_port);
    }

    close(listen_fd);
    printf("\nServer shut down.\n");
    return EXIT_SUCCESS;
}
