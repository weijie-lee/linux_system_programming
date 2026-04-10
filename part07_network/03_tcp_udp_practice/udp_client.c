/*
 * udp_client.c - Interactive UDP echo client
 *
 * Sends datagrams to a UDP echo server and prints the echoed response.
 * Type "quit" or Ctrl+D to exit.
 *
 * Usage: ./udp_client <server_ip> <port>
 * Example: ./udp_client 127.0.0.1 9001
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o udp_client udp_client.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define BUF_SIZE    4096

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

    /* Create a UDP socket */
    int sock_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* Prepare the server address */
    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port   = htons((uint16_t)port);

    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        fprintf(stderr, "Error: invalid address '%s'\n", server_ip);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    /*
     * Optional: connect() on a UDP socket sets the default destination.
     * After this we can use send/recv instead of sendto/recvfrom.
     * It also causes the kernel to return ICMP errors as ECONNREFUSED.
     */
    if (connect(sock_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    printf("UDP client ready. Server: %s:%d\n", server_ip, port);
    printf("Type a message and press Enter (type 'quit' or Ctrl+D to exit):\n");

    /* Set a 3-second receive timeout to avoid hanging if server is down */
    struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
    if (setsockopt(sock_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt(SO_RCVTIMEO)");
        /* Non-fatal: continue without timeout */
    }

    char line[BUF_SIZE];
    char recv_buf[BUF_SIZE];

    while (printf("> "), fflush(stdout),
           fgets(line, sizeof(line), stdin) != NULL) {

        /* Remove trailing newline */
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            line[--len] = '\0';
        }

        if (strcmp(line, "quit") == 0) {
            break;
        }

        if (len == 0) {
            continue;
        }

        /* Send datagram to the server */
        ssize_t nsent = send(sock_fd, line, len, 0);
        if (nsent < 0) {
            perror("send");
            break;
        }

        /* Receive the echoed datagram */
        ssize_t nrecv = recv(sock_fd, recv_buf, sizeof(recv_buf) - 1, 0);
        if (nrecv < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                printf("Timeout: no response from server.\n");
                continue;
            }
            perror("recv");
            break;
        }

        recv_buf[nrecv] = '\0';
        printf("Echo: \"%s\"\n", recv_buf);
    }

    close(sock_fd);
    printf("Client exited.\n");
    return EXIT_SUCCESS;
}
