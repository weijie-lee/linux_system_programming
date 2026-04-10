/*
 * proc_memory.c - Demonstrate process memory layout
 *
 * This program prints the addresses of various memory segments (text, data,
 * BSS, heap, stack, mmap), reads /proc/self/maps to show the full memory
 * mapping, and demonstrates ASLR effects when run multiple times.
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o proc_memory proc_memory.c
 *
 * Usage:
 *   ./proc_memory            # run multiple times to see ASLR effect
 *   setarch $(uname -m) -R ./proc_memory   # run with ASLR disabled
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <errno.h>

/* --- Initialized global variable: resides in .data segment --- */
int global_initialized = 42;

/* --- Uninitialized global variable: resides in .bss segment --- */
int global_uninitialized;

/* --- Initialized static variable: resides in .data segment --- */
static int static_initialized = 99;

/* --- Uninitialized static variable: resides in .bss segment --- */
static int static_uninitialized;

/* Forward declaration of main so we can take its address */
int main(void);

/* --- A function whose address shows where .text segment is --- */
void sample_function(void)
{
    /* intentionally empty - used only for its address */
}

/*
 * print_separator - Print a visual separator line.
 */
static void print_separator(const char *title)
{
    printf("\n========== %s ==========\n", title);
}

/*
 * print_segment_addresses - Print addresses of variables and functions
 *                           in each memory segment.
 */
static void print_segment_addresses(void *heap_ptr, void *mmap_ptr)
{
    int stack_var = 0;

    print_separator("Memory Segment Addresses");

    printf("%-30s %p\n", "Text  (sample_function):", (void *)sample_function);
    printf("%-30s %p\n", "Text  (main):",            (void *)main);
    printf("\n");

    printf("%-30s %p  (value=%d)\n", "Data  (global_initialized):",
           (void *)&global_initialized, global_initialized);
    printf("%-30s %p  (value=%d)\n", "Data  (static_initialized):",
           (void *)&static_initialized, static_initialized);
    printf("\n");

    printf("%-30s %p  (value=%d)\n", "BSS   (global_uninitialized):",
           (void *)&global_uninitialized, global_uninitialized);
    printf("%-30s %p  (value=%d)\n", "BSS   (static_uninitialized):",
           (void *)&static_uninitialized, static_uninitialized);
    printf("\n");

    printf("%-30s %p\n", "Heap  (malloc):", heap_ptr);
    printf("\n");

    printf("%-30s %p\n", "Mmap  (mmap anonymous):", mmap_ptr);
    printf("\n");

    printf("%-30s %p\n", "Stack (stack_var):", (void *)&stack_var);
    printf("\n");

    /* Show relative ordering */
    printf("--- Address ordering (low to high, expected) ---\n");
    printf("Text < Data < BSS < Heap < ... < Mmap < Stack\n");
    printf("  %p (text)\n", (void *)sample_function);
    printf("  %p (data)\n", (void *)&global_initialized);
    printf("  %p (bss)\n",  (void *)&global_uninitialized);
    printf("  %p (heap)\n", heap_ptr);
    printf("  %p (mmap)\n", mmap_ptr);
    printf("  %p (stack)\n",(void *)&stack_var);
}

/*
 * print_proc_maps - Read and print /proc/self/maps with optional filtering.
 */
static void print_proc_maps(void)
{
    print_separator("/proc/self/maps");

    FILE *fp = fopen("/proc/self/maps", "r");
    if (fp == NULL) {
        perror("fopen /proc/self/maps");
        return;
    }

    char line[512];
    while (fgets(line, sizeof(line), fp) != NULL) {
        /* Print all lines - user can grep if needed */
        printf("  %s", line);
    }

    fclose(fp);
}

/*
 * print_stack_limit - Display the current stack size limit using getrlimit.
 */
static void print_stack_limit(void)
{
    print_separator("Stack Size Limit (getrlimit)");

    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == -1) {
        perror("getrlimit(RLIMIT_STACK)");
        return;
    }

    printf("  Soft limit: ");
    if (rl.rlim_cur == RLIM_INFINITY) {
        printf("unlimited\n");
    } else {
        printf("%lu bytes (%lu KB)\n", (unsigned long)rl.rlim_cur,
               (unsigned long)rl.rlim_cur / 1024);
    }

    printf("  Hard limit: ");
    if (rl.rlim_max == RLIM_INFINITY) {
        printf("unlimited\n");
    } else {
        printf("%lu bytes (%lu KB)\n", (unsigned long)rl.rlim_max,
               (unsigned long)rl.rlim_max / 1024);
    }
}

/*
 * print_aslr_status - Read and display current ASLR setting.
 */
static void print_aslr_status(void)
{
    print_separator("ASLR Status");

    FILE *fp = fopen("/proc/sys/kernel/randomize_va_space", "r");
    if (fp == NULL) {
        perror("fopen /proc/sys/kernel/randomize_va_space");
        return;
    }

    int aslr_level = 0;
    if (fscanf(fp, "%d", &aslr_level) != 1) {
        fprintf(stderr, "Failed to read ASLR level\n");
        fclose(fp);
        return;
    }
    fclose(fp);

    const char *desc;
    switch (aslr_level) {
    case 0:  desc = "Disabled";                           break;
    case 1:  desc = "Partial (stack, mmap, VDSO)";        break;
    case 2:  desc = "Full (stack, mmap, VDSO, heap)";     break;
    default: desc = "Unknown";                            break;
    }

    printf("  /proc/sys/kernel/randomize_va_space = %d (%s)\n",
           aslr_level, desc);
    printf("\n  TIP: Run this program multiple times to observe address changes.\n");
    printf("  TIP: Use 'setarch $(uname -m) -R ./proc_memory' to disable ASLR.\n");
}

int main(void)
{
    printf("=== Process Memory Layout Demo ===\n");
    printf("PID: %d\n", getpid());

    /* Allocate heap memory */
    void *heap_ptr = malloc(1024);
    if (heap_ptr == NULL) {
        perror("malloc");
        return EXIT_FAILURE;
    }

    /* Allocate memory via mmap (anonymous private mapping) */
    void *mmap_ptr = mmap(NULL, 4096,
                          PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANONYMOUS,
                          -1, 0);
    if (mmap_ptr == MAP_FAILED) {
        perror("mmap");
        free(heap_ptr);
        return EXIT_FAILURE;
    }

    /* 1. Print segment addresses */
    print_segment_addresses(heap_ptr, mmap_ptr);

    /* 2. Print ASLR status */
    print_aslr_status();

    /* 3. Print stack limit */
    print_stack_limit();

    /* 4. Print full /proc/self/maps */
    print_proc_maps();

    /* Clean up */
    if (munmap(mmap_ptr, 4096) == -1) {
        perror("munmap");
    }
    free(heap_ptr);

    printf("\n=== Done ===\n");
    return EXIT_SUCCESS;
}
