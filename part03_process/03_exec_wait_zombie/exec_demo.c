/*
 * exec_demo.c - Demonstrate the exec family of functions
 *
 * This program forks child processes and uses different exec variants
 * to execute external commands, showing:
 *   - execl:  list arguments, full path
 *   - execlp: list arguments, searches PATH
 *   - execv:  vector arguments, full path
 *   - execvp: vector arguments, searches PATH
 *   - execle: list arguments with custom environment
 *   - exec replaces the child's image; PID remains the same
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o exec_demo exec_demo.c
 *
 * Usage:
 *   ./exec_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

/*
 * wait_for_child - Wait for a specific child and print its exit info.
 */
static void wait_for_child(pid_t child_pid, const char *label)
{
    int status;
    pid_t pid = waitpid(child_pid, &status, 0);
    if (pid == -1) {
        perror("waitpid");
        return;
    }

    printf("[Parent] %s (PID %d): ", label, pid);
    if (WIFEXITED(status)) {
        printf("exited with status %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("killed by signal %d\n", WTERMSIG(status));
    } else {
        printf("terminated abnormally\n");
    }
}

/*
 * demo_execl - Use execl() with full path and argument list.
 */
static void demo_execl(void)
{
    printf("\n--- Demo 1: execl() ---\n");
    printf("[Parent] Forking for execl(\"/bin/echo\", ...)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child: replace with /bin/echo */
        printf("[Child PID=%d] About to execl /bin/echo\n", getpid());

        /*
         * execl(path, arg0, arg1, ..., NULL)
         * arg0 is conventionally the program name.
         */
        execl("/bin/echo", "echo", "Hello", "from", "execl!", (char *)NULL);

        /* If we get here, exec failed */
        perror("execl");
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "execl demo");
}

/*
 * demo_execlp - Use execlp() which searches PATH for the executable.
 */
static void demo_execlp(void)
{
    printf("\n--- Demo 2: execlp() ---\n");
    printf("[Parent] Forking for execlp(\"uname\", ...)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] About to execlp uname\n", getpid());

        /*
         * execlp searches PATH, so we don't need the full path.
         */
        execlp("uname", "uname", "-a", (char *)NULL);

        perror("execlp");
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "execlp demo");
}

/*
 * demo_execv - Use execv() with a full path and argv array.
 */
static void demo_execv(void)
{
    printf("\n--- Demo 3: execv() ---\n");
    printf("[Parent] Forking for execv(\"/bin/ls\", ...)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] About to execv /bin/ls\n", getpid());

        /*
         * execv(path, argv[])
         * argv must be NULL-terminated.
         */
        char *argv[] = {"ls", "-l", "/tmp", NULL};
        execv("/bin/ls", argv);

        perror("execv");
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "execv demo");
}

/*
 * demo_execvp - Use execvp() with PATH search and argv array.
 */
static void demo_execvp(void)
{
    printf("\n--- Demo 4: execvp() ---\n");
    printf("[Parent] Forking for execvp(\"id\", ...)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] About to execvp id\n", getpid());

        char *argv[] = {"id", NULL};
        execvp("id", argv);

        perror("execvp");
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "execvp demo");
}

/*
 * demo_execle - Use execle() with a custom environment.
 */
static void demo_execle(void)
{
    printf("\n--- Demo 5: execle() with custom environment ---\n");
    printf("[Parent] Forking for execle(\"/usr/bin/env\", ...)\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] About to execle /usr/bin/env\n", getpid());

        /*
         * execle(path, arg0, arg1, ..., NULL, envp[])
         * envp is a NULL-terminated array of "KEY=VALUE" strings.
         */
        char *envp[] = {
            "MY_VAR=hello_from_execle",
            "GREETING=world",
            "PATH=/usr/bin:/bin",
            NULL
        };

        execle("/usr/bin/env", "env", (char *)NULL, envp);

        perror("execle");
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "execle demo");
}

/*
 * demo_exec_failure - Show what happens when exec fails.
 */
static void demo_exec_failure(void)
{
    printf("\n--- Demo 6: exec failure ---\n");
    printf("[Parent] Forking to demonstrate exec failure\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[Child PID=%d] Trying to exec a nonexistent program...\n",
               getpid());

        execl("/nonexistent/program", "program", (char *)NULL);

        /*
         * exec failed! We reach this point.
         * The child process is still running with the original image.
         * We should handle the error and exit.
         */
        fprintf(stderr, "[Child] execl failed: %s (errno=%d)\n",
                strerror(errno), errno);
        printf("[Child] Still running as original program (PID=%d)\n",
               getpid());
        _exit(EXIT_FAILURE);
    }

    wait_for_child(pid, "exec failure demo");
}

int main(void)
{
    printf("=== exec Family Demo ===\n");
    printf("Parent PID: %d\n", getpid());

    demo_execl();
    demo_execlp();
    demo_execv();
    demo_execvp();
    demo_execle();
    demo_exec_failure();

    printf("\n=== Summary ===\n");
    printf("  execl  - list args, full path\n");
    printf("  execlp - list args, searches PATH\n");
    printf("  execv  - vector args, full path\n");
    printf("  execvp - vector args, searches PATH\n");
    printf("  execle - list args, custom environment\n");
    printf("  execve - (syscall) vector args, full path, custom env\n");
    printf("\nAll exec variants replace the current process image.\n");
    printf("On success, exec never returns. On failure, it returns -1.\n");

    return EXIT_SUCCESS;
}
