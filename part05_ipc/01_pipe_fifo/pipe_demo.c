/*
 * pipe_demo.c - Anonymous pipe demonstration
 *
 * Demonstrates:
 *   1. Basic parent-child communication via pipe
 *   2. Bidirectional communication requires two pipes
 *   3. Pipe capacity query via fcntl()
 *   4. EOF detection when write end is closed
 *   5. SIGPIPE handling when read end is closed
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o pipe_demo pipe_demo.c
 * Usage: ./pipe_demo
 */

#define _GNU_SOURCE  /* for F_GETPIPE_SZ */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Demo 1: Basic parent-to-child communication                         */
/*                                                                     */
/* Parent writes a message into the pipe, child reads and prints it.   */
/* ------------------------------------------------------------------ */
static void demo_basic_pipe(void)
{
    printf("=== Demo 1: Basic parent-to-child pipe ===\n");

    int pipefd[2];
    if (pipe(pipefd) == -1)
        die("pipe");

    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* ---- Child process: reader ---- */
        close(pipefd[1]);  /* close unused write end */

        char buf[256];
        ssize_t n;

        /* Read until EOF (parent closes write end) */
        while ((n = read(pipefd[0], buf, sizeof(buf) - 1)) > 0) {
            buf[n] = '\0';
            printf("  [child ] received: \"%s\"\n", buf);
        }

        if (n == -1)
            die("read");

        printf("  [child ] read returned 0 (EOF) - write end closed\n");
        close(pipefd[0]);
        _exit(EXIT_SUCCESS);
    }

    /* ---- Parent process: writer ---- */
    close(pipefd[0]);  /* close unused read end */

    const char *msg = "Hello from parent!";
    printf("  [parent] writing: \"%s\"\n", msg);

    ssize_t nw = write(pipefd[1], msg, strlen(msg));
    if (nw == -1)
        die("write");

    /* Close write end to signal EOF to child */
    close(pipefd[1]);

    /* Wait for child */
    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    printf("  [parent] child exited with status %d\n\n", WEXITSTATUS(status));
}

/* ------------------------------------------------------------------ */
/* Demo 2: Bidirectional communication using two pipes                 */
/*                                                                     */
/* Parent sends a request, child processes it and sends a reply.       */
/* ------------------------------------------------------------------ */
static void demo_bidirectional(void)
{
    printf("=== Demo 2: Bidirectional communication (two pipes) ===\n");

    int pipe_p2c[2];  /* parent-to-child */
    int pipe_c2p[2];  /* child-to-parent */

    if (pipe(pipe_p2c) == -1)
        die("pipe (p2c)");
    if (pipe(pipe_c2p) == -1)
        die("pipe (c2p)");

    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* ---- Child: read from p2c, write to c2p ---- */
        close(pipe_p2c[1]);  /* close write end of p2c */
        close(pipe_c2p[0]);  /* close read end of c2p  */

        char buf[256];
        ssize_t n = read(pipe_p2c[0], buf, sizeof(buf) - 1);
        if (n == -1)
            die("read");
        buf[n] = '\0';
        printf("  [child ] received request: \"%s\"\n", buf);

        /* Build reply */
        char reply[256];
        snprintf(reply, sizeof(reply), "ACK: %s", buf);

        ssize_t nw = write(pipe_c2p[1], reply, strlen(reply));
        if (nw == -1)
            die("write");

        printf("  [child ] sent reply: \"%s\"\n", reply);

        close(pipe_p2c[0]);
        close(pipe_c2p[1]);
        _exit(EXIT_SUCCESS);
    }

    /* ---- Parent: write to p2c, read from c2p ---- */
    close(pipe_p2c[0]);  /* close read end of p2c  */
    close(pipe_c2p[1]);  /* close write end of c2p */

    const char *request = "PING";
    printf("  [parent] sending request: \"%s\"\n", request);

    ssize_t nw = write(pipe_p2c[1], request, strlen(request));
    if (nw == -1)
        die("write");
    close(pipe_p2c[1]);

    /* Read reply from child */
    char reply_buf[256];
    ssize_t n = read(pipe_c2p[0], reply_buf, sizeof(reply_buf) - 1);
    if (n == -1)
        die("read");
    reply_buf[n] = '\0';
    printf("  [parent] received reply: \"%s\"\n", reply_buf);

    close(pipe_c2p[0]);

    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    printf("  [parent] child exited with status %d\n\n", WEXITSTATUS(status));
}

/* ------------------------------------------------------------------ */
/* Demo 3: Query and display pipe capacity                             */
/* ------------------------------------------------------------------ */
static void demo_pipe_capacity(void)
{
    printf("=== Demo 3: Pipe capacity ===\n");

    int pipefd[2];
    if (pipe(pipefd) == -1)
        die("pipe");

    /* Query current pipe capacity */
    int capacity = fcntl(pipefd[0], F_GETPIPE_SZ);
    if (capacity == -1)
        die("fcntl F_GETPIPE_SZ");

    printf("  Default pipe capacity: %d bytes (%d KB)\n", capacity, capacity / 1024);

    /* PIPE_BUF: maximum atomic write size */
    printf("  PIPE_BUF (atomic write limit): %d bytes\n", (int)PIPE_BUF);

    /* Try to fill the pipe to demonstrate capacity (non-blocking) */
    int flags = fcntl(pipefd[1], F_GETFL);
    if (flags == -1)
        die("fcntl F_GETFL");
    if (fcntl(pipefd[1], F_SETFL, flags | O_NONBLOCK) == -1)
        die("fcntl F_SETFL");

    char block[1024];
    memset(block, 'A', sizeof(block));

    int total_written = 0;
    ssize_t nw;
    while ((nw = write(pipefd[1], block, sizeof(block))) > 0) {
        total_written += (int)nw;
    }

    if (nw == -1 && errno == EAGAIN) {
        printf("  Pipe full after writing %d bytes (%d KB)\n",
               total_written, total_written / 1024);
    } else if (nw == -1) {
        die("write");
    }

    close(pipefd[0]);
    close(pipefd[1]);
    printf("\n");
}

/* ------------------------------------------------------------------ */
/* Demo 4: SIGPIPE when reading end is closed                          */
/* ------------------------------------------------------------------ */

static volatile sig_atomic_t got_sigpipe = 0;

static void sigpipe_handler(int signo)
{
    (void)signo;
    got_sigpipe = 1;
}

static void demo_sigpipe(void)
{
    printf("=== Demo 4: SIGPIPE when read end is closed ===\n");

    /* Install SIGPIPE handler so we don't get killed */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigpipe_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    if (sigaction(SIGPIPE, &sa, NULL) == -1)
        die("sigaction");

    int pipefd[2];
    if (pipe(pipefd) == -1)
        die("pipe");

    /* Close read end immediately */
    close(pipefd[0]);

    /* Try to write - should generate SIGPIPE */
    got_sigpipe = 0;
    const char *msg = "This should fail";
    ssize_t nw = write(pipefd[1], msg, strlen(msg));

    if (nw == -1) {
        printf("  write() returned -1, errno = %d (%s)\n", errno, strerror(errno));
    }
    if (got_sigpipe) {
        printf("  SIGPIPE signal received!\n");
    }

    close(pipefd[1]);

    /* Restore default SIGPIPE behavior */
    sa.sa_handler = SIG_DFL;
    sigaction(SIGPIPE, &sa, NULL);

    printf("\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("pipe_demo - Anonymous Pipe Demonstration\n");
    printf("=========================================\n\n");

    demo_basic_pipe();
    demo_bidirectional();
    demo_pipe_capacity();
    demo_sigpipe();

    printf("All demos completed.\n");
    return 0;
}
