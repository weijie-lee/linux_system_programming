/*
 * mixed_io.c - Demonstrate problems with mixing stdio and system call I/O
 *
 * When stdio and system calls are used on the same file descriptor,
 * output order can be unpredictable because stdio buffers data while
 * system calls write immediately.
 *
 * This program shows:
 *   1. Mixing printf (stdio) and write (syscall) on stdout
 *   2. Mixing fprintf and write on a file
 *   3. The correct approach: always fflush before switching
 *   4. Using fdopen to wrap an existing fd with stdio
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o mixed_io mixed_io.c
 * Usage: ./mixed_io
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

#define DEMO_FILE "/tmp/mixed_io_demo.txt"

/*
 * Part 1: Mixing printf and write on stdout
 *
 * printf -> user-space buffer -> eventually write(1, ...)
 * write  -> immediately write(1, ...)
 *
 * Without fflush, write() output can appear BEFORE printf() output
 */
static void demo_mixed_stdout(void)
{
    printf("=== Part 1: Mixing printf and write on stdout ===\n\n");

    printf("  Expect: A B C D E F\n");
    printf("  Actual: ");
    fflush(stdout);  /* flush the prompt first */

    /* Now demonstrate the mix without fflush */
    printf("A ");             /* goes to stdio buffer */
    write(STDOUT_FILENO, "B ", 2);  /* goes directly to terminal */
    printf("C ");             /* goes to stdio buffer */
    write(STDOUT_FILENO, "D ", 2);  /* goes directly to terminal */
    printf("E ");             /* goes to stdio buffer */
    write(STDOUT_FILENO, "F ", 2);  /* goes directly to terminal */

    printf("\n");
    fflush(stdout);

    printf("\n  On terminal (line buffered), \\n in the last printf flushes.\n");
    printf("  When redirected to file, order may be scrambled!\n\n");
}

/*
 * Part 2: Mixing fprintf and write on a file
 */
static void demo_mixed_file(void)
{
    printf("=== Part 2: Mixing fprintf and write on a file ===\n\n");

    /* Open file with both stdio and system call */
    FILE *fp = fopen(DEMO_FILE, "w");
    if (fp == NULL) {
        perror("fopen");
        return;
    }
    int fd = fileno(fp);

    printf("  Writing to '%s' (fd %d):\n", DEMO_FILE, fd);

    /* Interleave stdio and write calls */
    fprintf(fp, "LINE 1 (fprintf)\n");         /* buffered */
    write(fd, "LINE 2 (write)\n", 15);         /* immediate */
    fprintf(fp, "LINE 3 (fprintf)\n");         /* buffered */
    write(fd, "LINE 4 (write)\n", 15);         /* immediate */
    fprintf(fp, "LINE 5 (fprintf)\n");         /* buffered */

    fclose(fp);  /* fclose flushes the buffer */

    /* Read back and display */
    fp = fopen(DEMO_FILE, "r");
    if (fp == NULL) {
        perror("fopen for reading");
        return;
    }

    printf("  Result (notice write lines appear BEFORE fprintf lines):\n");
    char line[128];
    int lineno = 1;
    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("    %d: %s", lineno++, line);
    }
    fclose(fp);

    printf("\n  Explanation: write() goes directly to the file, while\n");
    printf("  fprintf() data sits in the stdio buffer until fclose().\n");
    printf("  So write() lines appear first in the file!\n\n");
}

/*
 * Part 3: The correct approach -- always fflush between stdio and write
 */
static void demo_mixed_correct(void)
{
    printf("=== Part 3: Correct Approach -- fflush Between Switches ===\n\n");

    FILE *fp = fopen(DEMO_FILE, "w");
    if (fp == NULL) {
        perror("fopen");
        return;
    }
    int fd = fileno(fp);

    printf("  Writing to '%s' with fflush between each switch:\n", DEMO_FILE);

    fprintf(fp, "LINE 1 (fprintf)\n");
    fflush(fp);                              /* flush before switching to write */
    write(fd, "LINE 2 (write)\n", 15);
    /* no need to "flush" write -- it's already in kernel */
    fprintf(fp, "LINE 3 (fprintf)\n");
    fflush(fp);                              /* flush again */
    write(fd, "LINE 4 (write)\n", 15);
    fprintf(fp, "LINE 5 (fprintf)\n");

    fclose(fp);

    /* Read back and display */
    fp = fopen(DEMO_FILE, "r");
    if (fp == NULL) {
        perror("fopen for reading");
        return;
    }

    printf("  Result (correct order!):\n");
    char line[128];
    int lineno = 1;
    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("    %d: %s", lineno++, line);
    }
    fclose(fp);
    printf("\n");
}

/*
 * Part 4: Using fdopen to wrap a system-call fd with stdio buffering
 */
static void demo_fdopen(void)
{
    printf("=== Part 4: fdopen -- Wrapping fd with stdio ===\n\n");

    /* Open with system call */
    int fd = open(DEMO_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open: %s\n", strerror(errno));
        return;
    }
    printf("  Opened '%s' with open(), fd = %d\n", DEMO_FILE, fd);

    /* Wrap with stdio for convenient formatted I/O */
    FILE *fp = fdopen(fd, "w");
    if (fp == NULL) {
        perror("fdopen");
        close(fd);
        return;
    }
    printf("  Wrapped fd %d with fdopen()\n", fd);

    /* Now we can use fprintf, fputs, etc. */
    fprintf(fp, "Name: %s\n", "Linux System Programming");
    fprintf(fp, "Version: %d.%d\n", 6, 1);
    fprintf(fp, "Score: %.2f\n", 98.5);

    /* IMPORTANT: after fdopen, close via fclose (not close) */
    fclose(fp);  /* this also closes the underlying fd */
    /* close(fd);  -- DON'T do this, fd is already closed by fclose */

    printf("  Wrote formatted data via fprintf on fdopen'd FILE*\n");

    /* Read back */
    fp = fopen(DEMO_FILE, "r");
    if (fp == NULL) {
        perror("fopen for reading");
        return;
    }

    printf("  File contents:\n");
    char line[128];
    while (fgets(line, sizeof(line), fp) != NULL) {
        printf("    %s", line);
    }
    fclose(fp);
    printf("\n");
}

/*
 * Part 5: Demonstrate reading with mixed I/O
 */
static void demo_mixed_read(void)
{
    printf("=== Part 5: Mixed Reading -- stdio read-ahead problem ===\n\n");

    /* Create a test file */
    int fd = open(DEMO_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    const char *data = "AAAA\nBBBB\nCCCC\nDDDD\nEEEE\n";
    if (write(fd, data, strlen(data)) < 0) {
        perror("write");
        close(fd);
        return;
    }
    lseek(fd, 0, SEEK_SET);

    /* Wrap with stdio for reading */
    FILE *fp = fdopen(fd, "r");
    if (fp == NULL) {
        perror("fdopen");
        close(fd);
        return;
    }

    /* Read one line with fgets (stdio may read-ahead more than one line) */
    char line[64];
    if (fgets(line, sizeof(line), fp) != NULL) {
        line[strcspn(line, "\n")] = '\0';  /* strip newline */
        printf("  fgets read: \"%s\"\n", line);
    }

    /* Now check where the fd offset is */
    /* Must use fileno since fd might be stale after fdopen */
    off_t stdio_pos = ftell(fp);
    off_t fd_pos = lseek(fileno(fp), 0, SEEK_CUR);

    printf("  ftell (stdio position):    %ld\n", (long)stdio_pos);
    printf("  lseek (kernel fd offset):  %ld\n", (long)fd_pos);
    printf("\n  Note: fd offset > stdio position because stdio read-ahead\n");
    printf("  buffered more data from the kernel than fgets returned.\n");
    printf("  If we now use read() on the same fd, we'll SKIP data!\n");

    fclose(fp);
    printf("\n");
}

int main(void)
{
    printf("========================================\n");
    printf("   Mixed stdio / System Call I/O Demo\n");
    printf("========================================\n\n");

    demo_mixed_stdout();
    demo_mixed_file();
    demo_mixed_correct();
    demo_fdopen();
    demo_mixed_read();

    /* Cleanup */
    unlink(DEMO_FILE);

    printf("========================================\n");
    printf("  Summary:\n");
    printf("  1. Don't mix stdio and write on same fd\n");
    printf("  2. If you must, fflush() before switching\n");
    printf("  3. Use fdopen() to get stdio on a raw fd\n");
    printf("  4. Close fdopen'd FILE* with fclose()\n");
    printf("========================================\n");

    return EXIT_SUCCESS;
}
