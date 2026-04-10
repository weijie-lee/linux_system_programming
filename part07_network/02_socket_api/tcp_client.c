/*
 * tcp_client.c - Basic TCP client demonstrating the socket API
 *
 * Connects to a TCP server, sends a message, receives the response,
 * and closes the connection.
 *
 * Usage: ./tcp_client <server_ip> <port>
 * Example: ./tcp_client 127.0.0.1 8080
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_client tcp_client.c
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

#define BUF_SIZE    1024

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

    /* Step 1: Create a TCP socket */
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Step 2: Prepare server address */
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port   = htons((uint16_t)port);

    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        fprintf(stderr, "Error: invalid address '%s'\n", server_ip);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    /* Step 3: Connect to the server (triggers 3-way handshake) */
    printf("Connecting to %s:%d ...\n", server_ip, port);
    if (connect(sock_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }
    printf("Connected!\n");

    /* Step 4: Send a message to the server */
    const char *message = "Hello from client!";
    ssize_t nwritten = send(sock_fd, message, strlen(message), 0);
    if (nwritten < 0) {
        perror("send");
        close(sock_fd);
        return EXIT_FAILURE;
    }
    printf("Sent %zd bytes: \"%s\"\n", nwritten, message);

    /* Step 5: Receive the server's response */
    char buf[BUF_SIZE];
    ssize_t nread = recv(sock_fd, buf, sizeof(buf) - 1, 0);
    if (nread < 0) {
        perror("recv");
        close(sock_fd);
        return EXIT_FAILURE;
    }
    if (nread == 0) {
        printf("Server closed the connection.\n");
    } else {
        buf[nread] = '\0';
        printf("Received %zd bytes: \"%s\"\n", nread, buf);
    }

    /* Step 6: Close the connection (triggers 4-way teardown) */
    close(sock_fd);
    printf("Connection closed.\n");

    return EXIT_SUCCESS;
}
