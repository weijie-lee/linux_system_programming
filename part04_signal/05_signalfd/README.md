# 4.5 signalfd

---

## 概述

传统信号处理使用异步回调（signal handler），这带来了一系列问题：
可重入限制、与主循环的同步、EINTR 处理等。

Linux 2.6.22 引入了 `signalfd()`，允许通过**文件描述符**同步读取信号。
这意味着信号可以像 I/O 事件一样被 `select()`/`poll()`/`epoll()` 监控，
完美融入事件驱动的程序架构。

> **学习目标**：掌握 signalfd 的使用方法，理解其与传统信号处理的优势对比，
> 学会将 signalfd 集成到 epoll 事件循环中。

---

## 核心概念

### 1. 动机：为什么需要 signalfd

传统信号处理的痛点：

| 问题 | 说明 |
|------|------|
| 异步执行 | handler 在任意时刻中断主程序流 |
| 可重入限制 | handler 中只能调用 async-signal-safe 函数 |
| EINTR | 信号中断系统调用，需要重试循环 |
| 与主循环不协调 | handler 设置标志，主循环轮询——丑陋且易错 |
| self-pipe trick | 传统解决方案：handler 写 pipe，epoll 监控 pipe——间接且低效 |

`signalfd()` 将信号转化为文件描述符上的 I/O 事件：

```
传统方式：
  信号 → handler（异步）→ 设置标志 → 主循环检查标志

signalfd 方式：
  信号 → 文件描述符可读 → read() 获取信号信息 → 同步处理
```

### 2. signalfd() API

```c
#include <sys/signalfd.h>

int signalfd(int fd, const sigset_t *mask, int flags);
```

| 参数 | 说明 |
|------|------|
| `fd` | `-1` 创建新 fd；或已有的 signalfd（修改监控的信号集） |
| `mask` | 要监控的信号集合 |
| `flags` | `SFD_NONBLOCK`（非阻塞）、`SFD_CLOEXEC`（exec 时关闭） |
| 返回值 | 成功返回文件描述符，失败返回 -1 |

### 3. 使用步骤

```
  ┌───────────────────────────────────────┐
  │ Step 1: 创建信号集合                    │
  │         sigemptyset(&mask);            │
  │         sigaddset(&mask, SIGINT);      │
  │         sigaddset(&mask, SIGUSR1);     │
  └──────────────────┬────────────────────┘
                     │
                     ▼
  ┌───────────────────────────────────────┐
  │ Step 2: 阻塞这些信号                   │
  │         sigprocmask(SIG_BLOCK,         │
  │                     &mask, NULL);      │
  │                                        │
  │   ⚠️  必须阻塞！否则信号可能被         │
  │      默认 handler 处理，不到达 fd      │
  └──────────────────┬────────────────────┘
                     │
                     ▼
  ┌───────────────────────────────────────┐
  │ Step 3: 创建 signalfd                  │
  │         sfd = signalfd(-1, &mask, 0); │
  └──────────────────┬────────────────────┘
                     │
                     ▼
  ┌───────────────────────────────────────┐
  │ Step 4: 读取信号                       │
  │         read(sfd, &info, sizeof(info))│
  │         info 是 signalfd_siginfo 结构  │
  │                                        │
  │   可以用 epoll 监控 sfd 的可读事件     │
  └───────────────────────────────────────┘
```

### 4. struct signalfd_siginfo

`read()` 从 signalfd 读取的每个信号信息是一个固定大小的结构体：

```c
struct signalfd_siginfo {
    uint32_t ssi_signo;    /* signal number */
    int32_t  ssi_errno;    /* error number (unused) */
    int32_t  ssi_code;     /* signal code (SI_USER, SI_KERNEL, ...) */
    uint32_t ssi_pid;      /* sender PID */
    uint32_t ssi_uid;      /* sender real UID */
    int32_t  ssi_fd;       /* file descriptor (SIGIO) */
    uint32_t ssi_tid;      /* kernel timer ID (SIGALRM) */
    uint32_t ssi_band;     /* band event (SIGPOLL) */
    uint32_t ssi_overrun;  /* POSIX timer overrun count */
    uint32_t ssi_trapno;   /* trap number */
    int32_t  ssi_status;   /* exit status or signal (SIGCHLD) */
    int32_t  ssi_int;      /* integer sent by sigqueue() */
    uint64_t ssi_ptr;      /* pointer sent by sigqueue() */
    /* ... padding to 128 bytes ... */
};
```

每次 `read()` 必须提供至少 `sizeof(struct signalfd_siginfo)` 字节的缓冲区。
可以一次读取多个信号（缓冲区足够大时）。

### 5. 与 epoll 集成

signalfd 最强大的用法是与 epoll 集成，将信号统一到事件循环中：

```c
/* Add signalfd to epoll */
struct epoll_event ev;
ev.events = EPOLLIN;
ev.data.fd = sfd;
epoll_ctl(epfd, EPOLL_CTL_ADD, sfd, &ev);

/* Event loop handles both I/O and signals uniformly */
while (1) {
    int nfds = epoll_wait(epfd, events, MAX_EVENTS, -1);
    for (int i = 0; i < nfds; i++) {
        if (events[i].data.fd == sfd) {
            /* Signal arrived — handle synchronously */
            struct signalfd_siginfo info;
            read(sfd, &info, sizeof(info));
            handle_signal(info.ssi_signo);
        } else if (events[i].data.fd == listen_fd) {
            /* New connection */
            accept(...);
        } else {
            /* Data available */
            read(...);
        }
    }
}
```

### 6. signalfd vs 传统方式对比

```
  传统方式                              signalfd
  ========                              ========

  ┌──────────────┐                  ┌──────────────────┐
  │ 异步 handler │                  │ 同步 read()      │
  │ 任意时刻中断 │                  │ 在你准备好时读   │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ 可重入限制   │                  │ 无限制           │
  │ 只能用       │                  │ 可以调用任何函数 │
  │ signal-safe  │                  │ printf/malloc 等 │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ EINTR 问题   │                  │ 无 EINTR 问题    │
  │ 需要重试循环 │                  │ 信号不中断调用   │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ self-pipe    │                  │ 原生 fd          │
  │ trick 间接   │                  │ 直接用 epoll     │
  └──────────────┘                  └──────────────────┘

  ┌──────────────┐                  ┌──────────────────┐
  │ 跨平台       │                  │ Linux 特有       │
  │ POSIX 标准   │                  │ (2.6.22+)        │
  └──────────────┘                  └──────────────────┘
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `signalfd_demo.c` | 创建 signalfd，同步读取 SIGINT/SIGUSR1 信号 |

编译方式：

```bash
make
./signalfd_demo
# From another terminal: kill -USR1 <pid> or press Ctrl+C
make clean
```

---

## 常见陷阱

### 1. 忘记阻塞信号

```c
sigset_t mask;
sigemptyset(&mask);
sigaddset(&mask, SIGINT);
/* BUG: forgot sigprocmask(SIG_BLOCK, &mask, NULL) */
int sfd = signalfd(-1, &mask, 0);
```

如果不阻塞信号，信号会被默认 handler 处理（通常是终止进程），
永远不会到达 signalfd。**必须先阻塞，再创建 signalfd**。

### 2. fork() 与 signalfd

`fork()` 后子进程继承 signalfd 和信号掩码。两个进程都可以从同一个 signalfd 读取，
但信号只会被其中一个进程读到。通常子进程应该关闭继承的 signalfd。

### 3. 混用 signalfd 和传统 handler

对同一信号同时使用 signalfd 和 `sigaction()` handler 是未定义行为。
如果信号被 handler 处理了，它就不会出现在 signalfd 上。

### 4. read() 缓冲区大小

每个信号信息恰好是 `sizeof(struct signalfd_siginfo)` = 128 字节。
缓冲区必须至少这么大，否则 `read()` 返回 EINVAL。

### 5. 非阻塞模式

如果使用 `SFD_NONBLOCK`，`read()` 在没有 pending 信号时返回 -1/EAGAIN。
在 epoll 事件循环中通常应使用非阻塞模式。

---

## 面试高频题

1. **signalfd 的优势是什么？** — 将信号转化为文件描述符事件，可以同步处理，
   无可重入限制，可与 epoll 统一到事件循环中。

2. **使用 signalfd 前为什么必须阻塞信号？** — 如果不阻塞，信号会被默认
   disposition 处理（通常终止进程），不会到达 signalfd。

3. **signalfd 能替代所有信号处理吗？** — 不完全。同步信号（SIGSEGV、SIGFPE）
   需要传统 handler 立即处理。signalfd 主要用于异步信号（SIGINT、SIGTERM、
   SIGUSR1 等）。

4. **signalfd 是否可移植？** — 不可移植，是 Linux 特有 API。跨平台程序
   应使用 self-pipe trick 或 pselect/ppoll 的信号掩码参数。

5. **如何在 epoll 事件循环中同时处理网络 I/O 和信号？** —
   将 signalfd 和 listen_fd 都加入 epoll，在 epoll_wait 返回后
   根据 fd 类型分别处理。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| signalfd | 通过文件描述符同步读取信号 |
| 前提条件 | 必须先 sigprocmask 阻塞目标信号 |
| 读取结果 | struct signalfd_siginfo（128 字节） |
| 核心优势 | 无异步回调、无可重入限制、无 EINTR |
| epoll 集成 | 将 signalfd 加入 epoll，统一事件循环 |
| 局限 | Linux 特有；不适用于同步信号（SIGSEGV 等） |
| 替代方案 | self-pipe trick、pselect/ppoll |

---

## 练习题

1. 修改 `signalfd_demo.c`，将 signalfd 与 epoll 集成。同时监控一个 TCP
   listen socket 和 signalfd，在同一个事件循环中处理连接和信号。

2. 使用 signalfd 实现一个优雅关闭（graceful shutdown）机制：
   主循环通过 signalfd 检测 SIGTERM/SIGINT，设置退出标志，
   完成正在处理的请求后再退出。

3. 比较 signalfd 和 self-pipe trick 的实现复杂度和性能。
   实现两个版本的程序，使用 `sigqueue()` 高频发送信号，
   比较两种方式的吞吐量。

4. 编写多线程程序，主线程使用 signalfd 处理信号，
   工作线程阻塞所有信号。验证信号只被主线程的 signalfd 收到。
