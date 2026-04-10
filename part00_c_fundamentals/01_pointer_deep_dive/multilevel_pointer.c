/*
 * multilevel_pointer.c - Demonstrate multi-level (pointer-to-pointer) usage
 *
 * Shows:
 *   - Basic int** concept: why an extra level of indirection is needed
 *   - Modifying a caller's pointer from inside a function
 *   - Dynamic 2D array via pointer-to-pointer (array of row pointers)
 *   - Simulating and inspecting main()'s argv (char *argv[])
 *   - Triple pointer (int***) for completeness
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o multilevel_pointer multilevel_pointer.c
 * Usage:   ./multilevel_pointer
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- helpers ---------- */

static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/* ---------- Demo 1: basic pointer-to-pointer ---------- */

static void demo_basic_pp(void)
{
    print_separator("Basic Pointer-to-Pointer");

    int x = 42;
    int *p = &x;
    int **pp = &p;

    printf("  Variable layout:\n");
    printf("    x   at %p, value = %d\n",     (void *)&x,  x);
    printf("    p   at %p, value = %p (== &x)\n",
           (void *)&p, (void *)p);
    printf("    pp  at %p, value = %p (== &p)\n",
           (void *)&pp, (void *)pp);

    printf("\n  Dereferencing chain:\n");
    printf("    **pp = %d  (go to pp -> p -> x)\n", **pp);
    printf("    *pp  = %p  (go to pp -> p, which holds &x)\n", (void *)*pp);
    printf("    pp   = %p  (pp itself holds &p)\n", (void *)pp);

    printf("\n  Memory diagram:\n");
    printf("    pp (%p) ---> p (%p) ---> x (%p) = %d\n",
           (void *)&pp, (void *)&p, (void *)&x, x);

    /* Modify x through pp */
    **pp = 100;
    printf("\n  After **pp = 100:\n");
    printf("    x = %d  (modified through two levels of indirection)\n", x);
}

/* ---------- Demo 2: modifying a caller's pointer ---------- */

/*
 * Common pattern: a function that allocates memory and returns it
 * through a pointer parameter (instead of return value).
 *
 * Why int** instead of int*?
 *   - C passes everything by value
 *   - To modify an int, pass int* (pointer to int)
 *   - To modify an int*, pass int** (pointer to pointer-to-int)
 */
static int allocate_array(int **out_arr, size_t n)
{
    if (out_arr == NULL || n == 0) {
        return -1;
    }

    *out_arr = malloc(n * sizeof(int));
    if (*out_arr == NULL) {
        perror("malloc");
        return -1;
    }

    /* Fill with values */
    for (size_t i = 0; i < n; i++) {
        (*out_arr)[i] = (int)(i * i);
    }

    return 0;
}

/* Wrong version: modifying a local copy of the pointer */
static int allocate_array_wrong(int *out_arr, size_t n)
{
    /* out_arr is a local copy -- changes to it are lost on return */
    out_arr = malloc(n * sizeof(int));
    if (out_arr == NULL) return -1;
    for (size_t i = 0; i < n; i++) {
        out_arr[i] = (int)(i * i);
    }
    /* Memory leak: we can never free this! */
    free(out_arr);  /* clean up since caller never sees it */
    return 0;
}

static void demo_modify_caller_pointer(void)
{
    print_separator("Modifying Caller's Pointer (Why int** is Needed)");

    /* Wrong way */
    printf("  --- Wrong way: passing int* ---\n");
    int *arr_wrong = NULL;
    printf("  Before: arr_wrong = %p\n", (void *)arr_wrong);
    allocate_array_wrong(arr_wrong, 5);
    printf("  After:  arr_wrong = %p  (still NULL! pointer was not modified)\n",
           (void *)arr_wrong);

    /* Correct way */
    printf("\n  --- Correct way: passing int** ---\n");
    int *arr = NULL;
    printf("  Before: arr = %p\n", (void *)arr);

    if (allocate_array(&arr, 5) == 0) {
        printf("  After:  arr = %p  (now points to allocated memory)\n",
               (void *)arr);
        printf("  Values: ");
        for (size_t i = 0; i < 5; i++) {
            printf("%d ", arr[i]);
        }
        printf("\n");
        free(arr);
    }

    printf("\n  Stack frame illustration:\n");
    printf("    allocate_array(&arr, 5):\n");
    printf("    +---------------------+\n");
    printf("    | allocate_array()    |\n");
    printf("    |  out_arr = &arr     |---+\n");
    printf("    +---------------------+   |\n");
    printf("    | main()              |   |\n");
    printf("    |  arr = NULL --------+<--+  *out_arr = malloc(...)\n");
    printf("    +---------------------+      modifies arr in main!\n");
}

/* ---------- Demo 3: dynamic 2D array ---------- */

static int **create_matrix(size_t rows, size_t cols)
{
    /* Step 1: allocate array of row pointers */
    int **matrix = malloc(rows * sizeof(int *));
    if (matrix == NULL) {
        perror("malloc rows");
        return NULL;
    }

    /* Step 2: allocate each row */
    for (size_t r = 0; r < rows; r++) {
        matrix[r] = malloc(cols * sizeof(int));
        if (matrix[r] == NULL) {
            perror("malloc col");
            /* Clean up previously allocated rows */
            for (size_t i = 0; i < r; i++) {
                free(matrix[i]);
            }
            free(matrix);
            return NULL;
        }
        /* Initialize */
        for (size_t c = 0; c < cols; c++) {
            matrix[r][c] = (int)(r * cols + c + 1);
        }
    }

    return matrix;
}

static void free_matrix(int **matrix, size_t rows)
{
    if (matrix == NULL) return;
    for (size_t r = 0; r < rows; r++) {
        free(matrix[r]);
    }
    free(matrix);
}

static void demo_dynamic_2d_array(void)
{
    print_separator("Dynamic 2D Array via int**");

    size_t rows = 3, cols = 4;
    int **matrix = create_matrix(rows, cols);
    if (matrix == NULL) return;

    printf("  matrix (int**) at %p\n\n", (void *)matrix);

    /* Show the pointer structure */
    printf("  Row pointer array:\n");
    for (size_t r = 0; r < rows; r++) {
        printf("    matrix[%zu] at %p, points to %p\n",
               r, (void *)&matrix[r], (void *)matrix[r]);
    }

    /* Print values */
    printf("\n  Matrix contents (%zu x %zu):\n", rows, cols);
    for (size_t r = 0; r < rows; r++) {
        printf("    [");
        for (size_t c = 0; c < cols; c++) {
            printf("%3d", matrix[r][c]);
            if (c < cols - 1) printf(",");
        }
        printf(" ]\n");
    }

    printf("\n  Memory layout (NOT contiguous like static 2D array!):\n");
    printf("    matrix ---> [ ptr_row0 | ptr_row1 | ptr_row2 ]\n");
    printf("                    |          |          |\n");
    printf("                    v          v          v\n");
    printf("                 [1,2,3,4]  [5,6,7,8]  [9,10,11,12]\n");
    printf("                 (separate heap allocations)\n");

    printf("\n  Access: matrix[r][c] == *(*(matrix + r) + c)\n");
    printf("  Example: matrix[1][2] = *(*(matrix+1)+2) = %d\n",
           *(*(matrix + 1) + 2));

    free_matrix(matrix, rows);
}

/* ---------- Demo 4: simulating argv ---------- */

static void print_args(int argc, char **argv)
{
    printf("  argc = %d\n", argc);
    for (int i = 0; i < argc; i++) {
        printf("  argv[%d] at %p -> \"%s\" (at %p)\n",
               i, (void *)&argv[i], argv[i], (void *)argv[i]);
    }
    if (argv[argc] == NULL) {
        printf("  argv[%d] = NULL (sentinel)\n", argc);
    }
}

static void demo_argv_simulation(void)
{
    print_separator("Simulating main()'s argv");

    printf("  main(int argc, char *argv[]) is really:\n");
    printf("  main(int argc, char **argv)\n\n");

    /* Build our own argv-like structure */
    char prog[]  = "./my_program";
    char arg1[]  = "--verbose";
    char arg2[]  = "input.txt";
    char arg3[]  = "output.txt";

    char *my_argv[] = { prog, arg1, arg2, arg3, NULL };
    int my_argc = 4;

    printf("  Simulated command line:\n");
    printf("  $ %s %s %s %s\n\n", my_argv[0], my_argv[1],
           my_argv[2], my_argv[3]);

    print_args(my_argc, my_argv);

    printf("\n  Memory structure of argv:\n");
    printf("    argv (char**)\n");
    printf("      |\n");
    printf("      v\n");
    printf("    +----------+----------+----------+----------+------+\n");
    printf("    | argv[0]  | argv[1]  | argv[2]  | argv[3]  | NULL |\n");
    printf("    | char*    | char*    | char*    | char*    |      |\n");
    printf("    +----+-----+----+-----+----+-----+----+-----+------+\n");
    printf("         |          |          |          |\n");
    printf("         v          v          v          v\n");
    printf("    \"./my_prog\" \"--verbose\" \"input.txt\" \"output.txt\"\n");
}

/* ---------- Demo 5: triple pointer (rarely used, but illustrative) ------ */

static void demo_triple_pointer(void)
{
    print_separator("Triple Pointer (int***)");

    int x = 42;
    int *p = &x;
    int **pp = &p;
    int ***ppp = &pp;

    printf("  x   = %d\n", x);
    printf("  *p  = %d\n", *p);
    printf("  **pp  = %d\n", **pp);
    printf("  ***ppp = %d\n", ***ppp);

    printf("\n  Chain: ppp -> pp -> p -> x\n");
    printf("  Addresses:\n");
    printf("    &x   = %p\n", (void *)&x);
    printf("    &p   = %p  (p holds %p)\n",  (void *)&p,  (void *)p);
    printf("    &pp  = %p  (pp holds %p)\n", (void *)&pp, (void *)pp);
    printf("    &ppp = %p  (ppp holds %p)\n", (void *)&ppp, (void *)ppp);

    printf("\n  Practical use case:\n");
    printf("  A function that creates a dynamic 2D array (int**) and\n");
    printf("  returns it through a parameter needs int*** to modify\n");
    printf("  the caller's int** variable.\n");
    printf("  e.g.: int create_matrix(int ***out_matrix, int r, int c)\n");

    /* Modify x through triple pointer */
    ***ppp = 999;
    printf("\n  After ***ppp = 999: x = %d\n", x);
}

/* ---------- main ---------- */

int main(void)
{
    printf("=== Multi-Level Pointer Demonstrations ===\n");
    printf("System: sizeof(int)=%zu, sizeof(int*)=%zu, "
           "sizeof(int**)=%zu\n",
           sizeof(int), sizeof(int *), sizeof(int **));

    demo_basic_pp();
    demo_modify_caller_pointer();
    demo_dynamic_2d_array();
    demo_argv_simulation();
    demo_triple_pointer();

    printf("\n=== All demos completed ===\n");
    return 0;
}
