/*
 * errno_demo.c - Demonstrate errno in action
 *
 * Triggers various system call errors and shows how to correctly
 * inspect errno, use perror(), and use strerror(). Also demonstrates
 * common pitfalls like errno being clobbered by subsequent calls.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o errno_demo errno_demo.c
 * Usage: ./errno_demo
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/resource.h>

/*
 * print_separator - visual section divider
 */
static void print_separator(const char *title)
{
    printf("\n--- %s ---\n", title);
}

/*
 * demo_enoent - trigger ENOENT (No such file or directory)
 */
static void demo_enoent(void)
{
    print_separator("ENOENT: No such file or directory");

    int fd = open("/this/file/does/not/exist", O_RDONLY);
    if (fd < 0) {
        printf("  open() returned: %d\n", fd);
        printf("  errno value:     %d\n", errno);
        printf("  errno name:      ENOENT (%d)\n", ENOENT);
        printf("  strerror():      %s\n", strerror(errno));
        printf("  perror output:   ");
        perror("open");
    } else {
        close(fd);
    }
}

/*
 * demo_eacces - trigger EACCES (Permission denied)
 */
static void demo_eacces(void)
{
    print_separator("EACCES: Permission denied");

    /* /etc/shadow is readable only by root */
    int fd = open("/etc/shadow", O_RDONLY);
    if (fd < 0) {
        if (errno == EACCES) {
            printf("  open('/etc/shadow') failed as expected\n");
            printf("  errno value:  %d\n", errno);
            printf("  strerror():   %s\n", strerror(errno));
            perror("  open");
        } else {
            /* On some systems we might get ENOENT if the file doesn't exist */
            printf("  Got errno=%d (%s) instead of EACCES\n",
                   errno, strerror(errno));
            printf("  (This can happen if /etc/shadow doesn't exist,\n");
            printf("   or if running as root.)\n");
        }
    } else {
        printf("  open('/etc/shadow') succeeded (running as root?)\n");
        close(fd);
    }
}

/*
 * demo_ebadf - trigger EBADF (Bad file descriptor)
 */
static void demo_ebadf(void)
{
    print_separator("EBADF: Bad file descriptor");

    /* Try to read from an invalid file descriptor */
    char buf[16];
    ssize_t n = read(9999, buf, sizeof(buf));
    if (n < 0) {
        printf("  read(fd=9999) returned: %zd\n", n);
        printf("  errno value:  %d (EBADF=%d)\n", errno, EBADF);
        printf("  strerror():   %s\n", strerror(errno));
    }
}

/*
 * demo_einval - trigger EINVAL (Invalid argument)
 */
static void demo_einval(void)
{
    print_separator("EINVAL: Invalid argument");

    /* kill() with an invalid signal number */
    int ret = kill(getpid(), 999);
    if (ret < 0) {
        printf("  kill(getpid(), 999) returned: %d\n", ret);
        printf("  errno value:  %d (EINVAL=%d)\n", errno, EINVAL);
        printf("  strerror():   %s\n", strerror(errno));
    }
}

/*
 * demo_eexist - trigger EEXIST (File exists)
 */
static void demo_eexist(void)
{
    print_separator("EEXIST: File exists");

    const char *path = "/tmp/errno_demo_exist_test";

    /* Create the file first */
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        perror("  setup open");
        return;
    }
    close(fd);

    /* Try to create exclusively - should fail with EEXIST */
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        printf("  open(O_CREAT|O_EXCL) on existing file:\n");
        printf("  errno value:  %d (EEXIST=%d)\n", errno, EEXIST);
        printf("  strerror():   %s\n", strerror(errno));
    } else {
        printf("  Unexpected success (race condition?)\n");
        close(fd);
    }

    /* Cleanup */
    unlink(path);
}

/*
 * demo_esrch - trigger ESRCH (No such process)
 */
static void demo_esrch(void)
{
    print_separator("ESRCH: No such process");

    /* Try to send signal 0 (check existence) to a very large PID */
    pid_t unlikely_pid = 999999;
    int ret = kill(unlikely_pid, 0);
    if (ret < 0) {
        printf("  kill(%d, 0) returned: %d\n", unlikely_pid, ret);
        printf("  errno value:  %d (ESRCH=%d)\n", errno, ESRCH);
        printf("  strerror():   %s\n", strerror(errno));
    }
}

/*
 * demo_errno_clobbering - show the errno clobbering pitfall
 *
 * Demonstrates that calling other functions between a failed syscall
 * and checking errno can result in a wrong error message.
 */
static void demo_errno_clobbering(void)
{
    print_separator("Pitfall: errno clobbered by subsequent calls");

    printf("\n  [Incorrect approach - errno may be clobbered]\n");

    int fd = open("/nonexistent_file", O_RDONLY);
    if (fd < 0) {
        int original_errno = errno;

        /* This fprintf might modify errno internally! */
        fprintf(stderr, "  (after fprintf) ");

        printf("  original errno was %d (%s)\n",
               original_errno, strerror(original_errno));
        printf("  current  errno is  %d (%s)\n",
               errno, strerror(errno));

        if (errno != original_errno) {
            printf("  *** errno WAS clobbered! ***\n");
        } else {
            printf("  (errno was not clobbered this time, but it's not guaranteed)\n");
        }
    }

    printf("\n  [Correct approach - save errno immediately]\n");

    fd = open("/nonexistent_file", O_RDONLY);
    if (fd < 0) {
        int saved_errno = errno;    /* IMMEDIATELY save errno */
        fprintf(stderr, "  (safe fprintf) ");
        printf("  saved errno: %d (%s) - always correct!\n",
               saved_errno, strerror(saved_errno));
    }
}

/*
 * demo_perror_vs_strerror - compare perror() and strerror()
 */
static void demo_perror_vs_strerror(void)
{
    print_separator("perror() vs strerror()");

    int fd = open("/nonexistent_file", O_RDONLY);
    if (fd < 0) {
        int saved_errno = errno;

        /* perror: prints to stderr, simple but less flexible */
        printf("  Using perror():\n    ");
        perror("  open(\"/nonexistent_file\")");

        /* strerror: returns string, flexible for formatting */
        printf("  Using strerror():\n");
        printf("    open(\"/nonexistent_file\"): %s (errno=%d)\n",
               strerror(saved_errno), saved_errno);

        /* strerror with more context */
        printf("  Custom format:\n");
        printf("    [ERROR] open() failed for '/nonexistent_file': "
               "%s [errno=%d]\n", strerror(saved_errno), saved_errno);
    }
}

/*
 * demo_all_common_errors - print descriptions of common errno values
 */
static void demo_all_common_errors(void)
{
    print_separator("Common errno values and descriptions");

    static const struct {
        int errnum;
        const char *name;
    } common_errors[] = {
        { EPERM,          "EPERM"          },
        { ENOENT,         "ENOENT"         },
        { ESRCH,          "ESRCH"          },
        { EINTR,          "EINTR"          },
        { EIO,            "EIO"            },
        { ENOMEM,         "ENOMEM"         },
        { EACCES,         "EACCES"         },
        { EEXIST,         "EEXIST"         },
        { EINVAL,         "EINVAL"         },
        { EMFILE,         "EMFILE"         },
        { ENOSPC,         "ENOSPC"         },
        { EPIPE,          "EPIPE"          },
        { EAGAIN,         "EAGAIN"         },
        { ECONNREFUSED,   "ECONNREFUSED"   },
        { ETIMEDOUT,      "ETIMEDOUT"      },
    };

    printf("  %-5s %-18s %s\n", "Value", "Name", "Description");
    printf("  %-5s %-18s %s\n", "-----", "------------------",
           "--------------------------------");

    for (size_t i = 0; i < sizeof(common_errors) / sizeof(common_errors[0]); i++) {
        printf("  %-5d %-18s %s\n",
               common_errors[i].errnum,
               common_errors[i].name,
               strerror(common_errors[i].errnum));
    }
}

int main(void)
{
    printf("============================================\n");
    printf("  errno Demonstration Program\n");
    printf("============================================\n");

    /* Demo 1-6: Trigger various errno values */
    demo_enoent();
    demo_eacces();
    demo_ebadf();
    demo_einval();
    demo_eexist();
    demo_esrch();

    /* Demo 7: Show the errno clobbering pitfall */
    demo_errno_clobbering();

    /* Demo 8: Compare perror() and strerror() */
    demo_perror_vs_strerror();

    /* Demo 9: Print common errno values */
    demo_all_common_errors();

    printf("\n============================================\n");
    printf("  Key Takeaways:\n");
    printf("  1. Always check return values before reading errno.\n");
    printf("  2. Save errno IMMEDIATELY after a failed call.\n");
    printf("  3. errno is thread-local (safe in multi-threaded code).\n");
    printf("  4. Use strerror_r() instead of strerror() in threads.\n");
    printf("  5. pthread functions return error codes directly,\n");
    printf("     NOT through errno.\n");
    printf("============================================\n");

    return EXIT_SUCCESS;
}
