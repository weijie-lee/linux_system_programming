/*
 * safe_string_ops.c - Demonstrates safe string alternatives: snprintf
 *                     instead of sprintf, strncat with proper size
 *                     calculation, strdup for safe copying, and building
 *                     a simple safe string builder utility.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o safe_string_ops safe_string_ops.c
 * Usage: ./safe_string_ops
 */

#define _POSIX_C_SOURCE 200809L  /* for strdup, strnlen */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <errno.h>

/* ===================================================================
 * 1. Safe string copy: snprintf-based wrapper
 * =================================================================== */

/*
 * safe_strcpy - Copy src into dest, always null-terminates.
 * Returns the number of characters that would have been copied
 * (excluding '\0'). If return value >= dest_size, truncation occurred.
 */
static size_t safe_strcpy(char *dest, size_t dest_size, const char *src)
{
    if (dest_size == 0) return strlen(src);

    int n = snprintf(dest, dest_size, "%s", src);
    return (size_t)n;
}

/* ===================================================================
 * 2. Safe string concatenation: tracks remaining space
 * =================================================================== */

/*
 * safe_strcat - Append src to dest, never exceeds dest_size.
 * Returns 0 on success, -1 if truncation occurred.
 */
static int safe_strcat(char *dest, size_t dest_size, const char *src)
{
    size_t current_len = strnlen(dest, dest_size);

    if (current_len >= dest_size) {
        return -1;  /* dest is already full or not null-terminated */
    }

    size_t remaining = dest_size - current_len;
    int needed = snprintf(dest + current_len, remaining, "%s", src);

    return (needed >= (int)remaining) ? -1 : 0;
}

/* ===================================================================
 * 3. Safe string builder (dynamic growth)
 * =================================================================== */

#define STRBUF_INIT_CAP 64

struct strbuf {
    char  *data;     /* null-terminated string */
    size_t length;   /* current string length (excluding '\0') */
    size_t capacity; /* allocated buffer size */
};

static int strbuf_init(struct strbuf *sb)
{
    sb->data = malloc(STRBUF_INIT_CAP);
    if (!sb->data) return -1;

    sb->data[0] = '\0';
    sb->length = 0;
    sb->capacity = STRBUF_INIT_CAP;
    return 0;
}

static void strbuf_free(struct strbuf *sb)
{
    free(sb->data);
    sb->data = NULL;
    sb->length = 0;
    sb->capacity = 0;
}

/*
 * Ensure the buffer has room for at least `additional` more characters.
 */
static int strbuf_grow(struct strbuf *sb, size_t additional)
{
    size_t needed = sb->length + additional + 1;  /* +1 for '\0' */
    if (needed <= sb->capacity) return 0;

    /* Double the capacity or use needed, whichever is larger */
    size_t new_cap = sb->capacity * 2;
    if (new_cap < needed) new_cap = needed;

    char *new_data = realloc(sb->data, new_cap);
    if (!new_data) return -1;

    sb->data = new_data;
    sb->capacity = new_cap;
    return 0;
}

static int strbuf_append(struct strbuf *sb, const char *str)
{
    size_t len = strlen(str);
    if (strbuf_grow(sb, len) != 0) return -1;

    memcpy(sb->data + sb->length, str, len + 1);  /* include '\0' */
    sb->length += len;
    return 0;
}

static int strbuf_append_char(struct strbuf *sb, char c)
{
    if (strbuf_grow(sb, 1) != 0) return -1;

    sb->data[sb->length++] = c;
    sb->data[sb->length] = '\0';
    return 0;
}

static int strbuf_appendf(struct strbuf *sb, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

static int strbuf_appendf(struct strbuf *sb, const char *fmt, ...)
{
    va_list ap;

    /* First pass: determine needed size */
    va_start(ap, fmt);
    int needed = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);

    if (needed < 0) return -1;

    if (strbuf_grow(sb, (size_t)needed) != 0) return -1;

    /* Second pass: actually write */
    va_start(ap, fmt);
    vsnprintf(sb->data + sb->length, (size_t)needed + 1, fmt, ap);
    va_end(ap);

    sb->length += (size_t)needed;
    return 0;
}

/*
 * Transfer ownership of the internal buffer to the caller.
 * The strbuf is left empty. Caller must free() the returned pointer.
 */
static char *strbuf_detach(struct strbuf *sb)
{
    char *result = sb->data;
    sb->data = NULL;
    sb->length = 0;
    sb->capacity = 0;
    return result;
}

/* ===================================================================
 * 4. Safe number-to-string conversions
 * =================================================================== */

static int safe_itoa(char *buf, size_t buf_size, int value)
{
    int n = snprintf(buf, buf_size, "%d", value);
    return (n >= (int)buf_size) ? -1 : 0;
}

/* ===================================================================
 * 5. Safe string-to-number conversion with error checking
 * =================================================================== */

static bool safe_strtol(const char *str, long *result)
{
    if (!str || *str == '\0') return false;

    char *endptr;
    errno = 0;
    long val = strtol(str, &endptr, 10);

    /* Check for errors: overflow, underflow, or no digits found */
    if (errno != 0) return false;
    if (endptr == str) return false;  /* no digits */
    if (*endptr != '\0') return false;  /* trailing garbage */

    *result = val;
    return true;
}

/* ===================================================================
 * 6. Safe string join
 * =================================================================== */

/*
 * Join an array of strings with a separator.
 * Returns a heap-allocated string (caller must free).
 */
static char *safe_join(const char **strings, size_t count, const char *sep)
{
    if (count == 0) return strdup("");

    /* Calculate total length */
    size_t total = 0;
    size_t sep_len = strlen(sep);
    for (size_t i = 0; i < count; i++) {
        total += strlen(strings[i]);
        if (i < count - 1) total += sep_len;
    }

    char *result = malloc(total + 1);
    if (!result) return NULL;

    char *ptr = result;
    for (size_t i = 0; i < count; i++) {
        size_t len = strlen(strings[i]);
        memcpy(ptr, strings[i], len);
        ptr += len;
        if (i < count - 1) {
            memcpy(ptr, sep, sep_len);
            ptr += sep_len;
        }
    }
    *ptr = '\0';

    return result;
}

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: snprintf instead of sprintf/strcpy ----------- */
    printf("=== 1. snprintf: safe formatted output ===\n");

    char buf[16];

    /* Safe copy with truncation detection */
    int n = snprintf(buf, sizeof(buf), "%s", "Hello, World!");
    printf("  snprintf into buf[16]: \"%s\"\n", buf);
    printf("  Returned %d, buf_size %zu: %s\n",
           n, sizeof(buf), (n >= (int)sizeof(buf)) ? "TRUNCATED" : "complete");

    n = snprintf(buf, sizeof(buf), "%s", "Short");
    printf("  snprintf into buf[16]: \"%s\"\n", buf);
    printf("  Returned %d, buf_size %zu: %s\n",
           n, sizeof(buf), (n >= (int)sizeof(buf)) ? "TRUNCATED" : "complete");

    /* Safe formatting */
    n = snprintf(buf, sizeof(buf), "pid=%d, uid=%d", 12345, 1000);
    printf("  snprintf formatted: \"%s\" (%s)\n",
           buf, (n >= (int)sizeof(buf)) ? "truncated" : "complete");

    printf("\n");

    /* ----- Section 2: safe_strcpy wrapper -------------------------- */
    printf("=== 2. safe_strcpy wrapper ===\n");

    char dest[10];

    size_t needed = safe_strcpy(dest, sizeof(dest), "Hello");
    printf("  safe_strcpy(\"Hello\"): \"%s\" (needed %zu, have %zu) %s\n",
           dest, needed, sizeof(dest),
           (needed >= sizeof(dest)) ? "[TRUNCATED]" : "[OK]");

    needed = safe_strcpy(dest, sizeof(dest), "This is a very long string");
    printf("  safe_strcpy(\"This is...\"): \"%s\" (needed %zu, have %zu) %s\n",
           dest, needed, sizeof(dest),
           (needed >= sizeof(dest)) ? "[TRUNCATED]" : "[OK]");

    printf("\n");

    /* ----- Section 3: safe_strcat ---------------------------------- */
    printf("=== 3. safe_strcat (bounded concatenation) ===\n");

    char concat_buf[20];
    safe_strcpy(concat_buf, sizeof(concat_buf), "Hello");
    printf("  Start: \"%s\"\n", concat_buf);

    int rc = safe_strcat(concat_buf, sizeof(concat_buf), ", ");
    printf("  +\", \": \"%s\" (%s)\n", concat_buf, rc == 0 ? "OK" : "TRUNCATED");

    rc = safe_strcat(concat_buf, sizeof(concat_buf), "World");
    printf("  +\"World\": \"%s\" (%s)\n", concat_buf, rc == 0 ? "OK" : "TRUNCATED");

    rc = safe_strcat(concat_buf, sizeof(concat_buf), "! How are you?");
    printf("  +\"! How are you?\": \"%s\" (%s)\n",
           concat_buf, rc == 0 ? "OK" : "TRUNCATED");

    printf("\n");

    /* ----- Section 4: strdup for safe copying ---------------------- */
    printf("=== 4. strdup for safe copying ===\n");

    const char *original = "System programming is fun!";
    char *copy = strdup(original);
    if (!copy) {
        perror("strdup");
        return 1;
    }

    printf("  original: \"%s\" (addr: %p)\n", original, (void *)original);
    printf("  copy:     \"%s\" (addr: %p)\n", copy, (void *)copy);

    /* Modify the copy without affecting the original */
    copy[0] = 's';
    printf("  After modifying copy[0]:\n");
    printf("  original: \"%s\" (unchanged)\n", original);
    printf("  copy:     \"%s\" (modified)\n", copy);

    free(copy);

    printf("\n");

    /* ----- Section 5: String builder ------------------------------- */
    printf("=== 5. String builder (dynamic growth) ===\n");

    struct strbuf sb;
    if (strbuf_init(&sb) != 0) {
        fprintf(stderr, "strbuf_init failed\n");
        return 1;
    }

    printf("  Initial capacity: %zu\n", sb.capacity);

    strbuf_append(&sb, "SELECT ");
    strbuf_append(&sb, "name, age, email ");
    strbuf_append(&sb, "FROM users ");
    strbuf_append(&sb, "WHERE ");

    /* Append formatted strings */
    strbuf_appendf(&sb, "age > %d ", 18);
    strbuf_appendf(&sb, "AND city = '%s' ", "Beijing");
    strbuf_append(&sb, "ORDER BY name");
    strbuf_append_char(&sb, ';');

    printf("  Built string (len=%zu, cap=%zu):\n", sb.length, sb.capacity);
    printf("  \"%s\"\n", sb.data);

    /* Detach: transfer ownership to caller */
    char *query = strbuf_detach(&sb);
    printf("  Detached string: \"%s\"\n", query);
    free(query);

    /* sb is now empty */
    strbuf_free(&sb);  /* safe to call even after detach */

    printf("\n");

    /* ----- Section 6: Building a path safely ----------------------- */
    printf("=== 6. Building paths safely ===\n");

    char path[256];
    const char *home = "/home/user";
    const char *subdir = "documents";
    const char *file = "notes.txt";

    n = snprintf(path, sizeof(path), "%s/%s/%s", home, subdir, file);
    printf("  Path: \"%s\" (len=%d, %s)\n",
           path, n, (n >= (int)sizeof(path)) ? "TRUNCATED" : "OK");

    /* Building path incrementally */
    struct strbuf pathbuf;
    strbuf_init(&pathbuf);
    strbuf_append(&pathbuf, home);
    strbuf_append_char(&pathbuf, '/');
    strbuf_append(&pathbuf, subdir);
    strbuf_append_char(&pathbuf, '/');
    strbuf_append(&pathbuf, file);
    printf("  Path (strbuf): \"%s\"\n", pathbuf.data);
    strbuf_free(&pathbuf);

    printf("\n");

    /* ----- Section 7: Safe number conversions ---------------------- */
    printf("=== 7. Safe number conversions ===\n");

    char numbuf[16];
    safe_itoa(numbuf, sizeof(numbuf), 42);
    printf("  safe_itoa(42): \"%s\"\n", numbuf);

    safe_itoa(numbuf, sizeof(numbuf), -12345);
    printf("  safe_itoa(-12345): \"%s\"\n", numbuf);

    /* String to number with full error checking */
    const char *test_values[] = {
        "42", "-100", "0", "  ", "12abc", "99999999999999999999", "", "hello",
    };
    size_t test_count = sizeof(test_values) / sizeof(test_values[0]);

    printf("\n  safe_strtol results:\n");
    for (size_t i = 0; i < test_count; i++) {
        long result;
        bool ok = safe_strtol(test_values[i], &result);
        if (ok) {
            printf("    \"%s\" -> %ld (OK)\n", test_values[i], result);
        } else {
            printf("    \"%s\" -> INVALID\n", test_values[i]);
        }
    }

    printf("\n");

    /* ----- Section 8: Safe string join ----------------------------- */
    printf("=== 8. Safe string join ===\n");

    const char *words[] = { "Hello", "World", "from", "C" };
    char *joined = safe_join(words, 4, " ");
    if (joined) {
        printf("  join(\" \"): \"%s\"\n", joined);
        free(joined);
    }

    const char *parts[] = { "usr", "local", "bin" };
    joined = safe_join(parts, 3, "/");
    if (joined) {
        printf("  join(\"/\"): \"%s\"\n", joined);
        free(joined);
    }

    const char *csv_fields[] = { "Alice", "30", "Engineer" };
    joined = safe_join(csv_fields, 3, ",");
    if (joined) {
        printf("  join(\",\"): \"%s\"\n", joined);
        free(joined);
    }

    printf("\n");

    /* ----- Section 9: Comparison of approaches --------------------- */
    printf("=== 9. Summary: safe vs unsafe ===\n");

    printf("  +-----------------+--------------------+-------------------+\n");
    printf("  | Operation       | UNSAFE             | SAFE              |\n");
    printf("  +-----------------+--------------------+-------------------+\n");
    printf("  | Copy            | strcpy             | snprintf / strdup |\n");
    printf("  | Concatenate     | strcat / sprintf   | snprintf/strncat  |\n");
    printf("  | Format          | sprintf            | snprintf          |\n");
    printf("  | Read line       | gets (REMOVED!)    | fgets             |\n");
    printf("  | Tokenize        | strtok             | strtok_r          |\n");
    printf("  | Print user data | printf(user_data)  | printf(\"%%s\",data) |\n");
    printf("  | Dynamic build   | repeated strcat    | strbuf / realloc  |\n");
    printf("  +-----------------+--------------------+-------------------+\n");

    printf("\n=== Done ===\n");
    return 0;
}
