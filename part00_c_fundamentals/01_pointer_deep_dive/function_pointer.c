/*
 * function_pointer.c - Demonstrate function pointers in C
 *
 * Shows:
 *   - Function pointer declaration and assignment
 *   - Calling functions through pointers
 *   - Callback pattern: generic sort with custom comparators
 *   - Array of function pointers (dispatch table)
 *   - typedef for cleaner function pointer syntax
 *   - Function pointers and state machines
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o function_pointer function_pointer.c
 * Usage:   ./function_pointer
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ---------- helpers ---------- */

static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

static void print_int_array(const int *arr, size_t n, const char *label)
{
    printf("  %s: [", label);
    for (size_t i = 0; i < n; i++) {
        printf("%d%s", arr[i], (i < n - 1) ? ", " : "");
    }
    printf("]\n");
}

/* ---------- Demo 1: basic function pointer ---------- */

static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
static int mul(int a, int b) { return a * b; }

static void demo_basic_function_pointer(void)
{
    print_separator("Basic Function Pointer");

    /* Declaration: int (*fp)(int, int)
     *   - fp is a pointer to a function
     *   - that takes two ints and returns an int
     *
     * Compare with:
     *   int *fp(int, int)  -- this declares a function returning int*!
     */
    int (*fp)(int, int);

    fp = add;       /* function name decays to pointer (like arrays) */
    printf("fp = add;\n");
    printf("  fp(3, 4) = %d\n", fp(3, 4));
    printf("  (*fp)(3, 4) = %d  (explicit dereference, also valid)\n",
           (*fp)(3, 4));

    fp = &sub;      /* explicit & is optional but allowed */
    printf("\nfp = &sub;\n");
    printf("  fp(10, 3) = %d\n", fp(10, 3));

    fp = mul;
    printf("\nfp = mul;\n");
    printf("  fp(5, 6) = %d\n", fp(5, 6));

    /* Show that function names ARE addresses */
    printf("\nFunction addresses:\n");
    printf("  add = %p\n", (void *)(uintptr_t)add);
    printf("  sub = %p\n", (void *)(uintptr_t)sub);
    printf("  mul = %p\n", (void *)(uintptr_t)mul);
    printf("  (these point into the .text segment)\n");
}

/* ---------- Demo 2: callback pattern - generic sort ---------- */

/* Comparator type: returns negative if a<b, 0 if a==b, positive if a>b */
typedef int (*comparator_fn)(const void *, const void *);

/* Simple bubble sort that accepts a comparator callback */
static void bubble_sort(void *base, size_t n, size_t elem_size,
                        comparator_fn cmp)
{
    char *arr = (char *)base;
    char *tmp = malloc(elem_size);
    if (tmp == NULL) {
        perror("malloc");
        return;
    }

    for (size_t i = 0; i < n - 1; i++) {
        for (size_t j = 0; j < n - 1 - i; j++) {
            char *left  = arr + j * elem_size;
            char *right = arr + (j + 1) * elem_size;
            if (cmp(left, right) > 0) {
                memcpy(tmp, left, elem_size);
                memcpy(left, right, elem_size);
                memcpy(right, tmp, elem_size);
            }
        }
    }
    free(tmp);
}

static int cmp_int_ascending(const void *a, const void *b)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    return (ia > ib) - (ia < ib);  /* safe: no overflow */
}

static int cmp_int_descending(const void *a, const void *b)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    return (ib > ia) - (ib < ia);
}

static int cmp_str_ascending(const void *a, const void *b)
{
    /* a and b are pointers to (char*), i.e., char** */
    const char *sa = *(const char **)a;
    const char *sb = *(const char **)b;
    return strcmp(sa, sb);
}

static void demo_callback_sort(void)
{
    print_separator("Callback Pattern: Generic Sort");

    /* Sort integers ascending */
    int nums[] = {42, 17, 93, 5, 68, 31};
    size_t n = sizeof(nums) / sizeof(nums[0]);

    print_int_array(nums, n, "Original");

    bubble_sort(nums, n, sizeof(int), cmp_int_ascending);
    print_int_array(nums, n, "Ascending");

    bubble_sort(nums, n, sizeof(int), cmp_int_descending);
    print_int_array(nums, n, "Descending");

    /* Sort strings using the same function */
    const char *words[] = {"banana", "apple", "cherry", "date", "elderberry"};
    size_t nw = sizeof(words) / sizeof(words[0]);

    printf("\n  Original strings: ");
    for (size_t i = 0; i < nw; i++) printf("%s ", words[i]);
    printf("\n");

    bubble_sort(words, nw, sizeof(char *), cmp_str_ascending);

    printf("  Sorted strings:   ");
    for (size_t i = 0; i < nw; i++) printf("%s ", words[i]);
    printf("\n");

    printf("\n  The SAME sort function handles both int[] and char*[]\n");
    printf("  because behavior is parameterized via function pointer.\n");
}

/* ---------- Demo 3: function pointer array (dispatch table) ---------- */

static double calc_add(double a, double b) { return a + b; }
static double calc_sub(double a, double b) { return a - b; }
static double calc_mul(double a, double b) { return a * b; }
static double calc_div(double a, double b)
{
    if (b == 0.0) {
        fprintf(stderr, "  Error: division by zero\n");
        return 0.0;
    }
    return a / b;
}

static void demo_dispatch_table(void)
{
    print_separator("Function Pointer Array (Dispatch Table)");

    /* Array of function pointers */
    typedef double (*calc_fn)(double, double);

    calc_fn operations[] = { calc_add, calc_sub, calc_mul, calc_div };
    const char *names[]  = { "add",    "sub",    "mul",    "div"   };
    size_t n_ops = sizeof(operations) / sizeof(operations[0]);

    double a = 10.0, b = 3.0;
    printf("  Operands: a = %.1f, b = %.1f\n\n", a, b);

    for (size_t i = 0; i < n_ops; i++) {
        double result = operations[i](a, b);
        printf("  operations[%zu] (%s): %.4f\n", i, names[i], result);
    }

    printf("\n  This replaces a switch-case with O(1) dispatch.\n");
    printf("  Common in: interpreters, protocol handlers, state machines.\n");

    /* Demonstrate using index to select operation */
    printf("\n  Simulating user selecting operation #2 (mul):\n");
    size_t choice = 2;
    printf("  operations[%zu](%.1f, %.1f) = %.1f\n",
           choice, a, b, operations[choice](a, b));
}

/* ---------- Demo 4: typedef for cleaner syntax ---------- */

/* Without typedef: painful to read */
static void demo_typedef(void)
{
    print_separator("typedef for Function Pointers");

    printf("Without typedef:\n");
    printf("  int (*fp)(int, int) = add;           // declaration\n");
    printf("  void sort(void*, size_t, size_t,\n");
    printf("            int(*)(const void*, const void*));  // param\n");
    printf("\n");

    printf("With typedef:\n");
    printf("  typedef int (*binary_op)(int, int);   // define the type\n");
    printf("  binary_op fp = add;                   // clean declaration\n");
    printf("  typedef int (*cmp_fn)(const void*, const void*);\n");
    printf("  void sort(void*, size_t, size_t, cmp_fn);  // clean param\n");

    /* Actual usage */
    typedef int (*binary_op)(int, int);

    binary_op ops[] = { add, sub, mul };
    const char *syms[] = { "+", "-", "*" };

    printf("\n  Example usage:\n");
    for (int i = 0; i < 3; i++) {
        printf("    7 %s 3 = %d\n", syms[i], ops[i](7, 3));
    }
}

/* ---------- Demo 5: function pointer as return value ---------- */

typedef int (*math_op)(int, int);

static math_op get_operation(char op)
{
    switch (op) {
    case '+': return add;
    case '-': return sub;
    case '*': return mul;
    default:
        fprintf(stderr, "  Unknown operator '%c'\n", op);
        return NULL;
    }
}

static void demo_returning_function_pointer(void)
{
    print_separator("Returning Function Pointer from Function");

    char operators[] = {'+', '-', '*', '?'};

    for (size_t i = 0; i < sizeof(operators); i++) {
        char op = operators[i];
        math_op fn = get_operation(op);
        if (fn != NULL) {
            printf("  get_operation('%c')(10, 4) = %d\n", op, fn(10, 4));
        } else {
            printf("  get_operation('%c') returned NULL\n", op);
        }
    }

    printf("\n  Without typedef, the signature would be:\n");
    printf("  int (*get_operation(char))(int, int)\n");
    printf("  ^^^                       ^^^^^^^^^\n");
    printf("  return type               return type's params\n");
    printf("       ^^^^^^^^^^^^^^^^^^^^^\n");
    printf("       function name + params\n");
    printf("  ...which is why typedef exists!\n");
}

/* ---------- Demo 6: simple state machine with function pointers --------- */

/*
 * A state function takes an input and returns the next state function.
 * Since C doesn't allow a typedef to refer to itself, we use a struct
 * wrapper or a void-pointer-based approach. Here we use a simple
 * approach: state functions are stored as generic function pointers
 * and cast when called.
 */
typedef void (*generic_fn)(void);
typedef generic_fn (*state_fn)(int input);

static generic_fn state_idle(int input);
static generic_fn state_running(int input);
static generic_fn state_done(int input);

static generic_fn state_idle(int input)
{
    printf("  [IDLE]    input=%d -> ", input);
    if (input > 0) {
        printf("transitioning to RUNNING\n");
        return (generic_fn)state_running;
    } else {
        printf("staying in IDLE\n");
        return (generic_fn)state_idle;
    }
}

static generic_fn state_running(int input)
{
    printf("  [RUNNING] input=%d -> ", input);
    if (input == 0) {
        printf("transitioning to DONE\n");
        return (generic_fn)state_done;
    } else {
        printf("staying in RUNNING\n");
        return (generic_fn)state_running;
    }
}

static generic_fn state_done(int input)
{
    printf("  [DONE]    input=%d -> ", input);
    printf("staying in DONE (terminal state)\n");
    return (generic_fn)state_done;
}

static void demo_state_machine(void)
{
    print_separator("State Machine with Function Pointers");

    int inputs[] = {0, 1, 5, 3, 0, 1};
    size_t n = sizeof(inputs) / sizeof(inputs[0]);

    state_fn current_state = state_idle;

    printf("  Processing %zu inputs through state machine:\n\n", n);
    for (size_t i = 0; i < n; i++) {
        generic_fn next = current_state(inputs[i]);
        current_state = (state_fn)next;
    }

    printf("\n  Each state is a function. Transitions are return values.\n");
    printf("  No switch/case needed -- the function pointer IS the state.\n");
}

/* ---------- main ---------- */

int main(void)
{
    printf("=== Function Pointer Demonstrations ===\n");

    demo_basic_function_pointer();
    demo_callback_sort();
    demo_dispatch_table();
    demo_typedef();
    demo_returning_function_pointer();
    demo_state_machine();

    printf("\n=== All demos completed ===\n");
    return 0;
}
