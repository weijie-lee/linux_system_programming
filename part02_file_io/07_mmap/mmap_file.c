/*
 * mmap_file.c - Demonstrate memory-mapped file I/O
 *
 * This program demonstrates:
 *   1. Mapping a file into memory with mmap()
 *   2. Reading file content through the mapping (pointer access)
 *   3. Modifying file content through the mapping
 *   4. Using msync to flush changes to disk
 *   5. MAP_PRIVATE (copy-on-write) vs MAP_SHARED behavior
 *   6. Getting file size and page size
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o mmap_file mmap_file.c
 * Usage: ./mmap_file
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <errno.h>

#define TEST_FILE "/tmp/mmap_demo.txt"

/* Helper: create a test file with known content */
static int create_test_file(const char *path, const char *content)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        fprintf(stderr, "open(%s): %s\n", path, strerror(errno));
        return -1;
    }

    size_t len = strlen(content);
    if (write(fd, content, len) != (ssize_t)len) {
        perror("write");
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}

/* Helper: read and print file content using read() */
static void print_file_content(const char *label, const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "    open(%s): %s\n", path, strerror(errno));
        return;
    }

    char buf[512];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        printf("  [%s] File content: \"%s\"\n", label, buf);
    }
    close(fd);
}

/*
 * Part 1: Basic mmap read
 */
static void demo_mmap_read(void)
{
    printf("=== Part 1: Memory-Mapped File Read ===\n\n");

    const char *content = "Hello, mmap world! This is memory-mapped file I/O.";
    if (create_test_file(TEST_FILE, content) < 0) return;

    /* Open file for reading */
    int fd = open(TEST_FILE, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return;
    }

    /* Get file size */
    struct stat st;
    if (fstat(fd, &st) < 0) {
        perror("fstat");
        close(fd);
        return;
    }
    size_t file_size = (size_t)st.st_size;

    printf("  File: %s\n", TEST_FILE);
    printf("  Size: %zu bytes\n", file_size);
    printf("  Page size: %ld bytes\n\n", sysconf(_SC_PAGESIZE));

    /* Map the file into memory */
    char *mapped = mmap(NULL, file_size, PROT_READ, MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }

    printf("  mmap returned: %p\n", (void *)mapped);
    printf("  Mapped content: \"");

    /* Read through the mapping -- just like accessing an array */
    for (size_t i = 0; i < file_size; i++) {
        putchar(mapped[i]);
    }
    printf("\"\n\n");

    /* We can also use string functions on the mapped region */
    printf("  strlen(mapped) = %zu\n", strlen(mapped));
    printf("  First 5 chars: \"%.5s\"\n", mapped);

    /* Unmap */
    if (munmap(mapped, file_size) < 0) {
        perror("munmap");
    }

    close(fd);
    printf("\n");
}

/*
 * Part 2: MAP_SHARED write -- changes go back to the file
 */
static void demo_mmap_shared_write(void)
{
    printf("=== Part 2: MAP_SHARED Write (Changes Written to File) ===\n\n");

    const char *original = "AAAA BBBB CCCC DDDD EEEE";
    if (create_test_file(TEST_FILE, original) < 0) return;

    print_file_content("Before", TEST_FILE);

    /* Open for read-write */
    int fd = open(TEST_FILE, O_RDWR);
    if (fd < 0) {
        perror("open");
        return;
    }

    struct stat st;
    fstat(fd, &st);
    size_t file_size = (size_t)st.st_size;

    /* Map with PROT_READ|PROT_WRITE and MAP_SHARED */
    char *mapped = mmap(NULL, file_size, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }

    close(fd);  /* fd can be closed after mmap -- mapping persists */
    printf("  (fd closed after mmap -- mapping still valid)\n\n");

    /* Modify content through the mapping */
    printf("  Modifying mapped memory...\n");
    memcpy(mapped, "XXXX", 4);           /* Replace first 4 chars */
    memcpy(mapped + 10, "YYYY", 4);      /* Replace at offset 10 */
    mapped[file_size - 1] = '!';         /* Replace last char */

    printf("  Mapped content now: \"%.*s\"\n\n", (int)file_size, mapped);

    /* Sync to disk */
    printf("  Calling msync(MS_SYNC) to flush to disk...\n");
    if (msync(mapped, file_size, MS_SYNC) < 0) {
        perror("msync");
    }

    munmap(mapped, file_size);

    /* Verify by reading the file with read() */
    print_file_content("After", TEST_FILE);
    printf("  Changes were written through to the file!\n\n");
}

/*
 * Part 3: MAP_PRIVATE -- copy-on-write, changes NOT written back
 */
static void demo_mmap_private(void)
{
    printf("=== Part 3: MAP_PRIVATE (Copy-on-Write) ===\n\n");

    const char *original = "Original content that should not change";
    if (create_test_file(TEST_FILE, original) < 0) return;

    print_file_content("Before", TEST_FILE);

    int fd = open(TEST_FILE, O_RDWR);
    if (fd < 0) {
        perror("open");
        return;
    }

    struct stat st;
    fstat(fd, &st);
    size_t file_size = (size_t)st.st_size;

    /* Map with MAP_PRIVATE */
    char *mapped = mmap(NULL, file_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }
    close(fd);

    /* Modify through mapping (triggers COW -- creates private copy) */
    printf("  Modifying MAP_PRIVATE mapping...\n");
    memcpy(mapped, "MODIFIED", 8);
    printf("  Mapped content: \"%.*s\"\n\n", (int)file_size, mapped);

    munmap(mapped, file_size);

    /* Verify: file on disk should be UNCHANGED */
    print_file_content("After", TEST_FILE);
    printf("  File is unchanged -- MAP_PRIVATE uses copy-on-write!\n\n");
}

/*
 * Part 4: Using mmap to extend/create a file
 */
static void demo_mmap_create(void)
{
    printf("=== Part 4: Creating/Extending a File with mmap ===\n\n");

    const char *new_file = "/tmp/mmap_created.dat";
    size_t new_size = 4096;

    int fd = open(new_file, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    /* Must extend the file to the desired size before mmap */
    printf("  Extending file to %zu bytes with ftruncate...\n", new_size);
    if (ftruncate(fd, (off_t)new_size) < 0) {
        perror("ftruncate");
        close(fd);
        return;
    }

    /* Map the extended file */
    char *mapped = mmap(NULL, new_size, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);
    if (mapped == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }
    close(fd);

    /* Write structured data through the mapping */
    printf("  Writing structured data through mapping...\n");

    /* Write a simple header */
    const char *header = "MMAP_DEMO_FILE\n";
    memcpy(mapped, header, strlen(header));

    /* Write some data at various offsets */
    size_t offset = strlen(header);
    for (int i = 0; i < 10; i++) {
        int len = sprintf(mapped + offset, "Record %02d: data_%04d\n", i, i * 100);
        offset += (size_t)len;
    }

    /* Null-terminate for display purposes */
    mapped[offset] = '\0';

    printf("  Written %zu bytes of data.\n\n", offset);
    printf("  Content preview:\n");
    printf("  ---\n%s  ---\n\n", mapped);

    msync(mapped, new_size, MS_SYNC);
    munmap(mapped, new_size);

    /* Verify file size and content */
    struct stat st;
    if (stat(new_file, &st) == 0) {
        printf("  File size on disk: %ld bytes\n", (long)st.st_size);
        printf("  Disk blocks: %ld (512-byte blocks)\n", (long)st.st_blocks);
    }

    unlink(new_file);
    printf("\n");
}

/*
 * Part 5: Demonstrate mmap with offset (mapping a portion of a file)
 */
static void demo_mmap_offset(void)
{
    printf("=== Part 5: Mapping with Offset ===\n\n");

    long page_size = sysconf(_SC_PAGESIZE);
    printf("  Page size: %ld bytes\n", page_size);

    /* Create a file larger than one page */
    size_t file_size = (size_t)(page_size * 3);
    int fd = open(TEST_FILE, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("open");
        return;
    }

    if (ftruncate(fd, (off_t)file_size) < 0) {
        perror("ftruncate");
        close(fd);
        return;
    }

    /* Write markers at the start of each page */
    for (int i = 0; i < 3; i++) {
        char marker[32];
        int len = snprintf(marker, sizeof(marker), "PAGE_%d_START", i);
        pwrite(fd, marker, (size_t)len, (off_t)(i * page_size));
    }
    printf("  Created %zu-byte file with markers at each page boundary.\n", file_size);

    /* Map only the second page (offset = page_size) */
    size_t map_len = (size_t)page_size;
    off_t map_offset = (off_t)page_size;

    char *mapped = mmap(NULL, map_len, PROT_READ, MAP_SHARED,
                        fd, map_offset);
    if (mapped == MAP_FAILED) {
        perror("mmap with offset");
        close(fd);
        return;
    }

    printf("  Mapped page 1 (offset %ld, length %zu)\n", (long)map_offset, map_len);
    printf("  Content at start of mapped region: \"%.12s\"\n", mapped);
    printf("  (Should be \"PAGE_1_START\")\n");

    munmap(mapped, map_len);
    close(fd);
    printf("\n");
}

int main(void)
{
    printf("==========================================\n");
    printf("    Memory-Mapped File I/O Demo (mmap)\n");
    printf("==========================================\n\n");

    demo_mmap_read();
    demo_mmap_shared_write();
    demo_mmap_private();
    demo_mmap_create();
    demo_mmap_offset();

    /* Cleanup */
    unlink(TEST_FILE);

    printf("==========================================\n");
    printf("  Summary:\n");
    printf("  - mmap maps files into virtual memory\n");
    printf("  - MAP_SHARED: changes go to file\n");
    printf("  - MAP_PRIVATE: COW, file unchanged\n");
    printf("  - msync flushes to disk\n");
    printf("  - munmap releases the mapping\n");
    printf("  - fd can be closed after mmap\n");
    printf("==========================================\n");

    return EXIT_SUCCESS;
}
