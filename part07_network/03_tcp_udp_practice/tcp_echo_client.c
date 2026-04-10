/*
 * tcp_echo_client.c - Interactive TCP echo client
 *
 * Connects to a TCP echo server, reads lines from stdin, sends them to the
 * server, and prints the echoed response. Type "quit" or Ctrl+D to exit.
 *
 * Usage: ./tcp_echo_client <server_ip> <port>
 * Example: ./tcp_echo_client 127.0.0.1 9000
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_echo_client tcp_echo_client.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BUF_SIZE    4096

/*
 * recv_all - Receive exactly 'expected' bytes (or until EOF/error).
 * For an echo server, we expect to receive back exactly what we sent.
 */
static ssize_t recv_all(int fd, char *buf, size_t expected)
{
    size_t total = 0;

    while (total < expected) {
        ssize_t n = recv(fd, buf + total, expected - total, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (n == 0) break;  /* server closed connection */
        total += (size_t)n;
    }

    return (ssize_t)total;
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *server_ip = argv[1];
    int port = atoi(argv[2]);
    if (port <= 0 || port > 65535) {
        fprintf(stderr, "Error: invalid port number '%s'\n", argv[2]);
        return EXIT_FAILURE;
    }

    /* Create socket */
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Connect to server */
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port   = htons((uint16_t)port);

    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        fprintf(stderr, "Error: invalid address '%s'\n", server_ip);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    if (connect(sock_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    printf("Connected to %s:%d\n", server_ip, port);
    printf("Type a message and press Enter (type 'quit' or Ctrl+D to exit):\n");

    /* Interactive echo loop */
    char line[BUF_SIZE];
    char recv_buf[BUF_SIZE];

    while (printf("> "), fflush(stdout),
           fgets(line, sizeof(line), stdin) != NULL) {

        /* Remove trailing newline */
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            line[--len] = '\0';
        }

        /* Check for quit command */
        if (strcmp(line, "quit") == 0) {
            break;
        }

        if (len == 0) {
            continue;  /* skip empty lines */
        }

        /* Send the message */
        ssize_t nsent = send(sock_fd, line, len, 0);
        if (nsent < 0) {
            perror("send");
            break;
        }

        /* Receive the echo */
        ssize_t nrecv = recv_all(sock_fd, recv_buf, (size_t)nsent);
        if (nrecv < 0) {
            perror("recv");
            break;
        }
        if (nrecv == 0) {
            printf("Server closed the connection.\n");
            break;
        }

        recv_buf[nrecv] = '\0';
        printf("Echo: \"%s\"\n", recv_buf);
    }

    close(sock_fd);
    printf("Disconnected.\n");
    return EXIT_SUCCESS;
}
