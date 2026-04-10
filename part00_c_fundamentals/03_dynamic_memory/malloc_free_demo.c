/*
 * malloc_free_demo.c  —  Basic dynamic memory allocation with malloc, calloc, free.
 *
 * Demonstrates:
 *   1. malloc: allocating uninitialized memory, checking return value.
 *   2. calloc: allocating zero-initialized memory, integer overflow safety.
 *   3. Proper cleanup with free and NULL-ifying dangling pointers.
 *   4. Printing raw (uninitialized) memory to show malloc does NOT zero-fill.
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o malloc_free_demo malloc_free_demo.c
 *
 * Run:
 *   ./malloc_free_demo
 *
 * Observe system calls:
 *   strace -e trace=brk,mmap,munmap ./malloc_free_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ---------- Helper: print a hex dump of memory ---------- */
static void hex_dump(const char *label, const void *ptr, size_t len)
{
    const unsigned char *p = (const unsigned char *)ptr;
    printf("[%s] %zu bytes at %p:\n  ", label, len, ptr);
    for (size_t i = 0; i < len; i++) {
        printf("%02x ", p[i]);
        if ((i + 1) % 16 == 0 && i + 1 < len)
            printf("\n  ");
    }
    printf("\n\n");
}

/* ---------- Demo 1: malloc basics ---------- */
static void demo_malloc_basics(void)
{
    printf("=== Demo 1: malloc basics ===\n\n");

    const size_t count = 10;
    int *arr = malloc(count * sizeof(int));
    if (arr == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    printf("Allocated %zu ints (%zu bytes) at %p\n",
           count, count * sizeof(int), (void *)arr);

    /* Show that malloc memory is NOT initialized (contents are indeterminate). */
    hex_dump("malloc (before init)", arr, count * sizeof(int));

    /* Initialize and use */
    for (size_t i = 0; i < count; i++) {
        arr[i] = (int)(i * i);
    }

    printf("After initialization:\n  ");
    for (size_t i = 0; i < count; i++) {
        printf("arr[%zu]=%d ", i, arr[i]);
    }
    printf("\n\n");

    /* Free and NULL-ify */
    free(arr);
    arr = NULL;
    printf("Memory freed, pointer set to NULL.\n\n");
}

/* ---------- Demo 2: calloc — zero-initialized allocation ---------- */
static void demo_calloc(void)
{
    printf("=== Demo 2: calloc (zero-initialized) ===\n\n");

    const size_t count = 10;
    int *arr = calloc(count, sizeof(int));
    if (arr == NULL) {
        perror("calloc");
        exit(EXIT_FAILURE);
    }

    printf("calloc(%zu, %zu) at %p\n", count, sizeof(int), (void *)arr);

    /* Verify all bytes are zero */
    hex_dump("calloc (should be all zeros)", arr, count * sizeof(int));

    int all_zero = 1;
    for (size_t i = 0; i < count; i++) {
        if (arr[i] != 0) {
            all_zero = 0;
            break;
        }
    }
    printf("All elements zero: %s\n\n", all_zero ? "YES" : "NO");

    free(arr);
    arr = NULL;
}

/* ---------- Demo 3: calloc overflow protection ---------- */
static void demo_calloc_overflow(void)
{
    printf("=== Demo 3: calloc integer overflow protection ===\n\n");

    /*
     * Try to allocate an absurdly large block.
     * calloc internally checks for nmemb * size overflow.
     * On a 64-bit system with overcommit, this may or may not fail
     * depending on the values.  We use values that definitely overflow
     * a size_t multiplication on both 32-bit and 64-bit.
     */
    size_t nmemb = SIZE_MAX / 2 + 2; /* ensures nmemb * 4 overflows */
    size_t elem_size = 4;

    printf("Attempting calloc(%zu, %zu) — this should overflow and fail.\n",
           nmemb, elem_size);

    void *p = calloc(nmemb, elem_size);
    if (p == NULL) {
        printf("calloc returned NULL — overflow detected! (This is correct.)\n\n");
    } else {
        printf("calloc unexpectedly succeeded at %p (freeing it).\n\n", p);
        free(p);
    }
}

/* ---------- Demo 4: allocating a struct ---------- */
struct student {
    char name[64];
    int  age;
    float gpa;
};

static void demo_struct_alloc(void)
{
    printf("=== Demo 4: allocating a struct on the heap ===\n\n");

    struct student *s = malloc(sizeof(struct student));
    if (s == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    /* Initialize fields */
    snprintf(s->name, sizeof(s->name), "Alice");
    s->age = 22;
    s->gpa = 3.85f;

    printf("Student: name=%s, age=%d, gpa=%.2f\n", s->name, s->age, s->gpa);
    printf("Struct size=%zu, allocated at %p\n\n", sizeof(struct student), (void *)s);

    free(s);
    s = NULL;
}

/* ---------- Demo 5: allocating a string (common pattern) ---------- */
static char *duplicate_string(const char *src)
{
    if (src == NULL)
        return NULL;

    size_t len = strlen(src) + 1; /* +1 for null terminator */
    char *dup = malloc(len);
    if (dup == NULL)
        return NULL;

    memcpy(dup, src, len);
    return dup; /* Caller is responsible for free() */
}

static void demo_string_dup(void)
{
    printf("=== Demo 5: heap-allocated string duplication ===\n\n");

    const char *original = "Hello, dynamic memory!";
    char *copy = duplicate_string(original);
    if (copy == NULL) {
        perror("duplicate_string");
        exit(EXIT_FAILURE);
    }

    printf("Original : \"%s\" at %p\n", original, (const void *)original);
    printf("Copy     : \"%s\" at %p\n", copy, (void *)copy);
    printf("Addresses differ: %s\n\n", (original != copy) ? "YES" : "NO");

    free(copy);
    copy = NULL;
}

/* ---------- main ---------- */
int main(void)
{
    printf("======================================\n");
    printf("  malloc / calloc / free  Demo\n");
    printf("======================================\n\n");

    demo_malloc_basics();
    demo_calloc();
    demo_calloc_overflow();
    demo_struct_alloc();
    demo_string_dup();

    printf("All demos completed. No memory leaks.\n");
    printf("Verify with: valgrind --leak-check=full ./malloc_free_demo\n");

    return 0;
}
