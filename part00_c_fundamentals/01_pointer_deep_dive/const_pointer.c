/*
 * const_pointer.c - Demonstrate const and pointer combinations
 *
 * Shows:
 *   - const int *p        (pointer to const int: data is read-only)
 *   - int * const p       (const pointer to int: pointer is immutable)
 *   - const int * const p (both are immutable)
 *   - The "clockwise/spiral" rule for reading declarations
 *   - Practical use in function signatures (const-correctness)
 *   - What the compiler catches vs what it doesn't
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o const_pointer const_pointer.c
 * Usage:   ./const_pointer
 */

#include <stdio.h>
#include <string.h>

/* ---------- helpers ---------- */

static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/* ---------- Demo 1: pointer to const ---------- */

static void demo_pointer_to_const(void)
{
    print_separator("const int *p  (Pointer to Const)");

    int x = 10;
    int y = 20;

    const int *p = &x;   /* also written: int const *p = &x; */

    printf("  Declaration: const int *p = &x;\n");
    printf("  Read as: 'p is a pointer to a const int'\n\n");

    printf("  *p = %d  (reading through p is OK)\n", *p);

    /* What we CAN do: change where p points */
    p = &y;
    printf("  After p = &y:  *p = %d  (reassigning p is OK)\n", *p);

    /* What we CANNOT do: modify the value through p */
    /* *p = 30;  -- COMPILE ERROR: assignment of read-only location '*p' */
    printf("\n  *p = 30;  --> COMPILE ERROR: cannot modify data through p\n");
    printf("  p = &y;   --> OK: the pointer itself is not const\n");

    /* But the original variable CAN still be modified directly */
    x = 99;
    p = &x;
    printf("\n  x = 99;   --> OK: x itself is NOT const\n");
    printf("  *p = %d    (p sees the updated value)\n", *p);

    printf("\n  Key insight: 'const int *p' promises that THIS POINTER\n");
    printf("  won't modify the data. The data itself may not be const.\n");
}

/* ---------- Demo 2: const pointer ---------- */

static void demo_const_pointer(void)
{
    print_separator("int * const p  (Const Pointer)");

    int x = 10;
    int y = 20;

    int * const p = &x;  /* p is LOCKED to &x forever */

    printf("  Declaration: int * const p = &x;\n");
    printf("  Read as: 'p is a const pointer to an int'\n\n");

    printf("  *p = %d  (reading through p is OK)\n", *p);

    /* What we CAN do: modify the value through p */
    *p = 42;
    printf("  After *p = 42:  x = %d  (modifying data is OK)\n", x);

    /* What we CANNOT do: change where p points */
    /* p = &y;  -- COMPILE ERROR: assignment of read-only variable 'p' */
    printf("\n  p = &y;   --> COMPILE ERROR: p is const, cannot reassign\n");
    printf("  *p = 42;  --> OK: the data is not const\n");

    (void)y;  /* suppress unused warning */

    printf("\n  Analogy: like a C++ reference -- always refers to the same\n");
    printf("  object, but you can modify that object's value.\n");
}

/* ---------- Demo 3: const pointer to const ---------- */

static void demo_const_pointer_to_const(void)
{
    print_separator("const int * const p  (Const Pointer to Const)");

    int x = 10;

    const int * const p = &x;

    printf("  Declaration: const int * const p = &x;\n");
    printf("  Read as: 'p is a const pointer to a const int'\n\n");

    printf("  *p = %d  (reading is the ONLY thing we can do)\n", *p);

    /* NEITHER is allowed: */
    /* *p = 20;  -- COMPILE ERROR: cannot modify data */
    /* p = &y;   -- COMPILE ERROR: cannot reassign pointer */

    printf("\n  *p = 20;  --> COMPILE ERROR: data is const\n");
    printf("  p = &y;   --> COMPILE ERROR: pointer is const\n");
    printf("\n  This is the most restrictive form.\n");
    printf("  Useful for: read-only lookup tables, string literals, etc.\n");
}

/* ---------- Demo 4: summary comparison ---------- */

static void demo_comparison_table(void)
{
    print_separator("Side-by-Side Comparison");

    printf("  +-----------------------+-----------+-----------+\n");
    printf("  | Declaration           | Change *p | Change p  |\n");
    printf("  +-----------------------+-----------+-----------+\n");
    printf("  | int *p                |    YES    |    YES    |\n");
    printf("  | const int *p          |    NO     |    YES    |\n");
    printf("  | int * const p         |    YES    |    NO     |\n");
    printf("  | const int * const p   |    NO     |    NO     |\n");
    printf("  +-----------------------+-----------+-----------+\n");

    printf("\n  Reading rule: const binds to whatever is to its LEFT.\n");
    printf("  If nothing is to its left, it binds to the RIGHT.\n\n");

    printf("  const int *p\n");
    printf("  ^^^^^          const is leftmost -> binds to int\n");
    printf("                 -> the int data is const\n\n");

    printf("  int * const p\n");
    printf("        ^^^^^    const is after * -> binds to *\n");
    printf("                 -> the pointer itself is const\n\n");

    printf("  int const *p\n");
    printf("      ^^^^^      const binds left to int -> SAME as 'const int *p'\n");
}

/* ---------- Demo 5: practical const correctness in APIs ---------- */

/* This function promises not to modify the string */
static size_t my_strlen(const char *s)
{
    const char *start = s;
    while (*s != '\0') {
        s++;  /* OK: s is not const, only *s is */
    }
    return (size_t)(s - start);
}

/* This function promises not to modify src, but will modify dst */
static char *my_strcpy(char *dst, const char *src)
{
    char *ret = dst;
    while ((*dst++ = *src++) != '\0') {
        /* copy each character */
    }
    return ret;
}

/* This function takes a read-only array */
static int find_max(const int *arr, size_t n)
{
    /* arr[i] = 0;  -- would be a COMPILE ERROR, enforcing read-only */
    int max = arr[0];
    for (size_t i = 1; i < n; i++) {
        if (arr[i] > max) {
            max = arr[i];
        }
    }
    return max;
}

static void demo_const_correctness_api(void)
{
    print_separator("Practical const-Correctness in APIs");

    /* strlen: does not modify the string */
    const char *msg = "Hello, const world!";
    printf("  my_strlen(\"%s\") = %zu\n", msg, my_strlen(msg));

    /* strcpy: src is const, dst is not */
    char buf[64];
    my_strcpy(buf, msg);
    printf("  my_strcpy(buf, msg): buf = \"%s\"\n", buf);

    /* find_max: array is const */
    int data[] = {34, 78, 12, 56, 91, 23};
    size_t n = sizeof(data) / sizeof(data[0]);
    printf("  find_max({34,78,12,56,91,23}) = %d\n", find_max(data, n));

    printf("\n  Benefits of const in function signatures:\n");
    printf("  1. Documents intent: caller knows data won't be modified\n");
    printf("  2. Compiler enforces: catches accidental modification\n");
    printf("  3. Accepts more types: const char* accepts both:\n");
    printf("     - char[] (mutable arrays)\n");
    printf("     - string literals (immutable, stored in .rodata)\n");
    printf("  4. Optimization: compiler may place const data in ROM\n");
}

/* ---------- Demo 6: const with arrays ---------- */

static void demo_const_with_arrays(void)
{
    print_separator("const with Arrays and Strings");

    /* Array of const pointers to const char (immutable lookup table) */
    const char * const days[] = {
        "Monday", "Tuesday", "Wednesday", "Thursday",
        "Friday", "Saturday", "Sunday"
    };

    printf("  const char * const days[] = { ... };\n\n");
    printf("  days[i] is const char*  -> cannot modify the strings\n");
    printf("  days is a const array   -> cannot change which strings\n\n");

    for (size_t i = 0; i < 7; i++) {
        printf("  days[%zu] = \"%s\" (at %p)\n",
               i, days[i], (void *)days[i]);
    }

    /* What's NOT allowed: */
    /* days[0] = "Lundi";       -- ERROR: array element is const pointer */
    /* days[0][0] = 'X';        -- ERROR: pointed-to data is const */
    printf("\n  days[0] = \"Lundi\";   --> ERROR: const pointer\n");
    printf("  days[0][0] = 'X';    --> ERROR: const data\n");

    /* const int array */
    const int primes[] = {2, 3, 5, 7, 11, 13};
    printf("\n  const int primes[] = {2,3,5,7,11,13};\n");
    printf("  primes[0] = 1;  --> COMPILE ERROR\n");
    printf("  primes[2] = %d  (reading is fine)\n", primes[2]);
}

/* ---------- Demo 7: common const pitfalls ---------- */

static void demo_const_pitfalls(void)
{
    print_separator("const Pitfalls and Edge Cases");

    /* Pitfall 1: casting away const */
    const int x = 42;
    int *sneaky = (int *)&x;   /* casting away const -- DANGEROUS */
    printf("  Pitfall 1: Casting away const\n");
    printf("    const int x = 42;\n");
    printf("    int *sneaky = (int *)&x;  // compiles, but...\n");
    printf("    *sneaky = 100;            // UNDEFINED BEHAVIOR!\n");
    printf("    (Compiler may have placed x in read-only memory)\n");
    printf("    x = %d, *sneaky = %d\n", x, *sneaky);
    printf("    (Result is unpredictable due to optimization)\n\n");

    /* Pitfall 2: const doesn't make the object truly immutable */
    int val = 10;
    const int *cp = &val;
    printf("  Pitfall 2: const pointer doesn't make data immutable\n");
    printf("    int val = 10; const int *cp = &val;\n");
    printf("    *cp is read-only, but val can still be changed directly:\n");
    val = 20;
    printf("    After val = 20: *cp = %d\n", *cp);
    printf("    'const' is a promise by THIS pointer, not the data.\n\n");

    /* Pitfall 3: pointer compatibility */
    printf("  Pitfall 3: Implicit conversion rules\n");
    int *mutable_p = &val;
    const int *const_p = mutable_p;  /* OK: adding const is safe */
    printf("    int* -> const int*  :  OK (adding const, safe)\n");
    /* const int *cp2 = &val; int *mp2 = cp2; -- WARNING/ERROR */
    printf("    const int* -> int*  :  WARNING (removing const, dangerous)\n");

    (void)const_p;  /* suppress unused */

    printf("\n  Rule of thumb: you can always ADD const, never REMOVE it\n");
    printf("  (without an explicit cast).\n");
}

/* ---------- main ---------- */

int main(void)
{
    printf("=== const and Pointer Demonstrations ===\n");

    demo_pointer_to_const();
    demo_const_pointer();
    demo_const_pointer_to_const();
    demo_comparison_table();
    demo_const_correctness_api();
    demo_const_with_arrays();
    demo_const_pitfalls();

    printf("\n=== All demos completed ===\n");
    return 0;
}
