/*
 * redirect_demo.c - Implement stdout/stderr redirection using dup2
 *
 * This program demonstrates:
 *   1. Redirecting stdout to a file (like shell ">" operator)
 *   2. Restoring stdout back to the terminal
 *   3. Redirecting stderr to a file
 *   4. Redirecting both stdout and stderr to the same file (2>&1)
 *   5. Implementing a pipe between two operations
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o redirect_demo redirect_demo.c
 * Usage: ./redirect_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/wait.h>

#define STDOUT_FILE "/tmp/redirect_stdout.txt"
#define STDERR_FILE "/tmp/redirect_stderr.txt"
#define BOTH_FILE   "/tmp/redirect_both.txt"

/* Helper: read and print file contents */
static void print_file(const char *label, const char *path)
{
    printf("  [%s] Contents of '%s':\n", label, path);
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        printf("    (could not open: %s)\n", strerror(errno));
        return;
    }

    char buf[512];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        /* Indent each line */
        char *line = buf;
        char *nl;
        while ((nl = strchr(line, '\n')) != NULL) {
            *nl = '\0';
            printf("    | %s\n", line);
            line = nl + 1;
        }
        if (*line != '\0') {
            printf("    | %s", line);
        }
    }
    close(fd);
}

/*
 * Part 1: Redirect stdout to file, then restore
 */
static void demo_redirect_stdout(void)
{
    printf("=== Part 1: Redirect stdout to File ===\n\n");

    /* Step 1: Save stdout */
    int saved_stdout = dup(STDOUT_FILENO);
    if (saved_stdout < 0) {
        perror("dup(stdout)");
        return;
    }
    printf("  Saved stdout as fd %d\n", saved_stdout);

    /* Step 2: Open output file */
    int file_fd = open(STDOUT_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file_fd < 0) {
        perror("open");
        close(saved_stdout);
        return;
    }

    /* Step 3: Redirect stdout to file */
    printf("  Redirecting stdout to '%s'...\n", STDOUT_FILE);
    fflush(stdout);  /* IMPORTANT: flush before redirect */

    if (dup2(file_fd, STDOUT_FILENO) < 0) {
        perror("dup2");
        close(file_fd);
        close(saved_stdout);
        return;
    }
    close(file_fd);  /* no longer needed, stdout IS the file now */

    /* Step 4: These go to the file */
    printf("This line goes to the file!\n");
    printf("PID = %d\n", getpid());
    printf("This is redirected stdout.\n");
    fflush(stdout);  /* flush before restoring */

    /* Step 5: Restore stdout */
    if (dup2(saved_stdout, STDOUT_FILENO) < 0) {
        /* Can't print error to stdout (it's broken), use stderr */
        fprintf(stderr, "dup2 restore failed: %s\n", strerror(errno));
        close(saved_stdout);
        return;
    }
    close(saved_stdout);

    /* Step 6: This goes to terminal again */
    printf("  stdout restored to terminal!\n\n");

    print_file("stdout redirect", STDOUT_FILE);
    printf("\n");
}

/*
 * Part 2: Redirect stderr to file
 */
static void demo_redirect_stderr(void)
{
    printf("=== Part 2: Redirect stderr to File ===\n\n");

    int saved_stderr = dup(STDERR_FILENO);
    if (saved_stderr < 0) {
        perror("dup(stderr)");
        return;
    }

    int file_fd = open(STDERR_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file_fd < 0) {
        perror("open");
        close(saved_stderr);
        return;
    }

    printf("  Redirecting stderr to '%s'...\n", STDERR_FILE);

    dup2(file_fd, STDERR_FILENO);
    close(file_fd);

    /* These go to the file */
    fprintf(stderr, "Error message 1: file not found\n");
    fprintf(stderr, "Error message 2: permission denied\n");
    fprintf(stderr, "Error message 3: connection refused\n");

    /* Restore stderr */
    dup2(saved_stderr, STDERR_FILENO);
    close(saved_stderr);

    printf("  stderr restored to terminal.\n\n");

    print_file("stderr redirect", STDERR_FILE);
    printf("\n");
}

/*
 * Part 3: Redirect both stdout and stderr to same file (2>&1)
 */
static void demo_redirect_both(void)
{
    printf("=== Part 3: Redirect stdout + stderr to Same File (2>&1) ===\n\n");

    int saved_stdout = dup(STDOUT_FILENO);
    int saved_stderr = dup(STDERR_FILENO);
    if (saved_stdout < 0 || saved_stderr < 0) {
        perror("dup");
        if (saved_stdout >= 0) close(saved_stdout);
        if (saved_stderr >= 0) close(saved_stderr);
        return;
    }

    int file_fd = open(BOTH_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (file_fd < 0) {
        perror("open");
        close(saved_stdout);
        close(saved_stderr);
        return;
    }

    printf("  Redirecting stdout and stderr to '%s'...\n", BOTH_FILE);
    fflush(stdout);

    /* Redirect stdout to file */
    dup2(file_fd, STDOUT_FILENO);
    /* Redirect stderr to stdout (which is now the file) */
    dup2(STDOUT_FILENO, STDERR_FILENO);
    close(file_fd);

    /* Both go to the same file */
    printf("stdout: normal output line 1\n");
    fprintf(stderr, "stderr: error output line 1\n");
    printf("stdout: normal output line 2\n");
    fprintf(stderr, "stderr: error output line 2\n");
    fflush(stdout);
    fflush(stderr);

    /* Restore both */
    dup2(saved_stdout, STDOUT_FILENO);
    dup2(saved_stderr, STDERR_FILENO);
    close(saved_stdout);
    close(saved_stderr);

    printf("  Both streams restored.\n\n");

    print_file("both redirected", BOTH_FILE);
    printf("\n");
}

/*
 * Part 4: Implement a pipe (cmd1 | cmd2) using dup2
 * Simulates: echo "hello world" | tr 'a-z' 'A-Z'
 */
static void demo_pipe_redirect(void)
{
    printf("=== Part 4: Pipe Implementation with dup2 ===\n\n");
    printf("  Simulating: echo 'hello world from pipe' | tr 'a-z' 'A-Z'\n\n");

    int pipefd[2];
    if (pipe(pipefd) < 0) {
        perror("pipe");
        return;
    }

    /* Fork first child: echo (writer) */
    pid_t pid1 = fork();
    if (pid1 < 0) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }

    if (pid1 == 0) {
        /* Child 1: write end of pipe */
        close(pipefd[0]);  /* close read end */
        dup2(pipefd[1], STDOUT_FILENO);  /* stdout -> pipe write end */
        close(pipefd[1]);  /* close original write end */

        execlp("echo", "echo", "hello world from pipe", NULL);
        perror("execlp echo");
        _exit(1);
    }

    /* Fork second child: tr (reader) */
    pid_t pid2 = fork();
    if (pid2 < 0) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }

    if (pid2 == 0) {
        /* Child 2: read end of pipe */
        close(pipefd[1]);  /* close write end */
        dup2(pipefd[0], STDIN_FILENO);  /* stdin -> pipe read end */
        close(pipefd[0]);  /* close original read end */

        execlp("tr", "tr", "a-z", "A-Z", NULL);
        perror("execlp tr");
        _exit(1);
    }

    /* Parent: close both ends (important!) and wait */
    close(pipefd[0]);
    close(pipefd[1]);

    printf("  Result: ");
    fflush(stdout);

    int status;
    waitpid(pid1, &status, 0);
    waitpid(pid2, &status, 0);

    printf("\n  (Should be 'HELLO WORLD FROM PIPE')\n");
}

int main(void)
{
    printf("==========================================\n");
    printf("     I/O Redirection Demo (dup2)\n");
    printf("==========================================\n\n");

    demo_redirect_stdout();
    demo_redirect_stderr();
    demo_redirect_both();
    demo_pipe_redirect();

    /* Cleanup */
    printf("\n=== Cleanup ===\n");
    unlink(STDOUT_FILE);
    unlink(STDERR_FILE);
    unlink(BOTH_FILE);
    printf("Temporary files removed.\n");

    return EXIT_SUCCESS;
}
