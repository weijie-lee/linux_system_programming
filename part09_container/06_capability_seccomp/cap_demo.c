/*
 * cap_demo.c - Demonstrate Linux capabilities
 *
 * Reads and displays the current process capabilities using the raw
 * kernel interface (/proc/self/status and prctl()), without requiring
 * the libcap library.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o cap_demo cap_demo.c
 *
 * Usage:
 *   ./cap_demo           # Run as normal user (few capabilities)
 *   sudo ./cap_demo      # Run as root (all capabilities)
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/types.h>
#include <unistd.h>
#include <linux/capability.h>   /* CAP_* constants, struct __user_cap_* */
#include <sys/syscall.h>        /* SYS_capget, SYS_capset */

/* ------------------------------------------------------------------
 * Capability number -> name mapping
 *
 * The kernel header defines CAP_* constants (integers 0..40+).
 * We provide a lookup table for the commonly used ones.
 * ------------------------------------------------------------------ */

struct cap_entry {
    int   num;
    const char *name;
};

static const struct cap_entry cap_table[] = {
    {  0, "CAP_CHOWN"            },
    {  1, "CAP_DAC_OVERRIDE"     },
    {  2, "CAP_DAC_READ_SEARCH"  },
    {  3, "CAP_FOWNER"           },
    {  4, "CAP_FSETID"           },
    {  5, "CAP_KILL"             },
    {  6, "CAP_SETGID"           },
    {  7, "CAP_SETUID"           },
    {  8, "CAP_SETPCAP"          },
    {  9, "CAP_LINUX_IMMUTABLE"  },
    { 10, "CAP_NET_BIND_SERVICE" },
    { 11, "CAP_NET_BROADCAST"    },
    { 12, "CAP_NET_ADMIN"        },
    { 13, "CAP_NET_RAW"          },
    { 14, "CAP_IPC_LOCK"         },
    { 15, "CAP_IPC_OWNER"        },
    { 16, "CAP_SYS_MODULE"       },
    { 17, "CAP_SYS_RAWIO"        },
    { 18, "CAP_SYS_CHROOT"       },
    { 19, "CAP_SYS_PTRACE"       },
    { 20, "CAP_SYS_PACCT"        },
    { 21, "CAP_SYS_ADMIN"        },
    { 22, "CAP_SYS_BOOT"         },
    { 23, "CAP_SYS_NICE"         },
    { 24, "CAP_SYS_RESOURCE"     },
    { 25, "CAP_SYS_TIME"         },
    { 26, "CAP_SYS_TTY_CONFIG"   },
    { 27, "CAP_MKNOD"            },
    { 28, "CAP_LEASE"            },
    { 29, "CAP_AUDIT_WRITE"      },
    { 30, "CAP_AUDIT_CONTROL"    },
    { 31, "CAP_SETFCAP"          },
    { 36, "CAP_BLOCK_SUSPEND"    },
    { 37, "CAP_AUDIT_READ"       },
    { 38, "CAP_PERFMON"          },
    { 39, "CAP_BPF"              },
    { 40, "CAP_CHECKPOINT_RESTORE"},
};
#define NUM_CAP_ENTRIES ((int)(sizeof(cap_table) / sizeof(cap_table[0])))

static const char *cap_name(int cap_num)
{
    for (int i = 0; i < NUM_CAP_ENTRIES; i++) {
        if (cap_table[i].num == cap_num)
            return cap_table[i].name;
    }
    return NULL;
}

/* ------------------------------------------------------------------
 * Raw capget/capset wrappers using syscall()
 *
 * The kernel interface uses a header + data pair.  Since Linux 2.6.25
 * (capability version 3 / _LINUX_CAPABILITY_VERSION_3), the data
 * structure uses two __u32 words for each of effective/permitted/
 * inheritable, supporting up to 64 capabilities.
 * ------------------------------------------------------------------ */

/* _LINUX_CAPABILITY_VERSION_3 = 0x20080522 */
#ifndef _LINUX_CAPABILITY_VERSION_3
#define _LINUX_CAPABILITY_VERSION_3 0x20080522
#endif

struct kern_cap_header {
    __u32 version;
    int   pid;
};

struct kern_cap_data {
    __u32 effective;
    __u32 permitted;
    __u32 inheritable;
};

/* capget() returns two data words for v3 (caps 0..31 and 32..63) */
static int my_capget(struct kern_cap_header *hdr, struct kern_cap_data data[2])
{
    return (int)syscall(SYS_capget, hdr, data);
}

static int my_capset(struct kern_cap_header *hdr, struct kern_cap_data data[2])
{
    return (int)syscall(SYS_capset, hdr, data);
}

/* Check if a capability bit is set in the two-word bitmask */
static int cap_is_set(const struct kern_cap_data data[2], int cap_num)
{
    if (cap_num < 0) return 0;
    if (cap_num < 32)
        return (data[0].effective >> cap_num) & 1;
    else if (cap_num < 64)
        return (data[1].effective >> (cap_num - 32)) & 1;
    return 0;
}

static int cap_permitted_is_set(const struct kern_cap_data data[2], int cap_num)
{
    if (cap_num < 0) return 0;
    if (cap_num < 32)
        return (data[0].permitted >> cap_num) & 1;
    else if (cap_num < 64)
        return (data[1].permitted >> (cap_num - 32)) & 1;
    return 0;
}

static int cap_inheritable_is_set(const struct kern_cap_data data[2], int cap_num)
{
    if (cap_num < 0) return 0;
    if (cap_num < 32)
        return (data[0].inheritable >> cap_num) & 1;
    else if (cap_num < 64)
        return (data[1].inheritable >> (cap_num - 32)) & 1;
    return 0;
}

/* ------------------------------------------------------------------
 * Display all capabilities for the current process
 * ------------------------------------------------------------------ */
static void show_capabilities(const char *label)
{
    printf("--- %s ---\n", label);

    struct kern_cap_header hdr = {
        .version = _LINUX_CAPABILITY_VERSION_3,
        .pid     = 0,  /* 0 = current process */
    };
    struct kern_cap_data data[2];
    memset(data, 0, sizeof(data));

    if (my_capget(&hdr, data) < 0) {
        perror("capget");
        return;
    }

    printf("Raw capability words:\n");
    printf("  Effective:   0x%08x %08x\n", data[1].effective, data[0].effective);
    printf("  Permitted:   0x%08x %08x\n", data[1].permitted, data[0].permitted);
    printf("  Inheritable: 0x%08x %08x\n", data[1].inheritable, data[0].inheritable);

    /* Check individual capabilities of interest */
    printf("\nIndividual capability check:\n");

    const int check_caps[] = {
        CAP_NET_RAW,
        CAP_NET_BIND_SERVICE,
        CAP_NET_ADMIN,
        CAP_SYS_ADMIN,
        CAP_SYS_PTRACE,
        CAP_DAC_OVERRIDE,
        CAP_SETUID,
        CAP_SETGID,
        CAP_KILL,
        CAP_CHOWN,
    };
    int num_caps = (int)(sizeof(check_caps) / sizeof(check_caps[0]));

    for (int i = 0; i < num_caps; i++) {
        const char *name = cap_name(check_caps[i]);
        printf("  %-24s  Eff=%s  Perm=%s  Inh=%s\n",
               name ? name : "???",
               cap_is_set(data, check_caps[i])             ? "yes" : "no ",
               cap_permitted_is_set(data, check_caps[i])   ? "yes" : "no ",
               cap_inheritable_is_set(data, check_caps[i]) ? "yes" : "no ");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show raw capability values from /proc/self/status
 * ------------------------------------------------------------------ */
static void show_proc_caps(void)
{
    printf("--- /proc/self/status capability fields ---\n");

    FILE *fp = fopen("/proc/self/status", "r");
    if (!fp) {
        perror("fopen /proc/self/status");
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "Cap", 3) == 0) {
            printf("  %s", line);
        }
    }
    fclose(fp);
    printf("\n");
}

/* ------------------------------------------------------------------
 * Demonstrate dropping capabilities
 *
 * Uses the raw capset() syscall to clear specific capability bits
 * from the effective and permitted sets.
 * ------------------------------------------------------------------ */
static void demo_drop_capabilities(void)
{
    printf("--- Dropping capabilities ---\n");

    if (geteuid() != 0) {
        printf("Not running as root. Skipping drop demo.\n");
        printf("(Run with sudo to see capability dropping in action.)\n\n");
        return;
    }

    struct kern_cap_header hdr = {
        .version = _LINUX_CAPABILITY_VERSION_3,
        .pid     = 0,
    };
    struct kern_cap_data data[2];
    memset(data, 0, sizeof(data));

    if (my_capget(&hdr, data) < 0) {
        perror("capget");
        return;
    }

    /* Drop CAP_NET_RAW (13) and CAP_SYS_PTRACE (19) from both
     * effective and permitted sets. Both are in the first word (< 32). */
    printf("Dropping CAP_NET_RAW and CAP_SYS_PTRACE...\n");

    __u32 drop_mask = (1U << CAP_NET_RAW) | (1U << CAP_SYS_PTRACE);

    data[0].effective   &= ~drop_mask;
    data[0].permitted   &= ~drop_mask;

    /* Reset the header version (kernel may have changed it in capget) */
    hdr.version = _LINUX_CAPABILITY_VERSION_3;
    hdr.pid     = 0;

    if (my_capset(&hdr, data) < 0) {
        perror("capset");
        return;
    }

    printf("Capabilities dropped successfully.\n\n");

    /* Show the result */
    show_capabilities("After dropping CAP_NET_RAW and CAP_SYS_PTRACE");
}

/* ------------------------------------------------------------------
 * Demonstrate the no_new_privs bit
 * ------------------------------------------------------------------ */
static void demo_no_new_privs(void)
{
    printf("--- no_new_privs bit ---\n");

    /* Check current state */
    int nnp = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0);
    printf("Current no_new_privs: %d\n", nnp);

    /* Set the no_new_privs bit.
     * Once set, it cannot be unset. It ensures that:
     * 1. execve() won't grant new privileges (no setuid/setgid)
     * 2. Required for unprivileged seccomp filter installation */
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0) {
        printf("Set no_new_privs = 1\n");
        printf("Effect: execve() will not honor setuid/setgid bits.\n");
        printf("This bit is irreversible and inherited across fork/exec.\n");
    } else {
        perror("prctl PR_SET_NO_NEW_PRIVS");
    }

    nnp = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0);
    printf("After setting: no_new_privs = %d\n\n", nnp);
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Linux Capabilities Demo ===\n");
    printf("PID: %d, UID: %d, EUID: %d\n\n", getpid(), getuid(), geteuid());

    /* Show raw /proc values */
    show_proc_caps();

    /* Show parsed capabilities using raw capget() syscall */
    show_capabilities("Current capabilities");

    /* Demonstrate the no_new_privs bit */
    demo_no_new_privs();

    /* Demonstrate dropping capabilities */
    demo_drop_capabilities();

    printf("=== Demo Complete ===\n");
    printf("Key takeaways:\n");
    printf("  1. Capabilities split root power into ~40 distinct privileges\n");
    printf("  2. Processes can drop capabilities they don't need\n");
    printf("  3. Containers typically run with a reduced capability set\n");
    printf("  4. no_new_privs prevents privilege escalation via setuid\n");

    return EXIT_SUCCESS;
}
