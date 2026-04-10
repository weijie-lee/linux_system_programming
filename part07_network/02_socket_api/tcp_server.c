/*
 * tcp_server.c - Basic TCP server demonstrating the socket API lifecycle
 *
 * Creates a TCP socket, binds to a specified port, listens for one client,
 * receives data, sends a response, and closes the connection.
 *
 * Usage: ./tcp_server <port>
 * Example: ./tcp_server 8080
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_server tcp_server.c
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
#define BUF_SIZE    1024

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

    /* Ignore SIGPIPE to avoid crashing when writing to a closed connection */
    signal(SIGPIPE, SIG_IGN);

    /* Step 1: Create a TCP socket */
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Step 2: Set SO_REUSEADDR so we can restart the server quickly */
    int optval = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEADDR)");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* Step 3: Bind to the specified port on all interfaces */
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family      = AF_INET;
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);  /* 0.0.0.0 */
    serv_addr.sin_port        = htons((uint16_t)port);

    if (bind(listen_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* Step 4: Start listening for incoming connections */
    if (listen(listen_fd, BACKLOG) < 0) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("Server listening on port %d ...\n", port);

    /* Step 5: Accept one client connection */
    struct sockaddr_in cli_addr;
    socklen_t cli_len = sizeof(cli_addr);

    int conn_fd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len);
    if (conn_fd < 0) {
        perror("accept");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* Convert client IP to string for display */
    char cli_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &cli_addr.sin_addr, cli_ip, sizeof(cli_ip));
    printf("Accepted connection from %s:%d (fd=%d)\n",
           cli_ip, ntohs(cli_addr.sin_port), conn_fd);

    /* Step 6: Receive data from the client */
    char buf[BUF_SIZE];
    ssize_t nread = recv(conn_fd, buf, sizeof(buf) - 1, 0);
    if (nread < 0) {
        perror("recv");
        close(conn_fd);
        close(listen_fd);
        return EXIT_FAILURE;
    }
    if (nread == 0) {
        printf("Client disconnected before sending data.\n");
        close(conn_fd);
        close(listen_fd);
        return EXIT_SUCCESS;
    }

    buf[nread] = '\0';
    printf("Received %zd bytes: \"%s\"\n", nread, buf);

    /* Step 7: Send a response back to the client */
    const char *response = "Hello from server!";
    ssize_t nwritten = send(conn_fd, response, strlen(response), 0);
    if (nwritten < 0) {
        perror("send");
    } else {
        printf("Sent %zd bytes: \"%s\"\n", nwritten, response);
    }

    /* Step 8: Close connections */
    close(conn_fd);
    close(listen_fd);
    printf("Server shut down.\n");

    return EXIT_SUCCESS;
}
