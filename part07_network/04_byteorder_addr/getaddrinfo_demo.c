/*
 * getaddrinfo_demo.c - Demonstrates hostname resolution and protocol-independent
 *                      client connection using getaddrinfo
 *
 * Resolves a hostname, prints all addresses, and optionally connects to the
 * first successful address (TCP).
 *
 * Usage: ./getaddrinfo_demo <hostname> <port_or_service>
 * Examples:
 *   ./getaddrinfo_demo www.example.com 80
 *   ./getaddrinfo_demo localhost http
 *   ./getaddrinfo_demo ::1 8080
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o getaddrinfo_demo getaddrinfo_demo.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netdb.h>
#include <arpa/inet.h>

/*
 * get_addr_string - Convert a sockaddr to a human-readable IP string.
 * Handles both IPv4 and IPv6 transparently.
 */
static const char *get_addr_string(const struct sockaddr *sa,
                                   char *buf, size_t buflen)
{
    if (sa->sa_family == AF_INET) {
        const struct sockaddr_in *sin = (const struct sockaddr_in *)sa;
        return inet_ntop(AF_INET, &sin->sin_addr, buf, (socklen_t)buflen);
    } else if (sa->sa_family == AF_INET6) {
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)sa;
        return inet_ntop(AF_INET6, &sin6->sin6_addr, buf, (socklen_t)buflen);
    }
    return "(unknown AF)";
}

/*
 * get_port - Extract port number from a sockaddr.
 */
static int get_port(const struct sockaddr *sa)
{
    if (sa->sa_family == AF_INET) {
        const struct sockaddr_in *sin = (const struct sockaddr_in *)sa;
        return ntohs(sin->sin_port);
    } else if (sa->sa_family == AF_INET6) {
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)sa;
        return ntohs(sin6->sin6_port);
    }
    return -1;
}

/*
 * family_to_string - Return string name for address family.
 */
static const char *family_to_string(int family)
{
    switch (family) {
    case AF_INET:   return "IPv4";
    case AF_INET6:  return "IPv6";
    case AF_UNSPEC: return "Unspecified";
    default:        return "Unknown";
    }
}

/*
 * socktype_to_string - Return string name for socket type.
 */
static const char *socktype_to_string(int socktype)
{
    switch (socktype) {
    case SOCK_STREAM: return "STREAM (TCP)";
    case SOCK_DGRAM:  return "DGRAM (UDP)";
    case SOCK_RAW:    return "RAW";
    default:          return "Unknown";
    }
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <hostname> <port_or_service>\n", argv[0]);
        fprintf(stderr, "Examples:\n");
        fprintf(stderr, "  %s www.example.com 80\n", argv[0]);
        fprintf(stderr, "  %s localhost http\n", argv[0]);
        return EXIT_FAILURE;
    }

    const char *hostname = argv[1];
    const char *service  = argv[2];

    /* ============================
     * Part 1: Resolve all addresses
     * ============================ */
    printf("=== Resolving: %s port %s ===\n\n", hostname, service);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;     /* both IPv4 and IPv6 */
    hints.ai_socktype = SOCK_STREAM;   /* TCP */
    hints.ai_flags    = AI_ADDRCONFIG; /* only return configured address types */

    struct addrinfo *result = NULL;
    int gai_err = getaddrinfo(hostname, service, &hints, &result);
    if (gai_err != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(gai_err));
        return EXIT_FAILURE;
    }

    /* Enumerate all returned addresses */
    int count = 0;
    char addr_str[INET6_ADDRSTRLEN];

    printf("Resolved addresses:\n");
    for (struct addrinfo *rp = result; rp != NULL; rp = rp->ai_next) {
        count++;
        get_addr_string(rp->ai_addr, addr_str, sizeof(addr_str));

        printf("  [%d] %s  %s  port %d",
               count,
               family_to_string(rp->ai_family),
               addr_str,
               get_port(rp->ai_addr));

        printf("  (%s, protocol=%d)\n",
               socktype_to_string(rp->ai_socktype),
               rp->ai_protocol);

        if (rp->ai_canonname) {
            printf("       Canonical name: %s\n", rp->ai_canonname);
        }
    }
    printf("\nTotal: %d address(es) found.\n\n", count);

    /* =======================================
     * Part 2: Protocol-independent connection
     * ======================================= */
    printf("=== Attempting connection (protocol-independent) ===\n\n");

    int sock_fd = -1;
    struct addrinfo *connected_rp = NULL;

    /*
     * The standard pattern: try each address in order until one succeeds.
     * This works for both IPv4 and IPv6 without any protocol-specific code.
     */
    for (struct addrinfo *rp = result; rp != NULL; rp = rp->ai_next) {
        get_addr_string(rp->ai_addr, addr_str, sizeof(addr_str));
        printf("Trying %s %s port %d ... ",
               family_to_string(rp->ai_family), addr_str,
               get_port(rp->ai_addr));
        fflush(stdout);

        sock_fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock_fd < 0) {
            printf("socket() failed: %s\n", strerror(errno));
            continue;
        }

        /* Set a short connect timeout for demo purposes */
        struct timeval tv = { .tv_sec = 3, .tv_usec = 0 };
        setsockopt(sock_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        if (connect(sock_fd, rp->ai_addr, rp->ai_addrlen) == 0) {
            printf("connected!\n");
            connected_rp = rp;
            break;
        }

        printf("connect() failed: %s\n", strerror(errno));
        close(sock_fd);
        sock_fd = -1;
    }

    if (sock_fd < 0 || connected_rp == NULL) {
        printf("\nFailed to connect to any address.\n");
        freeaddrinfo(result);
        return EXIT_FAILURE;
    }

    /* Print local address info */
    struct sockaddr_storage local_addr;
    socklen_t local_len = sizeof(local_addr);
    if (getsockname(sock_fd, (struct sockaddr *)&local_addr, &local_len) == 0) {
        get_addr_string((struct sockaddr *)&local_addr, addr_str, sizeof(addr_str));
        printf("\nLocal address:  %s port %d\n",
               addr_str, get_port((struct sockaddr *)&local_addr));
    }

    /* Print remote address info */
    struct sockaddr_storage remote_addr;
    socklen_t remote_len = sizeof(remote_addr);
    if (getpeername(sock_fd, (struct sockaddr *)&remote_addr, &remote_len) == 0) {
        get_addr_string((struct sockaddr *)&remote_addr, addr_str, sizeof(addr_str));
        printf("Remote address: %s port %d\n",
               addr_str, get_port((struct sockaddr *)&remote_addr));
    }

    printf("\nConnection established successfully. Closing.\n");
    close(sock_fd);

    freeaddrinfo(result);
    return EXIT_SUCCESS;
}
