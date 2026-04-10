/*
 * buffering_demo.c - Demonstrate stdio buffering behavior
 *
 * This program demonstrates:
 *   1. Three buffering modes (fully buffered, line buffered, unbuffered)
 *   2. The classic fork + printf duplicate output problem
 *   3. Using setvbuf to change buffering mode
 *   4. How fflush prevents duplicate output after fork
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o buffering_demo buffering_demo.c
 * Usage: ./buffering_demo
 *        ./buffering_demo > /tmp/out.txt && cat /tmp/out.txt
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

/* Helper: detect if a FILE* is connected to a terminal */
static const char *get_buffering_type(FILE *fp)
{
    if (fp == stderr)
        return "unbuffered (_IONBF)";

    if (isatty(fileno(fp)))
        return "line buffered (_IOLBF) [terminal]";
    else
        return "fully buffered (_IOFBF) [file/pipe]";
}

/*
 * Part 1: Show default buffering modes
 */
static void demo_buffering_modes(void)
{
    printf("=== Part 1: Default Buffering Modes ===\n\n");

    printf("  stdin  (fd %d): %s\n", fileno(stdin), get_buffering_type(stdin));
    printf("  stdout (fd %d): %s\n", fileno(stdout), get_buffering_type(stdout));
    printf("  stderr (fd %d): %s\n", fileno(stderr), get_buffering_type(stderr));

    printf("\n  Key insight: stdout changes to fully buffered when redirected!\n");
    printf("  Try: ./buffering_demo > /tmp/out.txt\n\n");
}

/*
 * Part 2: printf vs write behavior
 */
static void demo_printf_vs_write(void)
{
    printf("=== Part 2: printf vs write ===\n\n");

    printf("  printf writes to stdio buffer first.\n");
    printf("  write() goes directly to kernel.\n\n");

    /* Show that write is immediate while printf may be buffered */
    printf("  Demonstrating order:\n");
    printf("  [printf] This may appear AFTER the write line below (if buffered).\n");
    fflush(stdout);  /* force flush so the demo is clear in this context */

    write(STDOUT_FILENO, "  [write]  This goes directly to kernel.\n", 41);
    printf("  [printf] This is after fflush, so order is correct.\n");
    fflush(stdout);
}

/*
 * Part 3: The classic fork + printf problem
 *
 * When stdout goes to terminal (line buffered), "before fork\n" is flushed
 * immediately due to \n. But when redirected to a file (fully buffered),
 * it stays in the buffer, fork duplicates the buffer, and both parent
 * and child flush it on exit -> output appears TWICE.
 */
static void demo_fork_printf(void)
{
    printf("=== Part 3: fork + printf Duplicate Output ===\n\n");

    /* This line ends with \n:
     * - Terminal: flushed immediately (line buffered) -> appears once
     * - File/pipe: stays in buffer (fully buffered) -> may appear twice
     */
    printf("  [BUG DEMO] This line is from before fork (may appear twice if redirected)\n");

    /* This line does NOT end with \n:
     * Even on terminal (line buffered), it stays in buffer
     */
    printf("  [BUG DEMO] No newline here - ");

    /* write() has no buffer, always appears exactly once */
    write(STDOUT_FILENO, "[write] always once. ", 21);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child process */
        printf("(child exit)\n");
        _exit(0);  /* _exit avoids flushing stdio again; but exit() would show the bug */
    } else {
        /* Parent process */
        int status;
        waitpid(pid, &status, 0);
        printf("(parent exit)\n");
    }

    printf("\n  Note: Using _exit() in child avoids the duplicate flush.\n");
    printf("  Using exit() in child would show the duplication.\n");
    fflush(stdout);
}

/*
 * Part 4: Demonstrate the bug with exit() in child
 */
static void demo_fork_printf_bug(void)
{
    printf("\n=== Part 4: fork + printf Bug with exit() ===\n\n");

    printf("  Watch this line carefully -> ");
    /* No fflush, no \n -- data sits in buffer */

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child: using exit() which calls fflush on all stdio streams */
        printf("[child] ");
        exit(0);  /* This flushes the inherited buffer! */
    } else {
        int status;
        waitpid(pid, &status, 0);
        printf("[parent]\n");
        fflush(stdout);

        printf("  If redirected to file, 'Watch this line' appears twice!\n");
        printf("  Fix: call fflush(stdout) before fork(), or use _exit() in child.\n\n");
    }
}

/*
 * Part 5: Fix using fflush before fork
 */
static void demo_fork_fixed(void)
{
    printf("=== Part 5: Fixed with fflush ===\n\n");

    printf("  This line will appear exactly ONCE -> ");
    fflush(NULL);  /* flush ALL open output streams */

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        printf("[child]\n");
        exit(0);
    } else {
        int status;
        waitpid(pid, &status, 0);
        printf("[parent]\n");
        fflush(stdout);

        printf("  Buffer was flushed before fork -> no duplicate.\n\n");
    }
}

/*
 * Part 6: Using setvbuf to change buffering mode
 */
static void demo_setvbuf(void)
{
    printf("=== Part 6: Changing Buffering with setvbuf ===\n\n");

    /* Open a temporary file */
    const char *tmpfile = "/tmp/setvbuf_demo.txt";
    FILE *fp = fopen(tmpfile, "w");
    if (fp == NULL) {
        perror("fopen");
        return;
    }

    printf("  Default for file: fully buffered\n");

    /* Change to line buffered */
    if (setvbuf(fp, NULL, _IOLBF, 0) != 0) {
        perror("setvbuf");
        fclose(fp);
        return;
    }
    printf("  Changed to line buffered with setvbuf(_IOLBF)\n");

    fprintf(fp, "Line 1 (line buffered)\n");
    fprintf(fp, "Line 2 (line buffered)\n");

    /* Change to unbuffered */
    fclose(fp);
    fp = fopen(tmpfile, "a");
    if (fp == NULL) {
        perror("fopen");
        return;
    }
    if (setvbuf(fp, NULL, _IONBF, 0) != 0) {
        perror("setvbuf");
        fclose(fp);
        return;
    }
    printf("  Changed to unbuffered with setvbuf(_IONBF)\n");

    fprintf(fp, "Line 3 (unbuffered)\n");

    /* Show a custom buffer */
    fclose(fp);
    fp = fopen(tmpfile, "a");
    if (fp == NULL) {
        perror("fopen");
        return;
    }

    char custom_buf[32];
    if (setvbuf(fp, custom_buf, _IOFBF, sizeof(custom_buf)) != 0) {
        perror("setvbuf");
        fclose(fp);
        return;
    }
    printf("  Changed to fully buffered with custom 32-byte buffer\n");

    fprintf(fp, "Line 4 (custom buffer)\n");
    fclose(fp);  /* fclose flushes */

    /* Read and display the file */
    fp = fopen(tmpfile, "r");
    if (fp == NULL) {
        perror("fopen for reading");
        return;
    }

    printf("\n  File contents:\n");
    char line[128];
    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("    %s", line);
    }
    fclose(fp);

    unlink(tmpfile);
    printf("\n");
}

int main(void)
{
    printf("========================================\n");
    printf("    stdio Buffering Demo\n");
    printf("========================================\n\n");

    demo_buffering_modes();
    demo_printf_vs_write();
    printf("\n");
    demo_fork_printf();
    demo_fork_printf_bug();
    demo_fork_fixed();
    demo_setvbuf();

    printf("========================================\n");
    printf("  TIP: Run with redirection to see\n");
    printf("  buffering behavior change:\n");
    printf("    ./buffering_demo > /tmp/out.txt\n");
    printf("    cat /tmp/out.txt\n");
    printf("========================================\n");

    return EXIT_SUCCESS;
}
