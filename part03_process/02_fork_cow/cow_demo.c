/*
 * cow_demo.c - Demonstrate Copy-on-Write (COW) behavior
 *
 * This program demonstrates how fork() uses COW:
 *   1. Allocates a large block of memory and fills it
 *   2. Shows memory stats before fork
 *   3. After fork, both parent and child share the same physical pages
 *   4. One process writes to the memory, triggering COW page faults
 *   5. Shows memory stats change after write (Private_Dirty increases)
 *
 * Build:
 *   gcc -std=c11 -Wall -Wextra -O0 -g -o cow_demo cow_demo.c
 *
 * Usage:
 *   ./cow_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <errno.h>

/* Size of the memory region to demonstrate COW: 8 MB */
#define COW_REGION_SIZE  (8 * 1024 * 1024)

/*
 * print_memory_stats - Print memory info from /proc/self/status
 *                      for the current process.
 */
static void print_memory_stats(const char *label)
{
    printf("\n  --- Memory stats (%s, PID=%d) ---\n", label, getpid());

    FILE *fp = fopen("/proc/self/status", "r");
    if (fp == NULL) {
        perror("fopen /proc/self/status");
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp) != NULL) {
        /* Print memory-related fields */
        if (strncmp(line, "VmSize:", 7) == 0 ||
            strncmp(line, "VmRSS:",  6) == 0 ||
            strncmp(line, "VmData:", 7) == 0 ||
            strncmp(line, "RssAnon:", 8) == 0 ||
            strncmp(line, "RssShmem:", 9) == 0) {
            printf("    %s", line);
        }
    }

    fclose(fp);
}

/*
 * print_smaps_for_region - Search /proc/self/smaps for the mapping
 *                          containing the given address and print stats.
 */
static void print_smaps_for_region(const char *label, void *addr)
{
    printf("\n  --- smaps for region at %p (%s, PID=%d) ---\n",
           addr, label, getpid());

    FILE *fp = fopen("/proc/self/smaps", "r");
    if (fp == NULL) {
        perror("fopen /proc/self/smaps");
        return;
    }

    unsigned long target = (unsigned long)addr;
    char line[512];
    int found = 0;

    while (fgets(line, sizeof(line), fp) != NULL) {
        /* Each mapping header looks like: start-end rwxp offset dev inode path */
        unsigned long start, end;
        if (sscanf(line, "%lx-%lx", &start, &end) == 2) {
            if (target >= start && target < end) {
                found = 1;
                printf("    %s", line);  /* Print the header */
                continue;
            } else if (found) {
                break;  /* We've passed our region */
            }
        }

        if (found) {
            /* Print detail lines for our mapping */
            if (strncmp(line, "Size:", 5) == 0 ||
                strncmp(line, "Rss:", 4) == 0 ||
                strncmp(line, "Shared_Clean:", 13) == 0 ||
                strncmp(line, "Shared_Dirty:", 13) == 0 ||
                strncmp(line, "Private_Clean:", 14) == 0 ||
                strncmp(line, "Private_Dirty:", 14) == 0 ||
                strncmp(line, "Referenced:", 11) == 0 ||
                strncmp(line, "Anonymous:", 10) == 0) {
                printf("    %s", line);
            }
        }
    }

    if (!found) {
        printf("    (region not found in smaps)\n");
    }

    fclose(fp);
}

int main(void)
{
    printf("=== Copy-on-Write (COW) Demo ===\n");
    printf("Allocating %d MB of memory...\n", COW_REGION_SIZE / (1024 * 1024));

    /*
     * Use mmap for a large anonymous private mapping.
     * This gives us a clean, page-aligned region that's easy to track.
     */
    char *region = mmap(NULL, COW_REGION_SIZE,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS,
                        -1, 0);
    if (region == MAP_FAILED) {
        perror("mmap");
        return EXIT_FAILURE;
    }

    /* Touch all pages so they are allocated in physical memory */
    printf("Touching all pages (filling with 'A')...\n");
    memset(region, 'A', COW_REGION_SIZE);

    printf("Region address: %p\n", (void *)region);

    /* Show pre-fork memory stats */
    print_memory_stats("before fork");
    print_smaps_for_region("before fork", region);

    printf("\n>>> Forking... <<<\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        munmap(region, COW_REGION_SIZE);
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        /*
         * Child process
         */
        printf("\n[Child PID=%d] Just forked. Memory is shared (COW).\n",
               getpid());

        /* Show that the virtual address is the same */
        printf("[Child] region address: %p, first byte: '%c'\n",
               (void *)region, region[0]);

        /* Show memory stats BEFORE writing (pages are shared) */
        print_smaps_for_region("child BEFORE write", region);

        /*
         * Now write to the region - this triggers COW!
         * Write to every page to force all pages to be copied.
         */
        printf("\n[Child] Writing 'B' to ALL pages (triggering COW)...\n");
        memset(region, 'B', COW_REGION_SIZE);

        printf("[Child] After write: first byte = '%c'\n", region[0]);

        /* Show memory stats AFTER writing (pages are now private copies) */
        print_smaps_for_region("child AFTER write", region);
        print_memory_stats("child after write");

        munmap(region, COW_REGION_SIZE);
        _exit(EXIT_SUCCESS);
    }

    /*
     * Parent process
     */
    printf("\n[Parent PID=%d] Child is PID=%d\n", getpid(), pid);

    /* Give child a moment to do its work */
    usleep(200000);

    /* Parent's copy should be unchanged */
    printf("[Parent] region address: %p, first byte: '%c' (should still be 'A')\n",
           (void *)region, region[0]);

    /* Show parent's memory stats (some pages may now be Private after child COW) */
    print_smaps_for_region("parent after child writes", region);

    /* Wait for child */
    int status;
    if (waitpid(pid, &status, 0) == -1) {
        perror("waitpid");
    }

    if (WIFEXITED(status)) {
        printf("\n[Parent] Child exited with status %d\n", WEXITSTATUS(status));
    }

    /* Verify parent data is untouched */
    int parent_intact = 1;
    for (size_t i = 0; i < COW_REGION_SIZE; i++) {
        if (region[i] != 'A') {
            parent_intact = 0;
            break;
        }
    }

    printf("\n=== COW Results ===\n");
    printf("Parent data intact (all 'A'): %s\n",
           parent_intact ? "YES - COW worked correctly" : "NO - unexpected!");
    printf("\nKey observations:\n");
    printf("  1. After fork, both processes share the same physical pages\n");
    printf("  2. smaps shows Shared_Clean pages before any writes\n");
    printf("  3. After child writes, its pages become Private_Dirty (copied)\n");
    printf("  4. Parent's data remains unchanged - true process isolation\n");
    printf("  5. Only written pages are copied, not the entire address space\n");

    munmap(region, COW_REGION_SIZE);
    return EXIT_SUCCESS;
}
