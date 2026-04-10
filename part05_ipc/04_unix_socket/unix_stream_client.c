/*
 * unix_stream_client.c - Unix domain stream socket client
 *
 * Demonstrates:
 *   1. Creating a Unix domain stream socket
 *   2. Connecting to a Unix domain server
 *   3. Sending data and receiving echo reply
 *   4. Multiple request-response exchanges
 *   5. Proper shutdown and cleanup
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o unix_stream_client unix_stream_client.c
 * Usage: ./unix_stream_client
 *        (ensure unix_stream_server is running first)
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define SOCKET_PATH "/tmp/unix_stream_demo.sock"
#define BUF_SIZE    4096

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Send a message and receive the echo reply                           */
/* ------------------------------------------------------------------ */
static int send_and_receive(int sockfd, const char *message)
{
    size_t len = strlen(message);

    /* Send the message */
    ssize_t nw = write(sockfd, message, len);
    if (nw == -1) {
        perror("write");
        return -1;
    }
    printf("  [client] Sent %zd bytes: \"%s\"\n", nw, message);

    /* Receive the echo reply */
    char buf[BUF_SIZE];
    ssize_t nr = read(sockfd, buf, sizeof(buf) - 1);
    if (nr == -1) {
        perror("read");
        return -1;
    }
    if (nr == 0) {
        printf("  [client] Server closed connection.\n");
        return -1;
    }

    buf[nr] = '\0';
    printf("  [client] Received %zd bytes: \"%s\"\n", nr, buf);

    /* Verify echo */
    if ((size_t)nr == len && memcmp(message, buf, len) == 0) {
        printf("  [client] Echo verified - OK\n\n");
    } else {
        printf("  [client] Echo mismatch!\n\n");
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("unix_stream_client - Unix Domain Stream Socket Client\n");
    printf("=====================================================\n\n");

    /*
     * Step 1: Create a Unix domain stream socket.
     */
    int sockfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sockfd == -1)
        die("socket");

    printf("Step 1: Created Unix domain stream socket (fd=%d)\n", sockfd);

    /*
     * Step 2: Connect to the server's socket file.
     */
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;

    if (strlen(SOCKET_PATH) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "Socket path too long (max %zu)\n", sizeof(addr.sun_path) - 1);
        close(sockfd);
        exit(EXIT_FAILURE);
    }
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    printf("Step 2: Connecting to '%s'...\n", SOCKET_PATH);

    if (connect(sockfd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        if (errno == ENOENT) {
            fprintf(stderr, "Error: Socket file '%s' not found.\n", SOCKET_PATH);
            fprintf(stderr, "       Make sure the server (unix_stream_server) is running.\n");
        } else if (errno == ECONNREFUSED) {
            fprintf(stderr, "Error: Connection refused. Server may not be listening.\n");
        }
        close(sockfd);
        die("connect");
    }

    printf("  Connected to server!\n\n");

    /*
     * Step 3: Send multiple messages and receive echo replies.
     */
    printf("=== Sending messages ===\n\n");

    const char *messages[] = {
        "Hello, Unix domain socket!",
        "This is message number 2.",
        "Testing echo with special chars: <>&\"'",
        "Final message from client.",
    };
    int num_messages = (int)(sizeof(messages) / sizeof(messages[0]));

    for (int i = 0; i < num_messages; i++) {
        if (send_and_receive(sockfd, messages[i]) == -1) {
            break;
        }

        /* Small delay between messages */
        usleep(50000);
    }

    /*
     * Step 4: Demonstrate getting peer credentials (Linux-specific).
     *
     * SO_PEERCRED allows us to get the PID, UID, and GID of the
     * process on the other end of the socket.
     */
    printf("=== Peer Credentials ===\n\n");

    struct ucred peer_cred;
    socklen_t cred_len = sizeof(peer_cred);

    if (getsockopt(sockfd, SOL_SOCKET, SO_PEERCRED, &peer_cred, &cred_len) == -1) {
        perror("getsockopt SO_PEERCRED");
    } else {
        printf("  Server process credentials:\n");
        printf("    PID: %d\n", peer_cred.pid);
        printf("    UID: %d\n", peer_cred.uid);
        printf("    GID: %d\n", peer_cred.gid);
    }

    /*
     * Step 5: Close the connection.
     *
     * shutdown() signals the server that we're done sending.
     * The server's read() will return 0 (EOF).
     */
    printf("\nStep 3: Closing connection...\n");

    if (shutdown(sockfd, SHUT_WR) == -1) {
        perror("shutdown");
    }

    /* Read any remaining data from server */
    char buf[BUF_SIZE];
    ssize_t n;
    while ((n = read(sockfd, buf, sizeof(buf))) > 0) {
        /* drain */
    }

    close(sockfd);
    printf("  Connection closed.\n");

    printf("\nClient done.\n");
    return 0;
}
