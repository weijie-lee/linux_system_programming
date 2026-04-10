/*
 * memory_layout.c - Demonstrate Linux process virtual memory layout
 *
 * This program declares variables in each memory segment (text, data, bss,
 * heap, stack) and prints their addresses to visualize the process address
 * space layout. It also reads /proc/self/maps for verification.
 *
 * Compile: gcc -Wall -Wextra -std=c11 -O0 -g -o memory_layout memory_layout.c
 * Usage:   ./memory_layout
 *
 * Expected output shows addresses ordered (low to high):
 *   Text < rodata < Data < BSS < Heap < ... < Stack
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>

/* ============================================================
 * DATA segment (.data) - initialized global/static variables
 * ============================================================ */
int global_initialized = 42;
static int static_global_initialized = 100;
int global_initialized_array[4] = {1, 2, 3, 4};

/* ============================================================
 * BSS segment (.bss) - uninitialized global/static variables
 * These are guaranteed to be zero-initialized at program start.
 * They do NOT occupy space in the ELF file on disk.
 * ============================================================ */
int global_uninitialized;
static int static_global_uninitialized;
int global_zero_initialized = 0;  /* compiler may place in .bss */
char global_large_buffer[4096];   /* 4KB in .bss, 0 bytes on disk */

/* ============================================================
 * TEXT segment (.rodata) - string literals / const data
 * ============================================================ */
const char *string_literal = "I live in .rodata (read-only)";
const int const_global = 999;

/* ============================================================
 * TEXT segment (.text) - function code
 * ============================================================ */
void sample_function(void)
{
    /* This function exists so we can take its address */
    return;
}

/* Separator line for readability */
static void print_separator(const char *title)
{
    printf("\n");
    printf("═══════════════════════════════════════════════════════════\n");
    printf("  %s\n", title);
    printf("═══════════════════════════════════════════════════════════\n");
}

/* Print a single variable's segment info */
static void print_var(const char *segment, const char *name, const void *addr)
{
    printf("  %-8s  %-40s  %p\n", segment, name, addr);
}

/* Read and print /proc/self/maps with optional filtering */
static int print_proc_maps(int filter_self)
{
    FILE *fp = fopen("/proc/self/maps", "r");
    if (fp == NULL) {
        fprintf(stderr, "Error: fopen(/proc/self/maps): %s\n",
                strerror(errno));
        return -1;
    }

    char line[512];
    while (fgets(line, sizeof(line), fp) != NULL) {
        if (filter_self) {
            /* Only show lines related to our binary, heap, stack,
             * and vdso/vsyscall */
            if (strstr(line, "memory_layout") != NULL ||
                strstr(line, "[heap]")        != NULL ||
                strstr(line, "[stack]")       != NULL ||
                strstr(line, "[vvar]")        != NULL ||
                strstr(line, "[vdso]")        != NULL ||
                strstr(line, "[vsyscall]")    != NULL) {
                printf("  %s", line);
            }
        } else {
            printf("  %s", line);
        }
    }

    if (ferror(fp)) {
        fprintf(stderr, "Error: reading /proc/self/maps: %s\n",
                strerror(errno));
        fclose(fp);
        return -1;
    }

    fclose(fp);
    return 0;
}

int main(void)
{
    /* ============================================================
     * Stack variables - local to main()
     * ============================================================ */
    int stack_local = 10;
    int stack_array[16];
    char stack_buffer[256];
    const char *local_str_ptr = "another string literal";

    /* Avoid unused variable warnings */
    (void)stack_array;
    (void)stack_buffer;

    /* ============================================================
     * Heap variables - dynamically allocated
     * ============================================================ */
    int *heap_int = malloc(sizeof(int));
    if (heap_int == NULL) {
        perror("malloc(int)");
        return EXIT_FAILURE;
    }
    *heap_int = 77;

    char *heap_buffer = malloc(4096);
    if (heap_buffer == NULL) {
        perror("malloc(4096)");
        free(heap_int);
        return EXIT_FAILURE;
    }
    memset(heap_buffer, 'A', 4096);

    /* A larger allocation - may use mmap() instead of brk() */
    char *heap_large = malloc(256 * 1024);  /* 256 KB */
    if (heap_large == NULL) {
        perror("malloc(256KB)");
        free(heap_int);
        free(heap_buffer);
        return EXIT_FAILURE;
    }

    /* Static local variable - stored in .data or .bss, not on stack */
    static int static_local_init = 55;
    static int static_local_uninit;

    /* ============================================================
     * Print all addresses grouped by segment
     * ============================================================ */
    printf("╔═══════════════════════════════════════════════════════════╗\n");
    printf("║     Linux Process Memory Layout Demonstration            ║\n");
    printf("║     PID: %-6d                                          ║\n",
           (int)getpid());
    printf("╚═══════════════════════════════════════════════════════════╝\n");

    print_separator("TEXT Segment (.text + .rodata) — Code & Read-only Data");
    printf("  %-8s  %-40s  %-18s\n", "SEGMENT", "VARIABLE", "ADDRESS");
    printf("  ──────── ──────────────────────────────────────── "
           "──────────────────\n");
    print_var("[text]",   "main()",                 (const void *)(uintptr_t)main);
    print_var("[text]",   "sample_function()",      (const void *)(uintptr_t)sample_function);
    print_var("[text]",   "print_separator()",      (const void *)(uintptr_t)print_separator);
    print_var("[rodata]", "string_literal content",  (const void *)string_literal);
    print_var("[rodata]", "local_str_ptr content",   (const void *)local_str_ptr);
    print_var("[rodata]", "const_global",            (const void *)&const_global);

    print_separator("DATA Segment (.data) — Initialized Globals/Statics");
    printf("  %-8s  %-40s  %-18s\n", "SEGMENT", "VARIABLE", "ADDRESS");
    printf("  ──────── ──────────────────────────────────────── "
           "──────────────────\n");
    print_var("[data]", "global_initialized",            &global_initialized);
    print_var("[data]", "static_global_initialized",     &static_global_initialized);
    print_var("[data]", "global_initialized_array",      global_initialized_array);
    print_var("[data]", "static_local_init",             &static_local_init);

    print_separator("BSS Segment (.bss) — Uninitialized Globals/Statics");
    printf("  %-8s  %-40s  %-18s\n", "SEGMENT", "VARIABLE", "ADDRESS");
    printf("  ──────── ──────────────────────────────────────── "
           "──────────────────\n");
    print_var("[bss]", "global_uninitialized",           &global_uninitialized);
    print_var("[bss]", "static_global_uninitialized",    &static_global_uninitialized);
    print_var("[bss]", "global_zero_initialized",        &global_zero_initialized);
    print_var("[bss]", "global_large_buffer",            global_large_buffer);
    print_var("[bss]", "static_local_uninit",            &static_local_uninit);

    print_separator("HEAP — Dynamic Allocation (malloc/calloc/realloc)");
    printf("  %-8s  %-40s  %-18s\n", "SEGMENT", "VARIABLE", "ADDRESS");
    printf("  ──────── ──────────────────────────────────────── "
           "──────────────────\n");
    print_var("[heap]", "heap_int (4 bytes)",             heap_int);
    print_var("[heap]", "heap_buffer (4096 bytes)",       heap_buffer);
    print_var("[heap?]", "heap_large (256KB, may mmap)",  heap_large);

    print_separator("STACK — Local Variables (grows downward ↓)");
    printf("  %-8s  %-40s  %-18s\n", "SEGMENT", "VARIABLE", "ADDRESS");
    printf("  ──────── ──────────────────────────────────────── "
           "──────────────────\n");
    print_var("[stack]", "stack_local",                   &stack_local);
    print_var("[stack]", "stack_array",                   stack_array);
    print_var("[stack]", "stack_buffer",                  stack_buffer);
    print_var("[stack]", "local_str_ptr (ptr itself)",    &local_str_ptr);

    /* ============================================================
     * Summary: sorted address comparison
     * ============================================================ */
    print_separator("Address Summary (sorted low → high)");

    struct {
        const char *name;
        uintptr_t   addr;
    } entries[] = {
        {"main() [text]",                  (uintptr_t)main},
        {"sample_function() [text]",       (uintptr_t)sample_function},
        {"string_literal [rodata]",        (uintptr_t)string_literal},
        {"const_global [rodata]",          (uintptr_t)&const_global},
        {"global_initialized [data]",      (uintptr_t)&global_initialized},
        {"static_local_init [data]",       (uintptr_t)&static_local_init},
        {"global_uninitialized [bss]",     (uintptr_t)&global_uninitialized},
        {"global_large_buffer [bss]",      (uintptr_t)global_large_buffer},
        {"heap_int [heap]",                (uintptr_t)heap_int},
        {"heap_buffer [heap]",             (uintptr_t)heap_buffer},
        {"heap_large [heap/mmap]",         (uintptr_t)heap_large},
        {"stack_local [stack]",            (uintptr_t)&stack_local},
        {"stack_buffer [stack]",           (uintptr_t)stack_buffer},
    };
    size_t n = sizeof(entries) / sizeof(entries[0]);

    /* Simple insertion sort by address */
    for (size_t i = 1; i < n; i++) {
        __typeof__(entries[0]) tmp = entries[i];
        size_t j = i;
        while (j > 0 && entries[j - 1].addr > tmp.addr) {
            entries[j] = entries[j - 1];
            j--;
        }
        entries[j] = tmp;
    }

    printf("  %-18s  %s\n", "ADDRESS", "VARIABLE");
    printf("  ────────────────── "
           "──────────────────────────────────────────\n");
    for (size_t i = 0; i < n; i++) {
        printf("  0x%016lx  %s\n",
               (unsigned long)entries[i].addr, entries[i].name);
    }

    /* ============================================================
     * /proc/self/maps - kernel's view of our address space
     * ============================================================ */
    print_separator("/proc/self/maps (filtered: binary, heap, stack)");
    print_proc_maps(1);

    printf("\n");
    print_separator("/proc/self/maps (full listing)");
    print_proc_maps(0);

    /* ============================================================
     * Verify BSS zero-initialization
     * ============================================================ */
    print_separator("BSS Zero-Initialization Verification");
    printf("  global_uninitialized        = %d (expected 0)\n",
           global_uninitialized);
    printf("  static_global_uninitialized = %d (expected 0)\n",
           static_global_uninitialized);
    printf("  global_zero_initialized     = %d (expected 0)\n",
           global_zero_initialized);
    printf("  global_large_buffer[0..3]   = %d %d %d %d (expected 0)\n",
           global_large_buffer[0], global_large_buffer[1],
           global_large_buffer[2], global_large_buffer[3]);
    printf("  static_local_uninit         = %d (expected 0)\n",
           static_local_uninit);

    /* Clean up */
    free(heap_int);
    free(heap_buffer);
    free(heap_large);

    printf("\n══════════════════════════════════════════════════════════\n");
    printf("  Tip: Run 'size ./memory_layout' to see segment sizes.\n");
    printf("  Tip: Run 'readelf -S ./memory_layout | grep -E \n");
    printf("        \"\\.text|\\.data|\\.bss|\\.rodata\"' for ELF sections.\n");
    printf("══════════════════════════════════════════════════════════\n\n");

    return EXIT_SUCCESS;
}
