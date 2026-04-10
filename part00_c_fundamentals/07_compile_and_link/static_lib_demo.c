/*
 * static_lib_demo.c - Static variables and their effect on linking
 *
 * Demonstrates:
 *   - File-scope static variables (local to this translation unit)
 *   - Global variables (visible across translation units)
 *   - How 'static' limits symbol visibility to LOCAL in the symbol table
 *   - Function-scope static variables (persistent across calls)
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o static_lib_demo static_lib_demo.c
 *
 * Examine symbols:
 *   nm static_lib_demo | grep -E 'global_counter|secret_state|call_counter'
 *
 * Expected nm output:
 *   D global_counter     (D = data, global symbol - visible to linker)
 *   d secret_state       (d = data, local symbol - NOT visible to linker)
 *   b call_counter.xxxx  (b = bss, local - function-scope static)
 */

#include <stdio.h>
#include <stdlib.h>

/* ========================================================================
 * Global variable: visible to ALL translation units (external linkage).
 *
 * In nm output: D global_counter  (uppercase D = global data)
 * Another .c file can access this via: extern int global_counter;
 * ======================================================================== */
int global_counter = 100;

/* ========================================================================
 * File-scope static variable: visible ONLY in this file (internal linkage).
 *
 * In nm output: d secret_state  (lowercase d = local data)
 * Another .c file CANNOT access this, even with extern.
 * ======================================================================== */
static int secret_state = 42;

/* ========================================================================
 * File-scope static variable (uninitialized -> goes to .bss).
 *
 * In nm output: b file_bss_var  (lowercase b = local bss)
 * ======================================================================== */
static int file_bss_var;

/* ========================================================================
 * File-scope static function: visible ONLY in this file.
 *
 * In nm output: t helper_function  (lowercase t = local text)
 * ======================================================================== */
static int helper_function(int x)
{
    return x * 2 + secret_state;
}

/* ========================================================================
 * Global function: visible to all translation units.
 *
 * In nm output: T public_function  (uppercase T = global text)
 * ======================================================================== */
void public_function(void)
{
    printf("  public_function called, global_counter = %d\n", global_counter);
}

/* ========================================================================
 * Demonstrates function-scope static variable.
 *
 * The variable 'call_count' persists across calls but is only accessible
 * within this function. In the symbol table, it appears as a local symbol
 * (mangled name like call_count.1234).
 * ======================================================================== */
int count_calls(void)
{
    static int call_count = 0;  /* initialized once, persists across calls */
    call_count++;
    return call_count;
}

/* ========================================================================
 * main
 * ======================================================================== */
int main(void)
{
    printf("=== static_lib_demo: Symbol Visibility ===\n\n");

    /* --- Global variable --- */
    printf("[1] Global variable (external linkage, symbol type: D)\n");
    printf("  global_counter = %d (accessible from other .c files)\n\n",
           global_counter);

    /* --- File-scope static variable --- */
    printf("[2] File-scope static variable (internal linkage, symbol type: d)\n");
    printf("  secret_state = %d (NOT accessible from other .c files)\n",
           secret_state);
    printf("  file_bss_var = %d (uninitialized static -> .bss, symbol type: b)\n\n",
           file_bss_var);

    /* --- Static function --- */
    printf("[3] Static function (internal linkage, symbol type: t)\n");
    printf("  helper_function(10) = %d (only callable in this file)\n\n",
           helper_function(10));

    /* --- Global function --- */
    printf("[4] Global function (external linkage, symbol type: T)\n");
    public_function();
    printf("\n");

    /* --- Function-scope static variable --- */
    printf("[5] Function-scope static variable (persists across calls)\n");
    for (int i = 0; i < 5; i++) {
        printf("  count_calls() = %d\n", count_calls());
    }
    printf("\n");

    /* --- Summary --- */
    printf("[Summary] Symbol visibility rules:\n");
    printf("  +---------------------+----------+------------+---------------+\n");
    printf("  | Declaration         | Linkage  | nm symbol  | Visible to    |\n");
    printf("  +---------------------+----------+------------+---------------+\n");
    printf("  | int var;    (global) | External | D (data)   | All .c files  |\n");
    printf("  | static int var;     | Internal | d (data)   | This file only|\n");
    printf("  | void func() {}      | External | T (text)   | All .c files  |\n");
    printf("  | static void func()  | Internal | t (text)   | This file only|\n");
    printf("  | { static int x; }  | None     | d/b (local)| Function only |\n");
    printf("  +---------------------+----------+------------+---------------+\n\n");

    printf("--- Explore with these commands ---\n");
    printf("  nm static_lib_demo | grep -E 'global_counter|secret_state|helper|public|count'\n");
    printf("  nm -g static_lib_demo   # only global symbols\n");
    printf("  readelf -s static_lib_demo | head -40\n");

    return EXIT_SUCCESS;
}
