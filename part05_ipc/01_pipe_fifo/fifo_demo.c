/*
 * fifo_demo.c - Named pipe (FIFO) demonstration
 *
 * Demonstrates:
 *   1. Creating a FIFO with mkfifo()
 *   2. Writer/reader communication via FIFO
 *   3. Fork to simulate separate writer and reader processes
 *   4. Proper cleanup with unlink()
 *   5. Multiple messages over a single FIFO
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o fifo_demo fifo_demo.c
 * Usage: ./fifo_demo
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define FIFO_PATH "/tmp/fifo_demo_pipe"
#define MSG_COUNT 5

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);

    /* Best-effort cleanup of the FIFO file */
    unlink(FIFO_PATH);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Writer process: opens FIFO for writing, sends multiple messages      */
/* ------------------------------------------------------------------ */
static void writer_process(void)
{
    printf("  [writer] PID %d - opening FIFO for writing...\n", getpid());

    /* open() blocks until a reader opens the other end */
    int fd = open(FIFO_PATH, O_WRONLY);
    if (fd == -1)
        die("open (writer)");

    printf("  [writer] FIFO opened, sending %d messages\n", MSG_COUNT);

    for (int i = 1; i <= MSG_COUNT; i++) {
        char msg[128];
        int len = snprintf(msg, sizeof(msg), "Message #%d from writer (PID %d)", i, getpid());

        ssize_t nw = write(fd, msg, (size_t)len);
        if (nw == -1)
            die("write");

        printf("  [writer] sent: \"%s\"\n", msg);

        /* Small delay so reader can process messages individually */
        usleep(100000);  /* 100ms */
    }

    close(fd);
    printf("  [writer] done, FIFO closed\n");
}

/* ------------------------------------------------------------------ */
/* Reader process: opens FIFO for reading, reads until EOF             */
/* ------------------------------------------------------------------ */
static void reader_process(void)
{
    printf("  [reader] PID %d - opening FIFO for reading...\n", getpid());

    /* open() blocks until a writer opens the other end */
    int fd = open(FIFO_PATH, O_RDONLY);
    if (fd == -1)
        die("open (reader)");

    printf("  [reader] FIFO opened, waiting for data...\n");

    char buf[512];
    ssize_t n;
    int msg_count = 0;

    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        msg_count++;
        printf("  [reader] received (%zd bytes): \"%s\"\n", n, buf);
    }

    if (n == -1)
        die("read");

    printf("  [reader] EOF received, total messages: %d\n", msg_count);
    close(fd);
}

/* ------------------------------------------------------------------ */
/* Demo 1: Basic FIFO communication with fork                          */
/* ------------------------------------------------------------------ */
static void demo_basic_fifo(void)
{
    printf("=== Demo 1: Basic FIFO communication ===\n");

    /* Remove any leftover FIFO from previous runs */
    unlink(FIFO_PATH);

    /* Create the FIFO with rw-r--r-- permissions */
    if (mkfifo(FIFO_PATH, 0644) == -1)
        die("mkfifo");

    printf("  FIFO created at %s\n", FIFO_PATH);

    /* Verify it is indeed a FIFO */
    struct stat st;
    if (stat(FIFO_PATH, &st) == -1)
        die("stat");

    if (S_ISFIFO(st.st_mode)) {
        printf("  Confirmed: %s is a FIFO (named pipe)\n", FIFO_PATH);
    }

    /* Fork: child is the writer, parent is the reader */
    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* Child process acts as writer */
        writer_process();
        _exit(EXIT_SUCCESS);
    }

    /* Parent process acts as reader */
    reader_process();

    /* Wait for child (writer) */
    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    printf("  Writer child exited with status %d\n\n", WEXITSTATUS(status));
}

/* ------------------------------------------------------------------ */
/* Demo 2: Multiple writers to one FIFO                                */
/* ------------------------------------------------------------------ */
static void demo_multi_writer(void)
{
    printf("=== Demo 2: Multiple writers to one FIFO ===\n");

    /* Remove and recreate FIFO */
    unlink(FIFO_PATH);
    if (mkfifo(FIFO_PATH, 0644) == -1)
        die("mkfifo");

    #define NUM_WRITERS 3

    pid_t writer_pids[NUM_WRITERS];

    /* Fork multiple writer children */
    for (int i = 0; i < NUM_WRITERS; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");

        if (pid == 0) {
            /* Child: writer */
            int fd = open(FIFO_PATH, O_WRONLY);
            if (fd == -1)
                die("open (multi-writer)");

            char msg[128];
            int len = snprintf(msg, sizeof(msg), "Hello from writer %d (PID %d)", i, getpid());

            /*
             * Write <=PIPE_BUF bytes atomically. Since our message is small,
             * multiple writers will not interleave their data.
             */
            ssize_t nw = write(fd, msg, (size_t)len);
            if (nw == -1)
                die("write");

            printf("  [writer%d] sent: \"%s\"\n", i, msg);
            close(fd);
            _exit(EXIT_SUCCESS);
        }

        writer_pids[i] = pid;
    }

    /* Parent: reader - open FIFO and read all messages */
    int fd = open(FIFO_PATH, O_RDONLY);
    if (fd == -1)
        die("open (reader)");

    char buf[1024];
    ssize_t n;

    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("  [reader] received (%zd bytes): \"%s\"\n", n, buf);
    }

    if (n == -1)
        die("read");

    close(fd);

    /* Wait for all writers */
    for (int i = 0; i < NUM_WRITERS; i++) {
        if (waitpid(writer_pids[i], NULL, 0) == -1)
            die("waitpid");
    }

    printf("  All writers done.\n\n");
}

/* ------------------------------------------------------------------ */
/* Cleanup and main                                                    */
/* ------------------------------------------------------------------ */
static void cleanup(void)
{
    /* Remove FIFO file on exit */
    if (unlink(FIFO_PATH) == 0) {
        printf("FIFO %s removed.\n", FIFO_PATH);
    }
    /* Ignore ENOENT (file doesn't exist) */
}

int main(void)
{
    printf("fifo_demo - Named Pipe (FIFO) Demonstration\n");
    printf("============================================\n\n");

    /* Register cleanup handler */
    atexit(cleanup);

    /* Ignore SIGPIPE to handle broken pipe gracefully */
    signal(SIGPIPE, SIG_IGN);

    demo_basic_fifo();
    demo_multi_writer();

    printf("All demos completed.\n");
    return 0;
}
