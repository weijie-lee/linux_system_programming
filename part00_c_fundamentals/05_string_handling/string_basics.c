/*
 * string_basics.c - Demonstrates basic string operations: declaration,
 *                   initialization, length, copy, concatenation, comparison,
 *                   and searching.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o string_basics string_basics.c
 * Usage: ./string_basics
 */

#define _POSIX_C_SOURCE 200809L  /* for strdup */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ===================================================================
 * Helper: print a string with its length and raw bytes
 * =================================================================== */

static void print_string_info(const char *label, const char *s)
{
    printf("  %s: \"%s\"\n", label, s);
    printf("    strlen = %zu\n", strlen(s));

    /* Show the raw bytes including the null terminator */
    printf("    bytes: ");
    size_t len = strlen(s);
    for (size_t i = 0; i <= len; i++) {  /* include '\0' */
        if (s[i] == '\0') {
            printf("[\\0]");
        } else {
            printf("%c", s[i]);
        }
    }
    printf("\n");
}

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: String declaration and initialization -------- */
    printf("=== 1. String declaration and initialization ===\n");

    /* Method 1: String literal (pointer to read-only data) */
    const char *s1 = "Hello, World!";
    printf("  s1 (const char *): \"%s\"\n", s1);
    printf("    address of string: %p\n", (void *)s1);
    printf("    sizeof(s1) = %zu (size of a pointer)\n", sizeof(s1));
    printf("    strlen(s1) = %zu\n", strlen(s1));

    /* Method 2: Character array (mutable copy on stack) */
    char s2[] = "Hello, World!";
    printf("  s2 (char[]): \"%s\"\n", s2);
    printf("    address of array: %p\n", (void *)s2);
    printf("    sizeof(s2) = %zu (array size, includes '\\0')\n", sizeof(s2));
    printf("    strlen(s2) = %zu\n", strlen(s2));

    /* Method 3: Explicit character array with size */
    char s3[20] = "Hi";
    printf("  s3 (char[20]): \"%s\"\n", s3);
    printf("    sizeof(s3) = %zu (full array size)\n", sizeof(s3));
    printf("    strlen(s3) = %zu (only counts chars before '\\0')\n", strlen(s3));

    /* Method 4: Character-by-character initialization */
    char s4[] = { 'H', 'e', 'l', 'l', 'o', '\0' };
    printf("  s4 (char-by-char): \"%s\"\n", s4);

    /* Method 5: Heap-allocated with strdup */
    char *s5 = strdup("Heap string");
    if (!s5) {
        perror("strdup");
        return 1;
    }
    printf("  s5 (strdup): \"%s\"\n", s5);
    printf("    address: %p (on the heap)\n", (void *)s5);

    /* s2 is mutable - we can modify it */
    s2[0] = 'h';
    printf("  s2 after s2[0]='h': \"%s\"\n", s2);

    /* s5 is also mutable */
    s5[0] = 'h';
    printf("  s5 after s5[0]='h': \"%s\"\n", s5);

    printf("\n");

    /* ----- Section 2: String length -------------------------------- */
    printf("=== 2. String length (strlen) ===\n");

    const char *test = "Hello";
    printf("  strlen(\"%s\") = %zu\n", test, strlen(test));
    printf("  strlen(\"\") = %zu (empty string)\n", strlen(""));

    /* strlen vs sizeof */
    char arr[] = "Hello";
    printf("  For char arr[] = \"Hello\":\n");
    printf("    strlen(arr) = %zu (chars before '\\0')\n", strlen(arr));
    printf("    sizeof(arr) = %zu (total bytes including '\\0')\n", sizeof(arr));

    printf("\n");

    /* ----- Section 3: String copy ---------------------------------- */
    printf("=== 3. String copy ===\n");

    /* strcpy - copies until '\0' (unsafe if dest too small) */
    char dest1[32];
    strcpy(dest1, "Copied with strcpy");
    print_string_info("strcpy result", dest1);

    /* strncpy - copies at most n characters */
    char dest2[10];
    strncpy(dest2, "Hello, World!", sizeof(dest2) - 1);
    dest2[sizeof(dest2) - 1] = '\0';  /* always null-terminate! */
    print_string_info("strncpy result (truncated)", dest2);

    /* snprintf as a safe copy */
    char dest3[10];
    snprintf(dest3, sizeof(dest3), "%s", "Hello, World!");
    print_string_info("snprintf result (truncated)", dest3);

    /* strdup - allocates new memory and copies */
    char *dest4 = strdup("Duplicated string");
    if (dest4) {
        print_string_info("strdup result", dest4);
        free(dest4);
    }

    printf("\n");

    /* ----- Section 4: String concatenation ------------------------- */
    printf("=== 4. String concatenation ===\n");

    /* strcat - appends to existing string (unsafe) */
    char buf1[32] = "Hello";
    strcat(buf1, ", ");
    strcat(buf1, "World!");
    print_string_info("strcat result", buf1);

    /* strncat - safer concatenation */
    char buf2[16] = "Hello";
    strncat(buf2, ", World! This is too long", sizeof(buf2) - strlen(buf2) - 1);
    print_string_info("strncat result", buf2);

    /* snprintf for safe concatenation */
    char buf3[16];
    snprintf(buf3, sizeof(buf3), "%s%s%s", "Hello", ", ", "World!");
    print_string_info("snprintf concat", buf3);

    printf("\n");

    /* ----- Section 5: String comparison ---------------------------- */
    printf("=== 5. String comparison ===\n");

    const char *a = "apple";
    const char *b = "banana";
    const char *c = "apple";

    /* strcmp: returns 0 if equal, <0 if s1<s2, >0 if s1>s2 */
    printf("  strcmp(\"%s\", \"%s\") = %d\n", a, b, strcmp(a, b));
    printf("  strcmp(\"%s\", \"%s\") = %d\n", b, a, strcmp(b, a));
    printf("  strcmp(\"%s\", \"%s\") = %d\n", a, c, strcmp(a, c));

    /* WRONG way to compare strings */
    printf("\n  WRONG: (a == c) is %s\n", (a == c) ? "true" : "false");
    printf("    This compares addresses, not content!\n");
    printf("    a is at %p, c is at %p\n", (void *)a, (void *)c);
    printf("    They may or may not be the same (compiler may merge literals).\n");

    /* strncmp: compare at most n characters */
    printf("\n  strncmp(\"hello\", \"help\", 3) = %d (first 3 chars equal)\n",
           strncmp("hello", "help", 3));
    printf("  strncmp(\"hello\", \"help\", 4) = %d (differ at 4th char)\n",
           strncmp("hello", "help", 4));

    /* Case-insensitive comparison (POSIX, not standard C) */
    printf("  strcasecmp(\"Hello\", \"hello\") = %d\n",
           strcasecmp("Hello", "hello"));

    printf("\n");

    /* ----- Section 6: String searching ----------------------------- */
    printf("=== 6. String searching ===\n");

    const char *haystack = "The quick brown fox jumps over the lazy dog";

    /* strchr: find first occurrence of a character */
    char *pos = strchr(haystack, 'q');
    if (pos) {
        printf("  strchr('q'): found at offset %td -> \"%s\"\n",
               pos - haystack, pos);
    }

    /* strrchr: find last occurrence of a character */
    pos = strrchr(haystack, 'o');
    if (pos) {
        printf("  strrchr('o'): found at offset %td -> \"%s\"\n",
               pos - haystack, pos);
    }

    /* strstr: find first occurrence of a substring */
    pos = strstr(haystack, "fox");
    if (pos) {
        printf("  strstr(\"fox\"): found at offset %td -> \"%s\"\n",
               pos - haystack, pos);
    }

    /* strstr: not found */
    pos = strstr(haystack, "cat");
    printf("  strstr(\"cat\"): %s\n", pos ? pos : "(not found)");

    /* strpbrk: find first occurrence of any character in a set */
    pos = strpbrk(haystack, "aeiou");
    if (pos) {
        printf("  strpbrk(\"aeiou\"): first vowel at offset %td -> '%c'\n",
               pos - haystack, *pos);
    }

    /* strspn / strcspn: count characters in/not in a set */
    const char *digits = "12345abc678";
    size_t span = strspn(digits, "0123456789");
    printf("  strspn(\"%s\", \"0-9\"): %zu leading digits\n", digits, span);

    span = strcspn(digits, "abc");
    printf("  strcspn(\"%s\", \"abc\"): %zu chars before first 'a','b', or 'c'\n",
           digits, span);

    printf("\n");

    /* ----- Section 7: String tokenization -------------------------- */
    printf("=== 7. String tokenization (strtok_r) ===\n");

    char csv[] = "Alice,30,Engineer,New York";
    char *saveptr;
    char *token;
    int field = 0;

    printf("  Parsing: \"%s\"\n", "Alice,30,Engineer,New York");
    token = strtok_r(csv, ",", &saveptr);
    while (token != NULL) {
        printf("    field[%d] = \"%s\"\n", field++, token);
        token = strtok_r(NULL, ",", &saveptr);
    }

    /* WARNING: csv is now modified! */
    printf("  csv after strtok_r: \"%s\" (only first token remains visible)\n", csv);

    printf("\n");

    /* ----- Section 8: Useful string operations --------------------- */
    printf("=== 8. Other useful operations ===\n");

    /* memset: fill memory */
    char buffer[16];
    memset(buffer, '-', sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';
    printf("  memset with '-': \"%s\"\n", buffer);

    /* memcpy: copy memory (may overlap - use memmove instead) */
    char src_buf[] = "Hello, World!";
    char dst_buf[32];
    memcpy(dst_buf, src_buf, strlen(src_buf) + 1);
    printf("  memcpy result: \"%s\"\n", dst_buf);

    /* memmove: safe for overlapping regions */
    memmove(dst_buf + 7, dst_buf, strlen(dst_buf) + 1);
    memcpy(dst_buf, "HELLO, ", 7);
    printf("  memmove + memcpy: \"%s\"\n", dst_buf);

    /* String to number conversions */
    printf("\n  String to number conversions:\n");
    printf("    atoi(\"42\") = %d\n", atoi("42"));
    printf("    atof(\"3.14\") = %f\n", atof("3.14"));

    /* strtol is safer (detects errors) */
    char *endptr;
    long val = strtol("  123abc", &endptr, 10);
    printf("    strtol(\"  123abc\", 10): value=%ld, stopped at \"%s\"\n",
           val, endptr);

    val = strtol("0xFF", &endptr, 0);  /* auto-detect base */
    printf("    strtol(\"0xFF\", 0): value=%ld\n", val);

    free(s5);

    printf("\n=== Done ===\n");
    return 0;
}
