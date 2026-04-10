/*
 * string_pitfalls.c - Demonstrates common string bugs: buffer overflow
 *                     with strcpy, strncpy not null-terminating, modifying
 *                     string literals, format string issues. Each pitfall
 *                     is clearly labeled with "SAFE" demonstrations.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o string_pitfalls string_pitfalls.c
 * Usage: ./string_pitfalls
 *
 * NOTE: Some examples demonstrate dangerous patterns in a controlled way.
 *       Each dangerous pattern is followed by its safe alternative.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ===================================================================
 * Helper: print raw bytes of a buffer
 * =================================================================== */

static void print_raw(const char *label, const void *buf, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)buf;
    printf("  %s (%zu bytes): [", label, size);
    for (size_t i = 0; i < size; i++) {
        if (i > 0) printf(" ");
        if (bytes[i] >= 32 && bytes[i] < 127) {
            printf("'%c'", bytes[i]);
        } else if (bytes[i] == 0) {
            printf("\\0 ");
        } else {
            printf("x%02X", bytes[i]);
        }
    }
    printf("]\n");
}

/* =================================================================== */

int main(void)
{
    /* ===============================================================
     * PITFALL 1: Buffer overflow with strcpy
     * =============================================================== */
    printf("=== PITFALL 1: Buffer overflow with strcpy ===\n");

    /*
     * DANGEROUS PATTERN (commented out to prevent actual overflow):
     *
     *   char small_buf[8];
     *   strcpy(small_buf, "This string is way too long for the buffer");
     *   // Writes 43 bytes into 8-byte buffer -> stack corruption!
     *
     * This can:
     *   - Overwrite adjacent stack variables
     *   - Overwrite the saved frame pointer
     *   - Overwrite the return address (-> code execution exploit)
     */

    /* SAFE DEMONSTRATION: show how overflow would overwrite memory */
    printf("  Demonstrating adjacent memory overwrite (controlled):\n");

    /* Layout: canary + buffer, we can see overflow by checking canary */
    struct {
        char buffer[8];
        char canary[8];
    } demo;

    memset(&demo, 0, sizeof(demo));
    memcpy(demo.canary, "CANARY!", 8);

    printf("  Before strcpy:\n");
    print_raw("buffer", demo.buffer, 8);
    print_raw("canary", demo.canary, 8);

    /* This strcpy overflows buffer into canary */
    strcpy(demo.buffer, "OVERFLOW");  /* 9 bytes: "OVERFLOW\0" */
    printf("  After strcpy(buffer, \"OVERFLOW\") -- 9 bytes into 8-byte buf:\n");
    print_raw("buffer", demo.buffer, 8);
    print_raw("canary", demo.canary, 8);
    printf("  Canary corrupted! The '\\0' from OVERFLOW wrote into canary.\n");

    /* SAFE ALTERNATIVE */
    printf("\n  SAFE alternative using snprintf:\n");
    char safe_buf[8];
    int n = snprintf(safe_buf, sizeof(safe_buf), "%s", "This string is way too long");
    printf("  snprintf returned %d (would need %d+1 bytes)\n", n, n);
    printf("  safe_buf = \"%s\" (truncated but safe)\n", safe_buf);

    printf("\n");

    /* ===============================================================
     * PITFALL 2: strncpy does NOT null-terminate when src >= n
     * =============================================================== */
    printf("=== PITFALL 2: strncpy not null-terminating ===\n");

    char buf2[5];
    memset(buf2, 'X', sizeof(buf2));  /* fill with 'X' for visibility */

    printf("  Buffer before: ");
    print_raw("buf2", buf2, sizeof(buf2));

    /* strncpy with src length >= n: NO null terminator written! */
    strncpy(buf2, "Hello", 5);
    printf("  After strncpy(buf2, \"Hello\", 5):\n");
    print_raw("buf2", buf2, sizeof(buf2));
    printf("  Notice: NO '\\0' at the end! 'Hello' is exactly 5 chars.\n");

    /*
     * If we tried printf("%s", buf2), it would read past the buffer
     * looking for '\0' - undefined behavior!
     */

    /* SAFE: always manually null-terminate */
    strncpy(buf2, "Hello", sizeof(buf2) - 1);
    buf2[sizeof(buf2) - 1] = '\0';
    printf("  SAFE version: strncpy + manual '\\0': \"%s\"\n", buf2);

    /* Another strncpy quirk: zero-padding wastes time on large buffers */
    char big_buf[1024];
    strncpy(big_buf, "Hi", sizeof(big_buf));
    /* strncpy writes "Hi\0" then fills remaining 1021 bytes with '\0' */
    printf("\n  strncpy quirk: copies 2 chars, then zero-pads %zu bytes!\n",
           sizeof(big_buf) - 3);
    printf("  snprintf doesn't waste time on zero-padding.\n");

    printf("\n");

    /* ===============================================================
     * PITFALL 3: Modifying string literals (segfault)
     * =============================================================== */
    printf("=== PITFALL 3: Modifying string literals ===\n");

    /*
     * DANGEROUS PATTERN (would cause segfault):
     *
     *   char *s = "hello";   // points to read-only .rodata section
     *   s[0] = 'H';          // SEGFAULT: writing to read-only memory
     *
     * The compiler places string literals in a read-only section of the
     * executable. The pointer `s` points to that read-only memory.
     */

    /* Demonstrate the difference between pointer and array */
    const char *literal_ptr = "hello";  /* pointer to read-only data */
    char literal_arr[] = "hello";       /* mutable copy on stack */

    printf("  const char *literal_ptr = \"hello\":\n");
    printf("    address: %p (in .rodata, read-only)\n", (void *)literal_ptr);

    printf("  char literal_arr[] = \"hello\":\n");
    printf("    address: %p (on stack, mutable)\n", (void *)literal_arr);

    /* Modifying the array copy is safe */
    literal_arr[0] = 'H';
    printf("  literal_arr after [0]='H': \"%s\" (OK, it's a stack copy)\n",
           literal_arr);

    printf("  Attempting to modify literal_ptr[0] would SEGFAULT.\n");
    printf("  Always use 'const char *' for string literal pointers!\n");

    printf("\n");

    /* ===============================================================
     * PITFALL 4: Format string vulnerability
     * =============================================================== */
    printf("=== PITFALL 4: Format string vulnerability ===\n");

    char user_input[] = "Hello %x %x %x %x";

    /*
     * DANGEROUS PATTERN:
     *   printf(user_input);
     *
     * If user_input contains format specifiers like %x, %s, %n:
     *   - %x reads values from the stack (information leak)
     *   - %s dereferences stack values as pointers (crash)
     *   - %n WRITES to stack values (code execution!)
     *
     * This is a real-world vulnerability class.
     */

    printf("  Simulating format string attack:\n");
    printf("  User input: \"%s\"\n", user_input);

    /* DANGEROUS (but controlled demo - %x just reads stack values) */
    printf("  printf(user_input) output: ");
    printf(user_input);  /* intentional for demonstration */
    printf("\n");

    /* SAFE: always use a fixed format string */
    printf("  printf(\"%%s\", user_input) output: ");
    printf("%s", user_input);
    printf("\n");

    printf("  RULE: NEVER pass user input as the format string.\n");
    printf("  Always use: printf(\"%%s\", user_data);\n");

    printf("\n");

    /* ===============================================================
     * PITFALL 5: Off-by-one errors
     * =============================================================== */
    printf("=== PITFALL 5: Off-by-one errors ===\n");

    const char *source = "Hello";

    /* BUG: forgot +1 for null terminator */
    size_t bad_len = strlen(source);       /* 5, but need 6 for '\0' */
    size_t good_len = strlen(source) + 1;  /* 6, correct */

    printf("  strlen(\"%s\") = %zu\n", source, bad_len);
    printf("  BAD:  malloc(%zu) - no room for '\\0'!\n", bad_len);
    printf("  GOOD: malloc(%zu) - includes room for '\\0'\n", good_len);

    /* Safe demonstration */
    char *copy = malloc(good_len);
    if (copy) {
        memcpy(copy, source, good_len);
        printf("  Safe copy: \"%s\"\n", copy);
        free(copy);
    }

    printf("\n");

    /* ===============================================================
     * PITFALL 6: strtok modifies the source string
     * =============================================================== */
    printf("=== PITFALL 6: strtok modifies source string ===\n");

    char path[] = "/usr/local/bin/gcc";
    printf("  Before strtok: \"%s\"\n", path);
    print_raw("path bytes", path, strlen(path) + 1);

    /* strtok replaces delimiters with '\0' */
    char *token = strtok(path, "/");
    while (token) {
        printf("  token: \"%s\"\n", token);
        token = strtok(NULL, "/");
    }

    /* Show the damage */
    printf("  After strtok:\n");
    print_raw("path bytes", path, sizeof(path));
    printf("  printf(path) = \"%s\" (only first component visible!)\n", path);

    /* SAFE: work on a copy */
    printf("\n  SAFE: use strdup() to work on a copy:\n");
    const char *original = "/usr/local/bin/gcc";
    char *work_copy = strdup(original);
    if (work_copy) {
        char *saveptr;
        token = strtok_r(work_copy, "/", &saveptr);
        while (token) {
            printf("    token: \"%s\"\n", token);
            token = strtok_r(NULL, "/", &saveptr);
        }
        free(work_copy);
    }
    printf("  Original preserved: \"%s\"\n", original);

    printf("\n");

    /* ===============================================================
     * PITFALL 7: Returning a pointer to a local buffer
     * =============================================================== */
    printf("=== PITFALL 7: Returning pointer to local buffer ===\n");

    printf("  DANGEROUS pattern:\n");
    printf("    char *bad_func(void) {\n");
    printf("        char buf[64] = \"hello\";\n");
    printf("        return buf;  // DANGLING POINTER!\n");
    printf("    }\n");
    printf("  The buffer is on the stack and is deallocated when the\n");
    printf("  function returns. The returned pointer points to garbage.\n");

    printf("\n  SAFE alternatives:\n");
    printf("    1. Return strdup(buf) - caller must free()\n");
    printf("    2. Accept a caller-provided buffer: func(char *buf, size_t size)\n");
    printf("    3. Use a static buffer (but NOT thread-safe)\n");

    printf("\n");

    /* ===============================================================
     * PITFALL 8: Comparing strings with ==
     * =============================================================== */
    printf("=== PITFALL 8: Comparing strings with == ===\n");

    char str_a[] = "hello";
    char str_b[] = "hello";

    printf("  char str_a[] = \"hello\";  (address: %p)\n", (void *)str_a);
    printf("  char str_b[] = \"hello\";  (address: %p)\n", (void *)str_b);

    if (str_a == str_b) {
        printf("  str_a == str_b: TRUE (same address, unexpected)\n");
    } else {
        printf("  str_a == str_b: FALSE (different addresses!)\n");
    }

    if (strcmp(str_a, str_b) == 0) {
        printf("  strcmp(str_a, str_b) == 0: TRUE (content is equal)\n");
    }

    printf("  RULE: Use strcmp() to compare string contents, not ==.\n");

    /* Note: string literals may be merged by the compiler */
    const char *lit_a = "world";
    const char *lit_b = "world";
    printf("\n  String literal merging:\n");
    printf("  const char *lit_a = \"world\"; (addr: %p)\n", (void *)lit_a);
    printf("  const char *lit_b = \"world\"; (addr: %p)\n", (void *)lit_b);
    if (lit_a == lit_b) {
        printf("  lit_a == lit_b: TRUE (compiler merged identical literals)\n");
    } else {
        printf("  lit_a == lit_b: FALSE (compiler did not merge)\n");
    }
    printf("  Don't rely on this! Always use strcmp().\n");

    printf("\n=== Done ===\n");
    return 0;
}
