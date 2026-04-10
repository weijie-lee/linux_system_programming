/*
 * dir_traverse.c - Recursively traverse a directory tree
 *
 * A mini "find" command that recursively walks a directory tree and prints:
 *   - File type indicator (d=dir, l=link, f=file, p=pipe, etc.)
 *   - Permissions in octal
 *   - File size
 *   - Full path
 *
 * Handles symbolic links safely (uses lstat, does not follow symlinks)
 * to avoid infinite loops.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o dir_traverse dir_traverse.c
 * Usage: ./dir_traverse [directory] [max_depth]
 *        ./dir_traverse /tmp
 *        ./dir_traverse /etc 2
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <errno.h>
#include <limits.h>

/* Statistics counters */
struct traverse_stats {
    unsigned long dirs;
    unsigned long regular_files;
    unsigned long symlinks;
    unsigned long special_files;
    unsigned long long total_size;
    unsigned long errors;
};

/* Return a character indicating the file type */
static char type_indicator(mode_t mode)
{
    if (S_ISREG(mode))  return 'f';
    if (S_ISDIR(mode))  return 'd';
    if (S_ISLNK(mode))  return 'l';
    if (S_ISFIFO(mode)) return 'p';
    if (S_ISSOCK(mode)) return 's';
    if (S_ISCHR(mode))  return 'c';
    if (S_ISBLK(mode))  return 'b';
    return '?';
}

/* Print indentation for tree structure */
static void print_indent(int depth)
{
    for (int i = 0; i < depth; i++) {
        printf("  │ ");
    }
}

/* Format file size for display */
static void print_size(off_t size, char *buf, size_t buflen)
{
    if (size < 1024) {
        snprintf(buf, buflen, "%7ld", (long)size);
    } else if (size < 1024 * 1024) {
        snprintf(buf, buflen, "%6.1fK", (double)size / 1024.0);
    } else if (size < (off_t)1024 * 1024 * 1024) {
        snprintf(buf, buflen, "%6.1fM", (double)size / (1024.0 * 1024.0));
    } else {
        snprintf(buf, buflen, "%6.1fG", (double)size / (1024.0 * 1024.0 * 1024.0));
    }
}

/*
 * Recursively traverse a directory tree
 *
 * @param dirpath   Path to the directory to traverse
 * @param depth     Current recursion depth (for indentation)
 * @param max_depth Maximum depth to recurse (-1 for unlimited)
 * @param stats     Statistics accumulator
 * @return          0 on success, -1 on error
 */
static int traverse(const char *dirpath, int depth, int max_depth,
                    struct traverse_stats *stats)
{
    /* Check max depth */
    if (max_depth >= 0 && depth > max_depth) {
        return 0;
    }

    DIR *dir = opendir(dirpath);
    if (dir == NULL) {
        print_indent(depth);
        fprintf(stderr, "  [ERROR] opendir(%s): %s\n", dirpath, strerror(errno));
        stats->errors++;
        return -1;
    }

    struct dirent *entry;
    errno = 0;

    while ((entry = readdir(dir)) != NULL) {
        /* Skip "." and ".." to avoid infinite loops */
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        /* Build full path */
        char fullpath[PATH_MAX];
        int n = snprintf(fullpath, sizeof(fullpath), "%s/%s", dirpath, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(fullpath)) {
            print_indent(depth);
            fprintf(stderr, "  [ERROR] path too long: %s/%s\n",
                    dirpath, entry->d_name);
            stats->errors++;
            continue;
        }

        /* Use lstat (not stat) to avoid following symlinks */
        struct stat st;
        if (lstat(fullpath, &st) < 0) {
            print_indent(depth);
            fprintf(stderr, "  [ERROR] lstat(%s): %s\n", fullpath, strerror(errno));
            stats->errors++;
            continue;
        }

        /* Print entry information */
        char size_buf[16];
        print_size(st.st_size, size_buf, sizeof(size_buf));

        print_indent(depth);
        printf("  %c %04o %s %s",
               type_indicator(st.st_mode),
               st.st_mode & 07777,
               size_buf,
               entry->d_name);

        /* For symlinks, show target */
        if (S_ISLNK(st.st_mode)) {
            char target[PATH_MAX];
            ssize_t len = readlink(fullpath, target, sizeof(target) - 1);
            if (len > 0) {
                target[len] = '\0';
                printf(" -> %s", target);
            }
            stats->symlinks++;
        } else if (S_ISREG(st.st_mode)) {
            stats->regular_files++;
            stats->total_size += (unsigned long long)st.st_size;
        } else if (S_ISDIR(st.st_mode)) {
            stats->dirs++;
        } else {
            stats->special_files++;
        }

        printf("\n");

        /* Recurse into subdirectories (but not symlinks to dirs!) */
        if (S_ISDIR(st.st_mode)) {
            traverse(fullpath, depth + 1, max_depth, stats);
        }

        errno = 0;  /* reset before next readdir */
    }

    /* Check for readdir error (as opposed to end of directory) */
    if (errno != 0) {
        fprintf(stderr, "[ERROR] readdir(%s): %s\n", dirpath, strerror(errno));
        stats->errors++;
    }

    closedir(dir);
    return 0;
}

int main(int argc, char *argv[])
{
    const char *start_dir = argc > 1 ? argv[1] : ".";
    int max_depth = argc > 2 ? atoi(argv[2]) : -1;

    /* Verify the starting directory exists */
    struct stat st;
    if (stat(start_dir, &st) < 0) {
        fprintf(stderr, "stat(%s): %s\n", start_dir, strerror(errno));
        return EXIT_FAILURE;
    }

    if (!S_ISDIR(st.st_mode)) {
        fprintf(stderr, "%s is not a directory\n", start_dir);
        return EXIT_FAILURE;
    }

    printf("╔════════════════════════════════════════════╗\n");
    printf("║       Directory Traversal (mini find)      ║\n");
    printf("╠════════════════════════════════════════════╣\n");
    printf("║  Root: %-35s ║\n", start_dir);
    if (max_depth >= 0) {
        printf("║  Max depth: %-30d ║\n", max_depth);
    } else {
        printf("║  Max depth: unlimited                      ║\n");
    }
    printf("╚════════════════════════════════════════════╝\n\n");

    printf("  Legend: f=file d=dir l=symlink p=pipe s=socket c=char b=block\n\n");
    printf("  Type Perm    Size Name\n");
    printf("  ──── ──── ─────── ────────────────────\n");

    struct traverse_stats stats = {0};

    /* Count the root directory itself */
    stats.dirs = 1;

    /* Print root */
    printf("  d %04o         %s/\n", st.st_mode & 07777, start_dir);

    /* Traverse */
    traverse(start_dir, 0, max_depth, &stats);

    /* Print summary */
    printf("\n");
    printf("  ════════════════════════════════════════════\n");
    printf("  Summary:\n");
    printf("    Directories:   %lu\n", stats.dirs);
    printf("    Regular files: %lu\n", stats.regular_files);
    printf("    Symlinks:      %lu\n", stats.symlinks);
    printf("    Special files: %lu\n", stats.special_files);

    /* Format total size */
    char total_buf[32];
    print_size((off_t)stats.total_size, total_buf, sizeof(total_buf));
    printf("    Total size:    %s bytes (regular files only)\n", total_buf);

    if (stats.errors > 0) {
        printf("    Errors:        %lu\n", stats.errors);
    }
    printf("  ════════════════════════════════════════════\n");

    return stats.errors ? EXIT_FAILURE : EXIT_SUCCESS;
}
