/*
 * udp_server.c - UDP echo server using recvfrom/sendto
 *
 * Binds to a port and echoes back any datagram received from any client.
 * Since UDP is connectionless, a single socket handles all clients.
 *
 * Usage: ./udp_server <port>
 * Example: ./udp_server 9001
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o udp_server udp_server.c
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
        fprintf(stderr, "Error: invalid port number '%s'\n", argv[1]);
        return EXIT_FAILURE;
    }

    signal(SIGINT,  signal_handler);
    signal(SIGTERM, signal_handler);

    /* Create a UDP socket */
    int sock_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Bind to the specified port */
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family      = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    serv_addr.sin_port        = htons((uint16_t)port);

    if (bind(sock_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("bind");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    printf("UDP echo server listening on port %d (Ctrl+C to stop)\n", port);

    char buf[BUF_SIZE];

    while (g_running) {
        struct sockaddr_in cli_addr;
        socklen_t cli_len = sizeof(cli_addr);

        /* Receive a datagram and record the sender's address */
        ssize_t nrecv = recvfrom(sock_fd, buf, sizeof(buf) - 1, 0,
                                 (struct sockaddr *)&cli_addr, &cli_len);
        if (nrecv < 0) {
            if (errno == EINTR) {
                continue;  /* interrupted by signal */
            }
            perror("recvfrom");
            break;
        }

        char cli_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
        int cli_port = ntohs(cli_addr.sin_port);

        buf[nrecv] = '\0';
        printf("[%s:%d] Received %zd bytes: \"%s\"\n",
               cli_ip, cli_port, nrecv, buf);

        /* Echo the datagram back to the sender */
        ssize_t nsent = sendto(sock_fd, buf, (size_t)nrecv, 0,
                               (struct sockaddr *)&cli_addr, cli_len);
        if (nsent < 0) {
            perror("sendto");
            /* For UDP, a sendto failure is not fatal; continue serving */
            continue;
        }

        printf("[%s:%d] Echoed %zd bytes\n", cli_ip, cli_port, nsent);
    }

    close(sock_fd);
    printf("\nUDP server shut down.\n");
    return EXIT_SUCCESS;
}
