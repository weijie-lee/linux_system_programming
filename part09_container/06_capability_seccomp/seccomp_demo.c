/*
 * seccomp_demo.c - Demonstrate seccomp-bpf syscall filtering
 *
 * Sets up a seccomp BPF filter that blocks certain system calls
 * (e.g., blocks execve to prevent spawning new processes),
 * then demonstrates the filter in action.
 *
 * This version uses the raw seccomp()/prctl() interface and BPF
 * filters directly, without requiring the libseccomp library.
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o seccomp_demo seccomp_demo.c
 *
 * Usage:
 *   ./seccomp_demo
 */

#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* BPF / seccomp headers from the kernel */
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <linux/audit.h>

/* ------------------------------------------------------------------
 * Architecture detection for seccomp BPF filters
 *
 * seccomp BPF operates on the seccomp_data structure which contains
 * the syscall number and architecture.  We must check the architecture
 * to prevent bypass via the x32 ABI on x86-64.
 * ------------------------------------------------------------------ */
#if defined(__x86_64__)
#define AUDIT_ARCH_CURRENT AUDIT_ARCH_X86_64
#elif defined(__i386__)
#define AUDIT_ARCH_CURRENT AUDIT_ARCH_I386
#elif defined(__aarch64__)
#define AUDIT_ARCH_CURRENT AUDIT_ARCH_AARCH64
#elif defined(__arm__)
#define AUDIT_ARCH_CURRENT AUDIT_ARCH_ARM
#else
#error "Unsupported architecture for this seccomp demo"
#endif

/* ------------------------------------------------------------------
 * Helper: install a seccomp-bpf filter via prctl/seccomp syscall
 *
 * The kernel's seccomp BPF filter operates on struct seccomp_data:
 *   struct seccomp_data {
 *       int   nr;          // syscall number
 *       __u32 arch;        // architecture (AUDIT_ARCH_*)
 *       __u64 instruction_pointer;
 *       __u64 args[6];     // syscall arguments
 *   };
 * ------------------------------------------------------------------ */
static int install_filter(struct sock_filter *filter, unsigned short len)
{
    struct sock_fprog prog = {
        .len    = len,
        .filter = filter,
    };

    /* Try seccomp() syscall first (Linux 3.17+), fall back to prctl */
    if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog) == 0)
        return 0;

    /* Fallback: prctl (works on older kernels, Linux 3.5+) */
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) == 0)
        return 0;

    perror("seccomp install filter");
    return -1;
}

/* ------------------------------------------------------------------
 * BPF macros for readability
 *
 * These are standard BPF instructions used in seccomp filters.
 * ------------------------------------------------------------------ */

/* Load the syscall architecture into the accumulator */
#define BPF_LOAD_ARCH \
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, \
             offsetof(struct seccomp_data, arch))

/* Load the syscall number into the accumulator */
#define BPF_LOAD_SYSCALL_NR \
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, \
             offsetof(struct seccomp_data, nr))

/* Return a seccomp action */
#define BPF_RETURN(action) \
    BPF_STMT(BPF_RET | BPF_K, (action))

/* Jump if accumulator == value: true -> jt instructions ahead, false -> jf */
#define BPF_JUMP_EQ(value, jt, jf) \
    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (value), (jt), (jf))

/* ------------------------------------------------------------------
 * Demo 1: Block execve() - prevent spawning new processes
 *
 * Filter logic (BPF):
 *   1. Check architecture (reject if wrong)
 *   2. Load syscall number
 *   3. If nr == __NR_execve  -> return ERRNO(EPERM)
 *   4. If nr == __NR_execveat -> return ERRNO(EPERM)
 *   5. Otherwise -> ALLOW
 * ------------------------------------------------------------------ */
static void demo_block_execve(void)
{
    printf("--- Demo 1: Block execve() with seccomp ---\n\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child process: install seccomp filter, then try execve */

        /* Step 1: Set no_new_privs (required for unprivileged seccomp) */
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
            perror("prctl(NO_NEW_PRIVS)");
            _exit(EXIT_FAILURE);
        }

        /* Step 2: Build the BPF filter */
        struct sock_filter filter[] = {
            /* [0] Load architecture */
            BPF_LOAD_ARCH,
            /* [1] Check architecture: if correct, skip to [3] */
            BPF_JUMP_EQ(AUDIT_ARCH_CURRENT, 1, 0),
            /* [2] Wrong architecture: kill */
            BPF_RETURN(SECCOMP_RET_KILL),
            /* [3] Load syscall number */
            BPF_LOAD_SYSCALL_NR,
            /* [4] Check execve: if match, jump to [7] (return ERRNO) */
            BPF_JUMP_EQ(__NR_execve, 3, 0),
            /* [5] Check execveat: if match, jump to [7] */
            BPF_JUMP_EQ(__NR_execveat, 2, 0),
            /* [6] Default: allow */
            BPF_RETURN(SECCOMP_RET_ALLOW),
            /* [7] Blocked: return EPERM */
            BPF_RETURN(SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)),
            /* [8] Blocked (execveat also lands here via fall-through path) */
            BPF_RETURN(SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)),
        };

        /* Step 3: Install the filter */
        if (install_filter(filter, (unsigned short)(sizeof(filter) / sizeof(filter[0]))) < 0) {
            _exit(EXIT_FAILURE);
        }

        printf("[Child ] seccomp filter installed: execve blocked.\n");
        printf("[Child ] Trying to exec /bin/ls...\n");

        /* Step 4: Try to exec - should fail with EPERM */
        char *const argv[] = { "/bin/ls", NULL };
        char *const envp[] = { NULL };
        int ret = execve("/bin/ls", argv, envp);

        /* If we reach here, execve was blocked */
        printf("[Child ] execve returned %d, errno=%d (%s)\n",
               ret, errno, strerror(errno));
        printf("[Child ] execve was successfully blocked by seccomp!\n");

        /* Normal operations still work */
        printf("[Child ] write() still works (allowed by filter).\n");
        printf("[Child ] getpid() = %d (still works).\n", getpid());

        _exit(EXIT_SUCCESS);
    }

    /* Parent: wait for child */
    int status;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) {
        printf("[Parent] Child exited with status %d\n\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[Parent] Child killed by signal %d\n\n", WTERMSIG(status));
    }
}

/* ------------------------------------------------------------------
 * Demo 2: Kill process on forbidden syscall (stricter policy)
 *
 * Filter: if syscall is chmod/fchmod/fchmodat -> KILL
 *         otherwise -> ALLOW
 * ------------------------------------------------------------------ */
static void demo_kill_on_forbidden(void)
{
    printf("--- Demo 2: Kill process on forbidden syscall ---\n\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        /* Child: install a filter that kills on chmod */
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
            perror("prctl");
            _exit(EXIT_FAILURE);
        }

        struct sock_filter filter[] = {
            BPF_LOAD_ARCH,
            BPF_JUMP_EQ(AUDIT_ARCH_CURRENT, 1, 0),
            BPF_RETURN(SECCOMP_RET_KILL),
            BPF_LOAD_SYSCALL_NR,
#ifdef __NR_chmod
            BPF_JUMP_EQ(__NR_chmod, 3, 0),
#else
            /* Some architectures (e.g., aarch64) don't have chmod;
             * they only have fchmodat.  Use a no-match jump. */
            BPF_JUMP_EQ(0xFFFFFFFF, 3, 0),
#endif
            BPF_JUMP_EQ(__NR_fchmod, 2, 0),
            BPF_JUMP_EQ(__NR_fchmodat, 1, 0),
            BPF_RETURN(SECCOMP_RET_ALLOW),
            BPF_RETURN(SECCOMP_RET_KILL),
        };

        if (install_filter(filter, (unsigned short)(sizeof(filter) / sizeof(filter[0]))) < 0) {
            _exit(EXIT_FAILURE);
        }

        printf("[Child ] seccomp filter: chmod/fchmod -> KILL\n");
        printf("[Child ] Calling chmod(\"/tmp\", 0755)...\n");

        /* This should kill the process */
        chmod("/tmp", 0755);

        /* Should not reach here */
        printf("[Child ] This should not be printed!\n");
        _exit(EXIT_SUCCESS);
    }

    int status;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status)) {
        int sig = WTERMSIG(status);
        printf("[Parent] Child killed by signal %d (%s)\n",
               sig, strsignal(sig));
        if (sig == SIGSYS) {
            printf("[Parent] SIGSYS = seccomp violation! Filter worked.\n");
        }
    } else if (WIFEXITED(status)) {
        printf("[Parent] Child exited with status %d\n", WEXITSTATUS(status));
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Demo 3: Whitelist mode (deny by default, allow only specific syscalls)
 *
 * Default action: KILL.  We whitelist only the syscalls needed for
 * a simple printf + getpid + exit program.
 * ------------------------------------------------------------------ */
static void demo_whitelist(void)
{
    printf("--- Demo 3: Whitelist mode (strict) ---\n\n");

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
            _exit(EXIT_FAILURE);
        }

        /* Whitelist: only allow these syscalls, kill on anything else.
         *
         * Building a whitelist in raw BPF requires a jump chain:
         *   load nr -> if nr == X, allow -> if nr == Y, allow -> ... -> kill
         *
         * We list the allowed syscalls and count them to compute
         * the jump offsets. */
        int allowed[] = {
            __NR_read,
            __NR_write,
            __NR_close,
            __NR_fstat,
            __NR_exit_group,
            __NR_brk,
            __NR_mmap,
            __NR_munmap,
            __NR_getpid,
            __NR_ioctl,
#ifdef __NR_newfstatat
            __NR_newfstatat,
#endif
            __NR_writev,
            __NR_getrandom,
#ifdef __NR_rseq
            __NR_rseq,
#endif
        };
        int num_allowed = (int)(sizeof(allowed) / sizeof(allowed[0]));

        /* Build filter dynamically:
         *   [0]          LOAD_ARCH
         *   [1]          check arch (jump over kill if ok)
         *   [2]          KILL (wrong arch)
         *   [3]          LOAD_SYSCALL_NR
         *   [4..4+N-1]   JEQ allowed[i] -> ALLOW (jump to allow instruction)
         *   [4+N]        KILL (default)
         *   [4+N+1]      ALLOW
         */
        int total = 4 + num_allowed + 2;  /* header(4) + checks(N) + kill + allow */
        struct sock_filter *filter = malloc(total * sizeof(struct sock_filter));
        if (!filter) _exit(EXIT_FAILURE);

        int idx = 0;
        /* [0] Load architecture */
        filter[idx++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                                     offsetof(struct seccomp_data, arch));
        /* [1] Check arch */
        filter[idx++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                                     AUDIT_ARCH_CURRENT, 1, 0);
        /* [2] Kill on wrong arch */
        filter[idx++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL);
        /* [3] Load syscall number */
        filter[idx++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                                                     offsetof(struct seccomp_data, nr));

        /* [4..4+N-1] Check each allowed syscall */
        int allow_idx = 4 + num_allowed + 1;  /* index of ALLOW instruction */
        int kill_idx  = 4 + num_allowed;       /* index of KILL instruction */

        for (int i = 0; i < num_allowed; i++) {
            int cur = 4 + i;
            /* If match: jump to allow_idx.  If no match: fall through (jf=0). */
            int jt = allow_idx - cur - 1;
            filter[idx++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                                                         (unsigned int)allowed[i], jt, 0);
            (void)kill_idx;
        }

        /* [4+N] Default: kill */
        filter[idx++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL);
        /* [4+N+1] Allow */
        filter[idx++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);

        struct sock_fprog prog = {
            .len    = (unsigned short)idx,
            .filter = filter,
        };

        if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog) < 0) {
            if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog) < 0) {
                perror("seccomp filter install");
                free(filter);
                _exit(EXIT_FAILURE);
            }
        }
        free(filter);

        /* These should work (whitelisted) */
        printf("[Child ] Whitelist mode active. Only essential syscalls allowed.\n");
        printf("[Child ] write() works: PID=%d\n", getpid());

        /* Any non-whitelisted syscall would kill the process.
         * We intentionally exit normally here to show the whitelist works. */
        printf("[Child ] Exiting normally (exit_group is whitelisted).\n");

        _exit(EXIT_SUCCESS);
    }

    int status;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) {
        printf("[Parent] Child exited with status %d (whitelist worked)\n",
               WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[Parent] Child killed by signal %d (%s)\n",
               WTERMSIG(status), strsignal(WTERMSIG(status)));
        printf("[Parent] Hint: may need to add more syscalls to whitelist.\n");
    }
    printf("\n");
}

/* ------------------------------------------------------------------
 * Show current seccomp status
 * ------------------------------------------------------------------ */
static void show_seccomp_status(void)
{
    printf("--- Current seccomp status ---\n");

    FILE *fp = fopen("/proc/self/status", "r");
    if (!fp) {
        perror("fopen");
        return;
    }

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, "Seccomp", 7) == 0 ||
            strncmp(line, "NoNewPrivs", 10) == 0) {
            printf("  %s", line);
        }
    }
    fclose(fp);

    /* Seccomp values: 0=disabled, 1=strict, 2=filter */
    printf("  (Seccomp: 0=disabled, 1=strict, 2=filter)\n\n");
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== seccomp-bpf Demo ===\n");
    printf("PID: %d\n\n", getpid());

    show_seccomp_status();

    demo_block_execve();
    demo_kill_on_forbidden();
    demo_whitelist();

    printf("=== Demo Complete ===\n");
    printf("Key takeaways:\n");
    printf("  1. seccomp-bpf can block specific syscalls (EPERM or KILL)\n");
    printf("  2. Whitelist mode: deny-by-default, allow only needed syscalls\n");
    printf("  3. Docker uses seccomp to restrict container syscalls\n");
    printf("  4. no_new_privs is required for unprivileged seccomp\n");

    return EXIT_SUCCESS;
}
