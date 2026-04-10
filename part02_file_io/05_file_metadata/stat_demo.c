/*
 * stat_demo.c - Display file metadata using stat/lstat
 *
 * This program gets and displays comprehensive file metadata:
 *   - File type (regular, directory, symlink, device, etc.)
 *   - Permission bits in ls-style format (rwxrwxrwx)
 *   - Owner and group (UID/GID and names)
 *   - File size
 *   - Timestamps (atime, mtime, ctime)
 *   - Inode number and device
 *   - Hard link count
 *   - For symlinks: shows the target path
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o stat_demo stat_demo.c
 * Usage: ./stat_demo <file1> [file2] ...
 *        ./stat_demo /etc/passwd /dev/null /tmp
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <errno.h>
#include <limits.h>

/* Return a string describing the file type */
static const char *file_type_str(mode_t mode)
{
    if (S_ISREG(mode))  return "regular file";
    if (S_ISDIR(mode))  return "directory";
    if (S_ISLNK(mode))  return "symbolic link";
    if (S_ISFIFO(mode)) return "FIFO/pipe";
    if (S_ISSOCK(mode)) return "socket";
    if (S_ISCHR(mode))  return "character device";
    if (S_ISBLK(mode))  return "block device";
    return "unknown";
}

/* Return the single character for file type (like ls) */
static char file_type_char(mode_t mode)
{
    if (S_ISREG(mode))  return '-';
    if (S_ISDIR(mode))  return 'd';
    if (S_ISLNK(mode))  return 'l';
    if (S_ISFIFO(mode)) return 'p';
    if (S_ISSOCK(mode)) return 's';
    if (S_ISCHR(mode))  return 'c';
    if (S_ISBLK(mode))  return 'b';
    return '?';
}

/* Format permission bits as rwxrwxrwx string */
static void format_permissions(mode_t mode, char *buf)
{
    buf[0] = file_type_char(mode);
    buf[1] = (mode & S_IRUSR) ? 'r' : '-';
    buf[2] = (mode & S_IWUSR) ? 'w' : '-';
    buf[3] = (mode & S_IXUSR) ? ((mode & S_ISUID) ? 's' : 'x') :
                                  ((mode & S_ISUID) ? 'S' : '-');
    buf[4] = (mode & S_IRGRP) ? 'r' : '-';
    buf[5] = (mode & S_IWGRP) ? 'w' : '-';
    buf[6] = (mode & S_IXGRP) ? ((mode & S_ISGID) ? 's' : 'x') :
                                  ((mode & S_ISGID) ? 'S' : '-');
    buf[7] = (mode & S_IROTH) ? 'r' : '-';
    buf[8] = (mode & S_IWOTH) ? 'w' : '-';
    buf[9] = (mode & S_IXOTH) ? ((mode & S_ISVTX) ? 't' : 'x') :
                                  ((mode & S_ISVTX) ? 'T' : '-');
    buf[10] = '\0';
}

/* Format a timespec as a human-readable string */
static void format_time(const struct timespec *ts, char *buf, size_t bufsize)
{
    struct tm tm;
    localtime_r(&ts->tv_sec, &tm);
    size_t len = strftime(buf, bufsize, "%Y-%m-%d %H:%M:%S", &tm);
    snprintf(buf + len, bufsize - len, ".%09ld", ts->tv_nsec);
}

/* Format file size in human-readable form */
static void format_size(off_t size, char *buf, size_t bufsize)
{
    if (size < 1024) {
        snprintf(buf, bufsize, "%ld B", (long)size);
    } else if (size < 1024 * 1024) {
        snprintf(buf, bufsize, "%.1f KiB (%ld)", (double)size / 1024.0, (long)size);
    } else if (size < (off_t)1024 * 1024 * 1024) {
        snprintf(buf, bufsize, "%.1f MiB (%ld)",
                 (double)size / (1024.0 * 1024.0), (long)size);
    } else {
        snprintf(buf, bufsize, "%.2f GiB (%ld)",
                 (double)size / (1024.0 * 1024.0 * 1024.0), (long)size);
    }
}

/* Display metadata for a single file */
static int show_file_info(const char *path)
{
    printf("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━\n");
    printf("  File: %s\n", path);

    /* Use lstat to not follow symlinks */
    struct stat st;
    if (lstat(path, &st) < 0) {
        fprintf(stderr, "  lstat(%s): %s\n", path, strerror(errno));
        return -1;
    }

    /* File type */
    printf("  Type: %s\n", file_type_str(st.st_mode));

    /* If symlink, show target */
    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t len = readlink(path, target, sizeof(target) - 1);
        if (len > 0) {
            target[len] = '\0';
            printf("  Link target: %s\n", target);

            /* Also stat the target to show if it's dangling */
            struct stat target_st;
            if (stat(path, &target_st) < 0) {
                printf("  Link status: DANGLING (target does not exist)\n");
            } else {
                printf("  Link status: valid (target is %s)\n",
                       file_type_str(target_st.st_mode));
            }
        }
    }

    /* Permissions */
    char perms[12];
    format_permissions(st.st_mode, perms);
    printf("  Permissions: %s (octal: %04o)\n", perms, st.st_mode & 07777);

    /* Owner and group */
    struct passwd *pw = getpwuid(st.st_uid);
    struct group *gr = getgrgid(st.st_gid);
    printf("  Owner: %s (uid=%d)\n", pw ? pw->pw_name : "unknown", st.st_uid);
    printf("  Group: %s (gid=%d)\n", gr ? gr->gr_name : "unknown", st.st_gid);

    /* Size */
    char size_buf[64];
    format_size(st.st_size, size_buf, sizeof(size_buf));
    printf("  Size: %s\n", size_buf);

    /* Blocks and block size */
    printf("  Blocks: %ld (512-byte blocks, actual disk: %ld bytes)\n",
           (long)st.st_blocks, (long)st.st_blocks * 512);
    printf("  IO Block: %ld bytes\n", (long)st.st_blksize);

    /* Device */
    printf("  Device: %lxh/%ldd\n",
           (unsigned long)st.st_dev, (unsigned long)st.st_dev);

    /* Inode */
    printf("  Inode: %lu\n", (unsigned long)st.st_ino);

    /* Hard links */
    printf("  Hard links: %lu\n", (unsigned long)st.st_nlink);

    /* Device numbers for special files */
    if (S_ISCHR(st.st_mode) || S_ISBLK(st.st_mode)) {
        printf("  Device type: major=%u, minor=%u\n",
               major(st.st_rdev), minor(st.st_rdev));
    }

    /* Timestamps */
    char time_buf[64];
    format_time(&st.st_atim, time_buf, sizeof(time_buf));
    printf("  Access time:  %s\n", time_buf);
    format_time(&st.st_mtim, time_buf, sizeof(time_buf));
    printf("  Modify time:  %s\n", time_buf);
    format_time(&st.st_ctim, time_buf, sizeof(time_buf));
    printf("  Change time:  %s\n", time_buf);

    /* Sparse file detection */
    if (S_ISREG(st.st_mode) && st.st_size > 0) {
        off_t disk_usage = st.st_blocks * 512;
        if (disk_usage < st.st_size) {
            printf("  [SPARSE] Logical size > disk usage (%.1f%% savings)\n",
                   (1.0 - (double)disk_usage / (double)st.st_size) * 100.0);
        }
    }

    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file1> [file2] ...\n", argv[0]);
        fprintf(stderr, "Examples:\n");
        fprintf(stderr, "  %s /etc/passwd /dev/null /tmp\n", argv[0]);
        fprintf(stderr, "  %s /proc/self/exe /dev/stdin\n", argv[0]);
        return EXIT_FAILURE;
    }

    printf("╔═══════════════════════════════════════════════════╗\n");
    printf("║          File Metadata Demo (stat/lstat)          ║\n");
    printf("╚═══════════════════════════════════════════════════╝\n\n");

    int errors = 0;
    for (int i = 1; i < argc; i++) {
        if (show_file_info(argv[i]) < 0)
            errors++;
        printf("\n");
    }

    if (errors > 0) {
        printf("(%d file(s) had errors)\n", errors);
    }

    return errors ? EXIT_FAILURE : EXIT_SUCCESS;
}
