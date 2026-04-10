/*
 * pointer_and_array.c - Demonstrate the relationship between pointers and arrays
 *
 * Shows:
 *   - Array name as a pointer to the first element (decay)
 *   - Indexing vs pointer arithmetic equivalence: a[i] == *(a+i)
 *   - sizeof differences: array vs pointer
 *   - Array decay when passed to functions
 *   - &arr vs &arr[0]: same value, different types
 *   - Multi-dimensional array memory layout
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o pointer_and_array pointer_and_array.c
 * Usage:   ./pointer_and_array
 */

#include <stdio.h>
#include <stddef.h>

/* ---------- helpers ---------- */

static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/* ---------- demo functions ---------- */

/*
 * Demo 1: Array name decays to pointer in most expressions,
 *         but sizeof and & are the exceptions.
 */
static void demo_decay_and_sizeof(void)
{
    print_separator("Array Decay and sizeof");

    int arr[5] = {10, 20, 30, 40, 50};
    int *p = arr;   /* decay: arr -> &arr[0] */

    printf("arr   (address) = %p\n", (void *)arr);
    printf("&arr  (address) = %p\n", (void *)&arr);
    printf("&arr[0]         = %p\n", (void *)&arr[0]);
    printf("p               = %p\n", (void *)p);
    printf("\n");

    printf("All four addresses above are numerically equal,\n");
    printf("but their TYPES differ:\n");
    printf("  arr    decays to  int*         (pointer to int)\n");
    printf("  &arr   has type   int(*)[5]    (pointer to array of 5 ints)\n");
    printf("  &arr[0] has type  int*         (pointer to int)\n");
    printf("  p      has type   int*         (pointer to int)\n");
    printf("\n");

    printf("sizeof(arr) = %zu  (entire array: 5 * %zu = %zu bytes)\n",
           sizeof(arr), sizeof(int), 5 * sizeof(int));
    printf("sizeof(p)   = %zu  (just a pointer, always %zu on this system)\n",
           sizeof(p), sizeof(void *));
    printf("\n");

    /* Demonstrate the type difference: &arr + 1 skips entire array */
    printf("Proof that &arr has type int(*)[5]:\n");
    printf("  &arr       = %p\n", (void *)&arr);
    printf("  &arr + 1   = %p  (skips %zu bytes = entire array!)\n",
           (void *)(&arr + 1), sizeof(arr));
    printf("  arr + 1    = %p  (skips %zu bytes = one int)\n",
           (void *)(arr + 1), sizeof(int));
}

/*
 * Demo 2: Equivalence of indexing and pointer arithmetic.
 *         a[i] is syntactic sugar for *(a + i).
 */
static void demo_indexing_equivalence(void)
{
    print_separator("Indexing vs Pointer Arithmetic");

    int arr[] = {100, 200, 300, 400, 500};
    size_t len = sizeof(arr) / sizeof(arr[0]);

    printf("Four equivalent ways to access arr[i]:\n\n");
    printf("  i   arr[i]   *(arr+i)   *(i+arr)   i[arr]\n");
    printf("  --  ------   --------   --------   ------\n");

    for (size_t i = 0; i < len; i++) {
        /* i[arr] works because a[b] == *(a+b) == *(b+a) == b[a] */
        printf("  %zu   %-8d %-10d %-10d %d\n",
               i, arr[i], *(arr + i), *(i + arr), i[arr]);
    }

    printf("\nExplanation:\n");
    printf("  arr[i]   =>  *(arr + i)   // by definition\n");
    printf("  i[arr]   =>  *(i + arr)   // addition is commutative!\n");
    printf("  So arr[i] == i[arr]. This is legal (but please don't write i[arr]!)\n");
}

/*
 * Demo 3: When arrays are passed to functions, they decay to pointers.
 *         sizeof info is lost.
 */
static void print_array_info(int arr[], size_t n)
{
    /* Despite the declaration 'int arr[]', arr is actually int* here */
    printf("  Inside function:\n");
    printf("    sizeof(arr) = %zu  (pointer size, NOT array size!)\n",
           sizeof(arr));
    printf("    That's why we need a separate 'n' parameter: n = %zu\n", n);
    printf("    Contents: ");
    for (size_t i = 0; i < n; i++) {
        printf("%d ", arr[i]);
    }
    printf("\n");
}

/* These three function signatures are IDENTICAL after decay: */
static void func_style1(int arr[10])  { (void)arr; }
static void func_style2(int arr[])    { (void)arr; }
static void func_style3(int *arr)     { (void)arr; }

static void demo_function_parameter_decay(void)
{
    print_separator("Array Decay in Function Parameters");

    int arr[5] = {1, 2, 3, 4, 5};
    size_t len = sizeof(arr) / sizeof(arr[0]);

    printf("  In main:\n");
    printf("    sizeof(arr) = %zu  (full array size)\n", sizeof(arr));
    printf("    Number of elements: %zu\n\n", len);

    print_array_info(arr, len);

    printf("\n  These three function declarations are IDENTICAL:\n");
    printf("    void func(int arr[10])  // the '10' is ignored!\n");
    printf("    void func(int arr[])    // same as above\n");
    printf("    void func(int *arr)     // the truth: it's just a pointer\n");

    /* Suppress unused warnings */
    func_style1(arr);
    func_style2(arr);
    func_style3(arr);
}

/*
 * Demo 4: Modifying an array through a pointer.
 *         The pointer and array name refer to the same memory.
 */
static void double_values(int *data, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        *(data + i) *= 2;   /* pointer arithmetic style */
    }
}

static void demo_modify_through_pointer(void)
{
    print_separator("Modifying Array Through Pointer");

    int arr[] = {1, 2, 3, 4, 5};
    size_t len = sizeof(arr) / sizeof(arr[0]);

    printf("Before: ");
    for (size_t i = 0; i < len; i++) printf("%d ", arr[i]);
    printf("\n");

    double_values(arr, len);  /* arr decays to int* */

    printf("After double_values(): ");
    for (size_t i = 0; i < len; i++) printf("%d ", arr[i]);
    printf("\n");

    printf("\nThe function received a COPY of the pointer (value semantics),\n");
    printf("but it points to the SAME array memory, so modifications persist.\n");
}

/*
 * Demo 5: 2D array layout in memory -- contiguous rows.
 *         Show pointer arithmetic through a 2D array.
 */
static void demo_2d_array_layout(void)
{
    print_separator("2D Array Memory Layout");

    int matrix[3][4] = {
        {  1,  2,  3,  4 },
        {  5,  6,  7,  8 },
        {  9, 10, 11, 12 }
    };

    printf("matrix is int[3][4], total size = %zu bytes\n", sizeof(matrix));
    printf("Each row is int[4], row size = %zu bytes\n\n", sizeof(matrix[0]));

    printf("Memory layout (row-major, contiguous):\n");
    printf("  Address        Row  Col  Value\n");
    printf("  -------------- ---  ---  -----\n");

    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) {
            printf("  %p  [%d]  [%d]  %d\n",
                   (void *)&matrix[r][c], r, c, matrix[r][c]);
        }
    }

    /* Accessing 2D array as 1D via pointer */
    printf("\nAccessing as flat 1D array via int* pointer:\n");
    int *flat = &matrix[0][0];   /* or: (int *)matrix */
    for (int i = 0; i < 12; i++) {
        printf("  flat[%2d] = %2d", i, flat[i]);
        if (i % 4 == 3) printf("    <-- end of row %d", i / 4);
        printf("\n");
    }

    printf("\nType analysis:\n");
    printf("  matrix      decays to int(*)[4]   (pointer to array of 4 ints)\n");
    printf("  matrix[0]   decays to int*        (pointer to first int in row 0)\n");
    printf("  &matrix     has type int(*)[3][4]  (pointer to entire 3x4 array)\n");
    printf("  &matrix[0]  has type int(*)[4]    (pointer to a row)\n");
}

/*
 * Demo 6: String literals and char arrays.
 */
static void demo_string_pointer_vs_array(void)
{
    print_separator("String: char* vs char[]");

    const char *s1 = "hello";   /* s1 points to .rodata */
    char s2[] = "hello";        /* s2 is a stack array, copy of "hello" */

    printf("const char *s1 = \"hello\";\n");
    printf("  s1 (pointer value) = %p\n", (void *)s1);
    printf("  sizeof(s1) = %zu (pointer size)\n", sizeof(s1));
    printf("  s1 points to read-only memory (.rodata)\n\n");

    printf("char s2[] = \"hello\";\n");
    printf("  s2 (array address)  = %p\n", (void *)s2);
    printf("  sizeof(s2) = %zu (array size, including '\\0')\n", sizeof(s2));
    printf("  s2 is on the stack and can be modified\n\n");

    /* Modify the array version */
    s2[0] = 'H';
    printf("After s2[0] = 'H': s2 = \"%s\"\n", s2);
    printf("s1[0] = 'H' would be UNDEFINED BEHAVIOR (modifying .rodata)!\n");
}

/* ---------- main ---------- */

int main(void)
{
    printf("=== Pointer and Array Relationship ===\n");
    printf("System: sizeof(int)=%zu, sizeof(void*)=%zu\n",
           sizeof(int), sizeof(void *));

    demo_decay_and_sizeof();
    demo_indexing_equivalence();
    demo_function_parameter_decay();
    demo_modify_through_pointer();
    demo_2d_array_layout();
    demo_string_pointer_vs_array();

    printf("\n=== All demos completed ===\n");
    return 0;
}
