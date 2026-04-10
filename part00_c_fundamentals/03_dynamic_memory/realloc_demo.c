/*
 * realloc_demo.c  —  Demonstrates realloc: growing, shrinking, and
 *                     building a dynamic array (vector) that grows on demand.
 *
 * Demonstrates:
 *   1. Growing a buffer with realloc (address may change).
 *   2. Shrinking a buffer with realloc.
 *   3. The CORRECT pattern: use a temp pointer to avoid losing the original
 *      on failure.
 *   4. Building a dynamic int array that doubles its capacity.
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o realloc_demo realloc_demo.c
 *
 * Run:
 *   ./realloc_demo
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================
 * Demo 1: Basic realloc — grow and shrink
 * ================================================================ */
static void demo_grow_and_shrink(void)
{
    printf("=== Demo 1: grow and shrink with realloc ===\n\n");

    /* Start with 5 ints */
    size_t count = 5;
    int *arr = malloc(count * sizeof(int));
    if (arr == NULL) {
        perror("malloc");
        exit(EXIT_FAILURE);
    }

    for (size_t i = 0; i < count; i++)
        arr[i] = (int)(i + 1);

    printf("Initial (%zu elements) at %p: ", count, (void *)arr);
    for (size_t i = 0; i < count; i++)
        printf("%d ", arr[i]);
    printf("\n");

    /* --- Grow to 10 ints --- */
    size_t new_count = 10;

    /*
     * CORRECT pattern: use a temporary pointer.
     * If realloc fails, tmp is NULL but arr is still valid.
     */
    int *tmp = realloc(arr, new_count * sizeof(int));
    if (tmp == NULL) {
        perror("realloc (grow)");
        free(arr);
        exit(EXIT_FAILURE);
    }
    arr = tmp;

    /* Initialize newly allocated portion */
    for (size_t i = count; i < new_count; i++)
        arr[i] = (int)(i + 1);
    count = new_count;

    printf("After grow (%zu elements) at %p: ", count, (void *)arr);
    for (size_t i = 0; i < count; i++)
        printf("%d ", arr[i]);
    printf("\n");

    /* Check if address changed */
    printf("  (Address %s after grow)\n",
           (void *)tmp == (void *)arr ? "unchanged" : "CHANGED");

    /* --- Shrink to 3 ints --- */
    new_count = 3;
    tmp = realloc(arr, new_count * sizeof(int));
    if (tmp == NULL) {
        perror("realloc (shrink)");
        free(arr);
        exit(EXIT_FAILURE);
    }
    arr = tmp;
    count = new_count;

    printf("After shrink (%zu elements) at %p: ", count, (void *)arr);
    for (size_t i = 0; i < count; i++)
        printf("%d ", arr[i]);
    printf("\n");

    /* Original data in the first 3 slots should be preserved */
    printf("  Data preserved: arr[0]=%d, arr[1]=%d, arr[2]=%d\n\n",
           arr[0], arr[1], arr[2]);

    free(arr);
    arr = NULL;
}

/* ================================================================
 * Demo 2: The WRONG way to use realloc (shown but not executed)
 * ================================================================ */
static void demo_wrong_realloc_pattern(void)
{
    printf("=== Demo 2: WRONG vs CORRECT realloc patterns ===\n\n");

    printf("  WRONG pattern (memory leak on failure):\n");
    printf("    p = realloc(p, new_size);\n");
    printf("    // If realloc returns NULL, old p is lost! Memory leak.\n\n");

    printf("  CORRECT pattern:\n");
    printf("    void *tmp = realloc(p, new_size);\n");
    printf("    if (tmp == NULL) { handle_error(); free(p); return; }\n");
    printf("    p = tmp;\n\n");

    /* Demonstrate realloc(NULL, size) == malloc(size) */
    printf("  Special case: realloc(NULL, size) behaves like malloc(size):\n");
    int *p = NULL;
    int *tmp = realloc(p, 5 * sizeof(int));
    if (tmp == NULL) {
        perror("realloc(NULL, ...)");
        exit(EXIT_FAILURE);
    }
    p = tmp;

    for (int i = 0; i < 5; i++)
        p[i] = i * 10;

    printf("    realloc(NULL, 20) returned %p: ", (void *)p);
    for (int i = 0; i < 5; i++)
        printf("%d ", p[i]);
    printf("\n\n");

    free(p);
    p = NULL;
}

/* ================================================================
 * Demo 3: Dynamic array (vector) with doubling strategy
 * ================================================================ */

struct int_vector {
    int    *data;     /* Heap-allocated storage                 */
    size_t  size;     /* Number of elements currently stored    */
    size_t  capacity; /* Number of elements allocated for       */
};

/* Initialize vector with an initial capacity */
static int vector_init(struct int_vector *v, size_t initial_cap)
{
    if (initial_cap == 0)
        initial_cap = 4; /* minimum sensible capacity */

    v->data = malloc(initial_cap * sizeof(int));
    if (v->data == NULL)
        return -1;

    v->size = 0;
    v->capacity = initial_cap;
    return 0;
}

/* Append an element; grow by doubling if needed */
static int vector_push_back(struct int_vector *v, int value)
{
    if (v->size == v->capacity) {
        /* Double the capacity */
        size_t new_cap = v->capacity * 2;
        if (new_cap < v->capacity) {
            /* Overflow check */
            fprintf(stderr, "vector_push_back: capacity overflow\n");
            return -1;
        }

        int *tmp = realloc(v->data, new_cap * sizeof(int));
        if (tmp == NULL) {
            perror("vector_push_back: realloc");
            return -1; /* v->data is still valid */
        }

        v->data = tmp;
        v->capacity = new_cap;
    }

    v->data[v->size] = value;
    v->size++;
    return 0;
}

/* Get element at index (with bounds check) */
static int vector_get(const struct int_vector *v, size_t index, int *out)
{
    if (index >= v->size) {
        fprintf(stderr, "vector_get: index %zu out of bounds (size=%zu)\n",
                index, v->size);
        return -1;
    }
    *out = v->data[index];
    return 0;
}

/* Destroy and free all resources */
static void vector_destroy(struct int_vector *v)
{
    free(v->data);
    v->data = NULL;
    v->size = 0;
    v->capacity = 0;
}

static void demo_dynamic_array(void)
{
    printf("=== Demo 3: dynamic array (vector) with realloc ===\n\n");

    struct int_vector vec;
    if (vector_init(&vec, 4) != 0) {
        fprintf(stderr, "Failed to initialize vector\n");
        exit(EXIT_FAILURE);
    }

    printf("Initial: size=%zu, capacity=%zu, data=%p\n",
           vec.size, vec.capacity, (void *)vec.data);

    /* Push 20 elements to trigger several reallocations */
    const int num_elements = 20;
    for (int i = 0; i < num_elements; i++) {
        size_t old_cap = vec.capacity;
        void *old_ptr = vec.data;

        if (vector_push_back(&vec, i * 100) != 0) {
            fprintf(stderr, "push_back failed at i=%d\n", i);
            vector_destroy(&vec);
            exit(EXIT_FAILURE);
        }

        /* Report when reallocation occurs */
        if (vec.capacity != old_cap || vec.data != old_ptr) {
            printf("  [realloc] pushed %d: capacity %zu -> %zu, "
                   "ptr %p -> %p\n",
                   i * 100, old_cap, vec.capacity, old_ptr, (void *)vec.data);
        }
    }

    printf("\nFinal: size=%zu, capacity=%zu\n", vec.size, vec.capacity);

    /* Verify contents */
    printf("Contents: ");
    for (size_t i = 0; i < vec.size; i++) {
        int val;
        if (vector_get(&vec, i, &val) == 0)
            printf("%d ", val);
    }
    printf("\n");

    /* Bounds check test */
    int dummy;
    printf("\nBounds check test (index=999): ");
    if (vector_get(&vec, 999, &dummy) != 0)
        printf("Correctly rejected out-of-bounds access.\n");

    printf("\n");
    vector_destroy(&vec);
    printf("Vector destroyed.\n\n");
}

/* ================================================================
 * Demo 4: Building a string with realloc (reading "lines")
 * ================================================================ */
static void demo_string_builder(void)
{
    printf("=== Demo 4: building a string incrementally with realloc ===\n\n");

    /* Simulate appending several strings (like reading lines) */
    const char *parts[] = {
        "Hello, ",
        "this is ",
        "a string ",
        "built with ",
        "realloc!",
        NULL
    };

    char  *result = NULL;
    size_t result_len = 0; /* length without null terminator */

    for (const char **p = parts; *p != NULL; p++) {
        size_t part_len = strlen(*p);
        size_t new_len  = result_len + part_len;

        /* +1 for null terminator */
        char *tmp = realloc(result, new_len + 1);
        if (tmp == NULL) {
            perror("realloc (string builder)");
            free(result);
            exit(EXIT_FAILURE);
        }
        result = tmp;

        /* Copy new part at the end */
        memcpy(result + result_len, *p, part_len);
        result_len = new_len;
        result[result_len] = '\0'; /* always null-terminate */

        printf("  Appended \"%s\" -> \"%s\" (len=%zu)\n", *p, result, result_len);
    }

    printf("\nFinal string: \"%s\"\n", result);
    printf("Total length: %zu\n\n", result_len);

    free(result);
    result = NULL;
}

/* ================================================================
 * main
 * ================================================================ */
int main(void)
{
    printf("==========================================\n");
    printf("  realloc Demo — grow, shrink, dynamic array\n");
    printf("==========================================\n\n");

    demo_grow_and_shrink();
    demo_wrong_realloc_pattern();
    demo_dynamic_array();
    demo_string_builder();

    printf("All demos completed. No memory leaks.\n");
    printf("Verify with: valgrind --leak-check=full ./realloc_demo\n");

    return 0;
}
