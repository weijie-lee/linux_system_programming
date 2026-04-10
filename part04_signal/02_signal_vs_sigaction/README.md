# 4.2 signal vs sigaction

---

## 概述

`signal()` 是 UNIX 最早的信号注册接口，API 简洁但行为在不同系统上**不一致**。
`sigaction()` 是 POSIX 标准化的替代接口，提供了对信号处理的完全控制。

在严肃的系统编程中，**始终使用 `sigaction()` 代替 `signal()`**。

> **学习目标**：理解 `signal()` 的可移植性问题，掌握 `sigaction()` 的完整用法，
> 包括 `SA_RESTART`、`SA_SIGINFO`、信号掩码等核心特性。

---

## 核心概念

### 1. signal() 的问题

`signal()` 的原型看似简单：

```c
sighandler_t signal(int signum, sighandler_t handler);
```

但存在以下严重问题：

**(a) 语义不一致**

在 System V 风格的系统上，信号处理函数执行一次后会被**自动重置为 SIG_DFL**
（reset-on-delivery）。这意味着：

```c
void handler(int sig) {
    /* After this handler returns, SIGINT reverts to SIG_DFL */
    /* If another SIGINT arrives before we re-register, the process dies */
    signal(sig, handler);  /* must re-register -- race condition! */
}
```

在 BSD 风格的系统上，handler 不会被重置。Linux 的 glibc 实现采用 BSD 语义
（不重置），但**你不能依赖这一点**——不同 libc 实现、不同平台可能不同。

**(b) 无法控制 handler 执行期间的信号掩码**

使用 `signal()` 时，handler 执行期间只有当前信号被自动阻塞（在 BSD 语义下）。
你无法指定 handler 执行期间还需要阻塞哪些其他信号。

**(c) 无法获取信号的详细信息**

`signal()` 的 handler 只接收一个 `int signo` 参数，无法知道：
- 谁发送了信号（sender PID）
- 信号是由 kill() 发送还是由硬件异常产生
- 附加数据（实时信号的 sigval）

**(d) 无法控制 SA_RESTART 行为**

使用 `signal()` 时，被中断的系统调用是否自动重启取决于实现。

### 2. sigaction() 完全解决了这些问题

```c
#include <signal.h>

struct sigaction {
    void     (*sa_handler)(int);           /* simple handler */
    void     (*sa_sigaction)(int, siginfo_t *, void *);  /* detailed handler */
    sigset_t   sa_mask;     /* signals to block during handler */
    int        sa_flags;    /* behavior flags */
    void     (*sa_restorer)(void);  /* internal, do not use */
};

int sigaction(int signum, const struct sigaction *act,
              struct sigaction *oldact);
```

### 3. 关键 sa_flags

| 标志 | 作用 |
|------|------|
| `SA_SIGINFO` | 使用 `sa_sigaction` 而非 `sa_handler`，获取详细信号信息 |
| `SA_RESTART` | 被信号中断的系统调用自动重启（不返回 EINTR） |
| `SA_NOCLDSTOP` | SIGCHLD：子进程**停止**时不通知父进程（仅在退出时通知） |
| `SA_NOCLDWAIT` | SIGCHLD：子进程退出时自动回收，不产生僵尸进程 |
| `SA_NODEFER` | handler 执行期间**不**自动阻塞当前信号（允许信号嵌套） |
| `SA_RESETHAND` | handler 执行一次后重置为 SIG_DFL（模拟 System V 行为） |
| `SA_ONSTACK` | 在备用信号栈（sigaltstack）上执行 handler |

### 4. SA_SIGINFO 和 siginfo_t

使用 `SA_SIGINFO` 标志时，handler 签名变为：

```c
void handler(int signo, siginfo_t *info, void *ucontext);
```

`siginfo_t` 提供丰富的信号来源信息：

```c
typedef struct {
    int      si_signo;   /* signal number */
    int      si_errno;   /* errno value (if applicable) */
    int      si_code;    /* signal code (HOW it was generated) */
    pid_t    si_pid;     /* sender PID (for kill/sigqueue) */
    uid_t    si_uid;     /* sender real UID */
    int      si_status;  /* exit status (SIGCHLD) */
    void    *si_addr;    /* fault address (SIGSEGV, SIGBUS) */
    union sigval si_value; /* data from sigqueue() */
    /* ... more fields ... */
} siginfo_t;
```

常用 `si_code` 值：

| si_code | 含义 |
|---------|------|
| `SI_USER` | 由 kill() 或 raise() 发送 |
| `SI_KERNEL` | 由内核发送 |
| `SI_QUEUE` | 由 sigqueue() 发送（携带数据） |
| `SI_TIMER` | 由 POSIX 定时器发送 |
| `SI_MESGQ` | 消息队列状态变化 |
| `CLD_EXITED` | SIGCHLD: 子进程正常退出 |
| `CLD_KILLED` | SIGCHLD: 子进程被信号杀死 |
| `SEGV_MAPERR` | SIGSEGV: 地址未映射 |
| `SEGV_ACCERR` | SIGSEGV: 权限错误 |

### 5. sa_mask — handler 执行期间的信号掩码

`sa_mask` 指定在 handler 执行期间**额外阻塞**的信号集合。当前信号默认
会被阻塞（除非设置了 `SA_NODEFER`），`sa_mask` 用于阻塞其他信号：

```c
struct sigaction sa;
sa.sa_handler = my_handler;
sigemptyset(&sa.sa_mask);
sigaddset(&sa.sa_mask, SIGUSR2);  /* also block SIGUSR2 during handler */
sa.sa_flags = 0;
sigaction(SIGUSR1, &sa, NULL);
```

handler 返回后，信号掩码自动恢复到调用前的状态。

---

## signal() vs sigaction() 对比

```
  signal()                          sigaction()
  ========                          ===========

  ┌──────────────┐                  ┌──────────────────┐
  │ 简洁 API     │                  │ 完全可控         │
  │ 一行代码     │                  │ 需要填充结构体   │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ 语义不一致   │                  │ POSIX 标准化     │
  │ SysV vs BSD  │                  │ 行为明确可预测   │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ 无信号掩码   │                  │ sa_mask 精确控制 │
  │ 控制         │                  │ handler 期间阻塞 │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ 只有 signo   │                  │ SA_SIGINFO       │
  │ 信息匮乏    │                  │ 获取 sender PID  │
  │              │                  │ 错误地址等       │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ SA_RESTART   │                  │ SA_RESTART       │
  │ 不可控      │                  │ 显式设置         │
  └──────────────┘                  └──────────────────┘

  结论：生产代码中始终使用 sigaction()
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `signal_handler.c` | 使用 signal() 接口，展示其局限性 |
| `sigaction_demo.c` | 使用 sigaction() + SA_SIGINFO，获取详细信号信息 |

编译方式：

```bash
make
./signal_handler
./sigaction_demo
make clean
```

---

## 常见陷阱

### 1. 混用 signal() 和 sigaction()

不要对同一信号混用两种接口。`signal()` 的实现可能依赖 `sigaction()`，
但内部细节因系统而异。

### 2. 忘记初始化 sa_mask

```c
struct sigaction sa;
sa.sa_handler = handler;
/* BUG: sa_mask contains garbage! */
sa.sa_flags = 0;
sigaction(SIGINT, &sa, NULL);
```

**必须**调用 `sigemptyset(&sa.sa_mask)` 或 `sigfillset(&sa.sa_mask)`。
或者使用 `memset(&sa, 0, sizeof(sa))` 将整个结构体清零。

### 3. 误解 SA_RESTART

`SA_RESTART` 不是对所有系统调用都有效。例如以下调用即使设置了 SA_RESTART
也不会自动重启：
- `select()` / `poll()` / `epoll_wait()`
- `sleep()` / `usleep()` / `nanosleep()`
- `connect()` (非阻塞)
- `semop()` (带超时)

### 4. SA_SIGINFO handler 中使用 sa_handler

如果设置了 `SA_SIGINFO`，必须用 `sa_sigaction` 字段，而不是 `sa_handler`：

```c
struct sigaction sa;
sa.sa_flags = SA_SIGINFO;
sa.sa_sigaction = detailed_handler;  /* correct */
/* sa.sa_handler = simple_handler;   -- WRONG with SA_SIGINFO */
```

`sa_handler` 和 `sa_sigaction` 可能是 union 的成员，设置错误的字段会导致
未定义行为。

---

## 面试高频题

1. **为什么不推荐使用 signal()？** — 语义不可移植（SysV 重置 vs BSD 不重置），
   无法控制信号掩码和 SA_RESTART，无法获取信号详细信息。

2. **SA_RESTART 的作用是什么？哪些系统调用不受其影响？** —
   被信号中断的"慢"系统调用自动重启。select/poll/sleep 等不会自动重启。

3. **如何获取发送信号的进程 PID？** — 使用 `sigaction()` + `SA_SIGINFO`，
   在 handler 的 `siginfo_t *info` 参数中读取 `info->si_pid`。

4. **SA_NOCLDWAIT 的作用？** — 设置后子进程退出时内核自动回收，不产生僵尸进程，
   也不发送 SIGCHLD（或发送但不需要 wait）。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| signal() 问题 | 语义不可移植、无掩码控制、无详细信息 |
| sigaction() 优势 | POSIX 标准、完全可控、SA_SIGINFO |
| sa_mask | handler 执行期间额外阻塞的信号集 |
| SA_RESTART | 被中断的慢系统调用自动重启（部分有效） |
| SA_SIGINFO | 启用三参数 handler，获取 siginfo_t |
| siginfo_t | 包含 sender PID、si_code、错误地址等 |
| 最佳实践 | 生产代码始终使用 sigaction() |

---

## 练习题

1. 使用 `sigaction()` 注册 `SIGINT` 处理函数，在 `sa_mask` 中添加 `SIGUSR1`。
   在 handler 中 sleep 5 秒，期间从另一终端发送 `SIGUSR1`，验证 `SIGUSR1`
   是否被阻塞到 handler 返回后才递送。

2. 使用 `SA_SIGINFO` 编写一个信号处理函数，打印出信号来源
   （`si_pid`、`si_uid`、`si_code`）。从不同终端用不同用户发送信号，
   观察输出差异。

3. 编写两个版本的程序：一个使用 `SA_RESTART`，一个不使用。两者都在信号处理中
   什么都不做（空 handler）。主程序中调用 `read(STDIN_FILENO, ...)`，
   从另一终端发送信号，比较两者的行为差异。

4. 实现一个可移植的 `signal()` 封装函数 `Signal()`，内部使用 `sigaction()` 实现，
   提供 BSD 语义（不重置、自动重启）。
