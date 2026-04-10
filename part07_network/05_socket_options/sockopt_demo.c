/*
 * sockopt_demo.c - Demonstrates setting and getting various socket options
 *
 * Shows SO_REUSEADDR, TCP_NODELAY, SO_KEEPALIVE, SO_RCVBUF/SO_SNDBUF,
 * SO_LINGER, SO_RCVTIMEO, and their effects. Also demonstrates quick
 * server restart with SO_REUSEADDR.
 *
 * Usage: ./sockopt_demo [port]
 * Default port: 9999
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o sockopt_demo sockopt_demo.c
 */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

#define DEFAULT_PORT    9999

/*
 * print_separator - Print a visual section separator.
 */
static void print_separator(const char *title)
{
    printf("\n========================================\n");
    printf("  %s\n", title);
    printf("========================================\n\n");
}

/*
 * get_int_sockopt - Get an integer socket option and print its value.
 */
static void get_int_sockopt(int fd, int level, int optname, const char *name)
{
    int val = 0;
    socklen_t len = sizeof(val);

    if (getsockopt(fd, level, optname, &val, &len) < 0) {
        printf("  %-20s = (error: %s)\n", name, strerror(errno));
    } else {
        printf("  %-20s = %d\n", name, val);
    }
}

/*
 * demo_default_options - Show default values of common socket options.
 */
static void demo_default_options(int tcp_fd)
{
    print_separator("Default Socket Options (TCP)");

    printf("SOL_SOCKET options:\n");
    get_int_sockopt(tcp_fd, SOL_SOCKET, SO_REUSEADDR,  "SO_REUSEADDR");
    get_int_sockopt(tcp_fd, SOL_SOCKET, SO_REUSEPORT,  "SO_REUSEPORT");
    get_int_sockopt(tcp_fd, SOL_SOCKET, SO_KEEPALIVE,  "SO_KEEPALIVE");
    get_int_sockopt(tcp_fd, SOL_SOCKET, SO_RCVBUF,     "SO_RCVBUF");
    get_int_sockopt(tcp_fd, SOL_SOCKET, SO_SNDBUF,     "SO_SNDBUF");

    /* SO_LINGER */
    struct linger lg;
    socklen_t lg_len = sizeof(lg);
    if (getsockopt(tcp_fd, SOL_SOCKET, SO_LINGER, &lg, &lg_len) == 0) {
        printf("  %-20s = { l_onoff=%d, l_linger=%d }\n",
               "SO_LINGER", lg.l_onoff, lg.l_linger);
    }

    /* SO_RCVTIMEO */
    struct timeval tv;
    socklen_t tv_len = sizeof(tv);
    if (getsockopt(tcp_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, &tv_len) == 0) {
        printf("  %-20s = %ld.%06ld s\n",
               "SO_RCVTIMEO", (long)tv.tv_sec, (long)tv.tv_usec);
    }

    printf("\nIPPROTO_TCP options:\n");
    get_int_sockopt(tcp_fd, IPPROTO_TCP, TCP_NODELAY,   "TCP_NODELAY");
#ifdef TCP_KEEPIDLE
    get_int_sockopt(tcp_fd, IPPROTO_TCP, TCP_KEEPIDLE,  "TCP_KEEPIDLE");
    get_int_sockopt(tcp_fd, IPPROTO_TCP, TCP_KEEPINTVL, "TCP_KEEPINTVL");
    get_int_sockopt(tcp_fd, IPPROTO_TCP, TCP_KEEPCNT,   "TCP_KEEPCNT");
#endif
}

/*
 * demo_reuseaddr - Demonstrate SO_REUSEADDR for quick server restart.
 */
static void demo_reuseaddr(int port)
{
    print_separator("SO_REUSEADDR Demo");

    /*
     * First, create a socket, bind, listen, then close.
     * The port may stay in TIME_WAIT if a connection was made.
     * With SO_REUSEADDR, we can immediately bind again.
     */
    int fd1 = socket(AF_INET, SOCK_STREAM, 0);
    if (fd1 < 0) {
        perror("socket");
        return;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons((uint16_t)port);

    /* Try binding WITHOUT SO_REUSEADDR first (should succeed on fresh port) */
    if (bind(fd1, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        printf("First bind failed: %s\n", strerror(errno));
        close(fd1);
        return;
    }

    if (listen(fd1, 5) < 0) {
        perror("listen");
        close(fd1);
        return;
    }
    printf("First socket: bound and listening on port %d (fd=%d)\n", port, fd1);

    /* Close the first socket */
    close(fd1);
    printf("First socket closed.\n");

    /* Try binding again WITHOUT SO_REUSEADDR */
    int fd2 = socket(AF_INET, SOCK_STREAM, 0);
    if (fd2 < 0) {
        perror("socket");
        return;
    }

    printf("\nAttempting second bind WITHOUT SO_REUSEADDR...\n");
    if (bind(fd2, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        printf("  bind() failed: %s  (expected if port in TIME_WAIT)\n",
               strerror(errno));
    } else {
        printf("  bind() succeeded (port was not in TIME_WAIT)\n");
    }
    close(fd2);

    /* Try binding WITH SO_REUSEADDR */
    int fd3 = socket(AF_INET, SOCK_STREAM, 0);
    if (fd3 < 0) {
        perror("socket");
        return;
    }

    int optval = 1;
    if (setsockopt(fd3, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_REUSEADDR)");
        close(fd3);
        return;
    }

    printf("\nAttempting bind WITH SO_REUSEADDR...\n");
    if (bind(fd3, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        printf("  bind() failed: %s\n", strerror(errno));
    } else {
        printf("  bind() succeeded! (SO_REUSEADDR allows reuse)\n");
    }
    close(fd3);
}

/*
 * demo_tcp_nodelay - Show the effect of TCP_NODELAY on Nagle's algorithm.
 */
static void demo_tcp_nodelay(void)
{
    print_separator("TCP_NODELAY Demo");

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return;
    }

    /* Check default */
    int val = 0;
    socklen_t len = sizeof(val);
    getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &val, &len);
    printf("Default TCP_NODELAY = %d (%s)\n",
           val, val ? "Nagle DISABLED" : "Nagle ENABLED");

    /* Enable TCP_NODELAY (disable Nagle) */
    val = 1;
    if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &val, sizeof(val)) < 0) {
        perror("setsockopt(TCP_NODELAY)");
    } else {
        getsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &val, &len);
        printf("After setting TCP_NODELAY = %d (%s)\n",
               val, val ? "Nagle DISABLED" : "Nagle ENABLED");
    }

    printf("\nWith TCP_NODELAY enabled:\n");
    printf("  - Small writes are sent immediately\n");
    printf("  - Lower latency for interactive protocols\n");
    printf("  - May produce more small TCP segments\n");
    printf("  - Recommended for: RPC, games, SSH, real-time apps\n");

    close(fd);
}

/*
 * demo_buffer_sizes - Show and modify SO_RCVBUF/SO_SNDBUF.
 */
static void demo_buffer_sizes(void)
{
    print_separator("SO_RCVBUF / SO_SNDBUF Demo");

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return;
    }

    /* Get default buffer sizes */
    int rcvbuf = 0, sndbuf = 0;
    socklen_t len = sizeof(rcvbuf);
    getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, &len);
    getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, &len);
    printf("Default SO_RCVBUF = %d bytes (%d KB)\n", rcvbuf, rcvbuf / 1024);
    printf("Default SO_SNDBUF = %d bytes (%d KB)\n", sndbuf, sndbuf / 1024);

    /* Set new buffer sizes */
    int new_size = 128 * 1024;  /* 128 KB */
    printf("\nRequesting buffer size: %d bytes (%d KB)\n",
           new_size, new_size / 1024);

    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &new_size, sizeof(new_size));
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &new_size, sizeof(new_size));

    /* Read back actual values (kernel doubles them) */
    getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, &len);
    getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, &len);
    printf("Actual  SO_RCVBUF = %d bytes (%d KB)  ← kernel doubles the value\n",
           rcvbuf, rcvbuf / 1024);
    printf("Actual  SO_SNDBUF = %d bytes (%d KB)  ← kernel doubles the value\n",
           sndbuf, sndbuf / 1024);

    close(fd);
}

/*
 * demo_keepalive - Configure TCP keepalive parameters.
 */
static void demo_keepalive(void)
{
    print_separator("SO_KEEPALIVE Demo");

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return;
    }

    /* Enable keepalive */
    int optval = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval)) < 0) {
        perror("setsockopt(SO_KEEPALIVE)");
        close(fd);
        return;
    }
    printf("SO_KEEPALIVE enabled.\n");

#ifdef TCP_KEEPIDLE
    /* Set custom keepalive parameters */
    int idle  = 60;   /* start probing after 60s of idle */
    int intvl = 10;   /* probe every 10s */
    int cnt   = 5;    /* give up after 5 probes */

    setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE,  &idle,  sizeof(idle));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT,   &cnt,   sizeof(cnt));

    /* Read back */
    socklen_t len = sizeof(int);
    getsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE,  &idle,  &len);
    getsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, &len);
    getsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT,   &cnt,   &len);

    printf("TCP_KEEPIDLE  = %d seconds (start probing after idle)\n", idle);
    printf("TCP_KEEPINTVL = %d seconds (interval between probes)\n", intvl);
    printf("TCP_KEEPCNT   = %d         (max probe count before giving up)\n", cnt);
    printf("\nTotal detection time: %d + %d * %d = %d seconds\n",
           idle, intvl, cnt, idle + intvl * cnt);
#else
    printf("TCP_KEEPIDLE/TCP_KEEPINTVL/TCP_KEEPCNT not available.\n");
#endif

    close(fd);
}

/*
 * demo_linger - Show different SO_LINGER configurations.
 */
static void demo_linger(void)
{
    print_separator("SO_LINGER Demo");

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return;
    }

    /* Default: linger off */
    struct linger lg;
    socklen_t lg_len = sizeof(lg);
    getsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, &lg_len);
    printf("Default: l_onoff=%d, l_linger=%d\n", lg.l_onoff, lg.l_linger);
    printf("  → close() returns immediately, kernel sends data in background\n\n");

    /* Mode 1: Hard close (RST, skip TIME_WAIT) */
    lg.l_onoff  = 1;
    lg.l_linger = 0;
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
    getsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, &lg_len);
    printf("Hard close: l_onoff=%d, l_linger=%d\n", lg.l_onoff, lg.l_linger);
    printf("  → close() sends RST, discards unsent data, no TIME_WAIT\n");
    printf("  → WARNING: may lose data, use only when necessary\n\n");

    /* Mode 2: Graceful close with timeout */
    lg.l_onoff  = 1;
    lg.l_linger = 5;
    setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
    getsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, &lg_len);
    printf("Timed close: l_onoff=%d, l_linger=%d\n", lg.l_onoff, lg.l_linger);
    printf("  → close() blocks up to %d seconds waiting for data to be sent\n",
           lg.l_linger);
    printf("  → If timeout expires, sends RST\n");

    close(fd);
}

/*
 * demo_timeout - Show SO_RCVTIMEO / SO_SNDTIMEO.
 */
static void demo_timeout(void)
{
    print_separator("SO_RCVTIMEO / SO_SNDTIMEO Demo");

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return;
    }

    /* Set receive timeout */
    struct timeval tv = { .tv_sec = 3, .tv_usec = 500000 };  /* 3.5 seconds */
    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt(SO_RCVTIMEO)");
    }

    /* Read back */
    socklen_t tv_len = sizeof(tv);
    getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, &tv_len);
    printf("SO_RCVTIMEO = %ld.%06ld seconds\n",
           (long)tv.tv_sec, (long)tv.tv_usec);

    /* Set send timeout */
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    getsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, &tv_len);
    printf("SO_SNDTIMEO = %ld.%06ld seconds\n",
           (long)tv.tv_sec, (long)tv.tv_usec);

    printf("\nWhen timeout fires:\n");
    printf("  - recv()/send() returns -1\n");
    printf("  - errno = EAGAIN or EWOULDBLOCK\n");
    printf("  - Same behavior as non-blocking I/O timeout\n");

    close(fd);
}

int main(int argc, char *argv[])
{
    int port = DEFAULT_PORT;
    if (argc > 1) {
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Error: invalid port '%s'\n", argv[1]);
            return EXIT_FAILURE;
        }
    }

    int tcp_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    demo_default_options(tcp_fd);
    close(tcp_fd);

    demo_reuseaddr(port);
    demo_tcp_nodelay();
    demo_buffer_sizes();
    demo_keepalive();
    demo_linger();
    demo_timeout();

    printf("\n========================================\n");
    printf("  All demos completed.\n");
    printf("========================================\n");

    return EXIT_SUCCESS;
}
