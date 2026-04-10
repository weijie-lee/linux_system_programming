# 4.1 信号产生、递送、处理流程

---

## 概述

**信号（Signal）** 是 Linux 中最古老的进程间通信机制之一。它是一种**异步通知**：
内核（或另一个进程）向目标进程发送一个编号，目标进程在合适的时机对该编号做出
响应——可以执行默认动作、忽略它、或者运行用户自定义的处理函数。

信号类似于硬件中断：它打断进程的正常执行流，跳转到信号处理函数，处理完毕后
再恢复原来的执行流。

> **学习目标**：理解信号的编号体系、产生方式、递送机制和处理流程，为后续章节
> （sigaction、可重入函数、EINTR）打下基础。

---

## 核心概念

### 1. 信号编号

Linux 定义了 31 个标准信号（1-31）和若干实时信号（SIGRTMIN - SIGRTMAX）。
常用信号：

| 信号 | 编号 | 默认动作 | 产生场景 |
|------|------|----------|----------|
| `SIGHUP` | 1 | 终止 | 终端挂断 / 配置重载 |
| `SIGINT` | 2 | 终止 | Ctrl+C |
| `SIGQUIT` | 3 | 终止 + core | Ctrl+\ |
| `SIGILL` | 4 | 终止 + core | 非法指令 |
| `SIGABRT` | 6 | 终止 + core | abort() 调用 |
| `SIGFPE` | 8 | 终止 + core | 浮点异常（如除零） |
| `SIGKILL` | 9 | 终止 | **不可捕获、不可忽略** |
| `SIGSEGV` | 11 | 终止 + core | 段错误（非法内存访问） |
| `SIGPIPE` | 13 | 终止 | 写入无读者的管道 |
| `SIGALRM` | 14 | 终止 | alarm() 定时器到期 |
| `SIGTERM` | 15 | 终止 | 礼貌终止请求 |
| `SIGCHLD` | 17 | 忽略 | 子进程状态改变 |
| `SIGCONT` | 18 | 继续 | 恢复被停止的进程 |
| `SIGSTOP` | 19 | 停止 | **不可捕获、不可忽略** |
| `SIGTSTP` | 20 | 停止 | Ctrl+Z |
| `SIGUSR1` | 10 | 终止 | 用户自定义 |
| `SIGUSR2` | 12 | 终止 | 用户自定义 |

> **关键点**：`SIGKILL` 和 `SIGSTOP` 无法被捕获、忽略或阻塞——这是内核保留的
> 对进程的"终极控制权"。

### 2. 信号的产生方式

信号有以下几种产生途径：

**(a) 终端按键**
- `Ctrl+C` → 向前台进程组发送 `SIGINT`
- `Ctrl+\` → 向前台进程组发送 `SIGQUIT`
- `Ctrl+Z` → 向前台进程组发送 `SIGTSTP`

**(b) 系统调用**
- `kill(pid, sig)` — 向指定进程（或进程组）发送信号
- `raise(sig)` — 向自身发送信号（等价于 `kill(getpid(), sig)`）
- `abort()` — 向自身发送 `SIGABRT`
- `alarm(seconds)` — 设置定时器，到期后内核发送 `SIGALRM`

**(c) 硬件异常**
- 除零 → `SIGFPE`
- 非法内存访问 → `SIGSEGV`
- 非法指令 → `SIGILL`

**(d) 内核事件**
- 子进程终止 → 父进程收到 `SIGCHLD`
- 写入无读者的管道 → `SIGPIPE`
- 终端关闭 → `SIGHUP`

**(e) Shell 命令**
```bash
kill -SIGTERM 1234     # send SIGTERM to PID 1234
kill -9 1234           # send SIGKILL to PID 1234
killall -USR1 myapp    # send SIGUSR1 to all 'myapp' processes
```

### 3. 信号的三种处置方式（Disposition）

每个信号都有一个**处置方式**，决定进程收到信号时的行为：

| 处置 | 说明 |
|------|------|
| **默认动作（SIG_DFL）** | 执行系统定义的默认行为（终止 / 停止 / 忽略 / core dump） |
| **忽略（SIG_IGN）** | 丢弃信号，不做任何处理 |
| **捕获（自定义 handler）** | 执行用户注册的信号处理函数 |

### 4. 信号的递送过程

```
          信号生命周期
          ============

  ┌─────────────┐
  │ 信号产生     │  kill() / 硬件异常 / 键盘 / 内核事件
  │ (Generate)  │
  └──────┬──────┘
         │
         ▼
  ┌─────────────┐     信号被添加到目标进程的
  │ 信号待决     │     pending 集合中
  │ (Pending)   │     （标准信号不排队：同一信号
  └──────┬──────┘      多次产生只记录一次）
         │
         │  内核检查信号掩码 (signal mask)
         │  ┌───────────────────────────┐
         │  │ 信号在掩码中？            │
         │  │  YES → 保持 pending       │
         │  │  NO  → 继续递送           │
         │  └───────────────────────────┘
         │
         ▼
  ┌─────────────┐     当进程从内核态返回用户态时
  │ 信号递送     │     （系统调用返回 / 中断返回）
  │ (Deliver)   │     内核检查 pending & ~mask
  └──────┬──────┘
         │
         │  检查 disposition
         │  ┌────────────────────────────────┐
         │  │ SIG_DFL → 执行默认动作          │
         │  │ SIG_IGN → 丢弃信号              │
         │  │ handler → 调用用户处理函数       │
         │  └────────────────────────────────┘
         │
         ▼
  ┌─────────────┐
  │ 信号处理完成 │     从 pending 集合中移除
  │ (Handled)   │     恢复进程正常执行
  └─────────────┘
```

**关键细节**：
- 信号在内核态到用户态切换时被检查和递送
- 被阻塞的信号保持 pending 状态，解除阻塞后立即递送
- 标准信号不排队（多次发送同一信号，只保留一个）
- 实时信号（SIGRTMIN - SIGRTMAX）可以排队

### 5. 信号掩码（Signal Mask）

每个线程有一个**信号掩码**，是一个信号集合，表示哪些信号当前被**阻塞**。
被阻塞的信号不会被递送，而是保持 pending 状态。

操作信号掩码的 API：

```c
#include <signal.h>

/* Signal set operations */
sigemptyset(&set);           /* clear all signals */
sigfillset(&set);            /* add all signals */
sigaddset(&set, SIGINT);     /* add one signal */
sigdelset(&set, SIGINT);     /* remove one signal */
sigismember(&set, SIGINT);   /* test membership */

/* Modify process signal mask */
sigprocmask(SIG_BLOCK,   &set, &old);  /* block signals in set */
sigprocmask(SIG_UNBLOCK, &set, &old);  /* unblock signals in set */
sigprocmask(SIG_SETMASK, &set, &old);  /* replace mask with set */

/* Check pending signals */
sigpending(&set);  /* get currently pending signals */
```

---

## 内核视角

### 信号在 task_struct 中的表示

```c
/* Simplified from include/linux/sched.h */
struct task_struct {
    /* ... */
    struct signal_struct    *signal;    /* shared signal state */
    struct sighand_struct   *sighand;   /* signal handlers table */
    sigset_t                blocked;    /* signal mask */
    sigset_t                real_blocked;
    struct sigpending       pending;    /* private pending signals */
    /* ... */
};

struct sigpending {
    struct list_head list;    /* queue of sigqueue structs */
    sigset_t         signal;  /* bitmap of pending signals */
};
```

内核在以下时机检查待决信号：
1. 系统调用返回（`ret_from_sys_call`）
2. 中断/异常返回（`ret_from_intr`）
3. 进程被唤醒时

检查逻辑伪代码：
```
deliverable = pending & ~blocked
if (deliverable != 0) {
    sig = first_set_bit(deliverable)
    handle_signal(sig)
}
```

---

## API 详解

### kill() — 向进程发送信号

```c
#include <signal.h>

int kill(pid_t pid, int sig);
```

| pid 参数 | 含义 |
|----------|------|
| `> 0` | 发送给指定 PID 的进程 |
| `== 0` | 发送给调用者所在进程组的所有进程 |
| `== -1` | 发送给所有有权发送的进程（广播） |
| `< -1` | 发送给进程组 ID 为 `|pid|` 的所有进程 |

特殊用法：`kill(pid, 0)` 不发送信号，但会检查进程是否存在（检测权限和存活性）。

### raise() — 向自身发送信号

```c
#include <signal.h>

int raise(int sig);  /* equivalent to kill(getpid(), sig) */
```

### signal() — 设置信号处理方式（传统接口）

```c
#include <signal.h>

typedef void (*sighandler_t)(int);

sighandler_t signal(int signum, sighandler_t handler);
```

`handler` 可以是：
- `SIG_DFL` — 恢复默认行为
- `SIG_IGN` — 忽略信号
- 用户函数指针 — 捕获信号

> **注意**：`signal()` 的行为在不同 UNIX 系统上不一致，推荐使用 `sigaction()`。
> 详见 4.2 节。

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `signal_demo.c` | 注册多个信号处理器，使用 raise() 和 kill() 向自身发送信号 |

编译方式：

```bash
make
./signal_demo
make clean
```

---

## 常见陷阱

### 1. 信号不排队

标准信号（1-31）不排队。如果同一信号在被处理前产生多次，进程只会处理一次：

```c
/* If SIGUSR1 is sent 5 times while blocked,
   only ONE SIGUSR1 will be delivered when unblocked */
```

如果需要排队语义，使用实时信号（SIGRTMIN - SIGRTMAX）。

### 2. fork() 与信号

- `fork()` 后子进程继承父进程的信号处置和信号掩码
- 子进程的 pending 信号集被清空
- `exec()` 后，被捕获的信号恢复为默认处置（因为 handler 地址在新地址空间无效），
  被忽略的信号保持忽略

### 3. 不可捕获的信号

`SIGKILL` 和 `SIGSTOP` 无法被捕获、忽略或阻塞：

```c
signal(SIGKILL, my_handler);  /* has no effect */
signal(SIGSTOP, SIG_IGN);     /* has no effect */
```

### 4. 信号处理函数中的限制

信号处理函数在异步上下文中执行，只能调用**异步信号安全（async-signal-safe）**
的函数。详见 4.3 节。

---

## 面试高频题

1. **信号和中断的区别是什么？** — 中断是硬件机制（CPU 响应外设请求），信号是
   软件机制（内核通知进程）。中断在内核态处理，信号在用户态处理。

2. **哪些信号不能被捕获？** — `SIGKILL`(9) 和 `SIGSTOP`(19)。这保证了超级用户
   始终能终止或停止任何进程。

3. **信号是同步还是异步的？** — 大多数信号是异步的（由外部事件触发）。
   `SIGSEGV`、`SIGFPE` 等硬件异常产生的信号是同步的（由进程自身的动作触发）。

4. **kill(pid, 0) 有什么用？** — 不发送信号，仅检测目标进程是否存在且有权限发送。

5. **标准信号和实时信号有什么区别？** — 标准信号不排队（同一信号多次产生只记录一次），
   实时信号可以排队且保证按发送顺序递送。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 信号编号 | 标准信号 1-31，实时信号 SIGRTMIN-SIGRTMAX |
| 产生方式 | 键盘、kill()/raise()、硬件异常、内核事件 |
| 三种处置 | SIG_DFL（默认）、SIG_IGN（忽略）、用户 handler（捕获）|
| pending | 已产生但未递送的信号，标准信号不排队 |
| signal mask | 被阻塞的信号集合，由 sigprocmask() 操作 |
| 递送时机 | 内核态 → 用户态切换时检查 |
| 不可捕获 | SIGKILL 和 SIGSTOP 始终执行默认动作 |

---

## 练习题

1. 编写程序注册 `SIGINT` 处理函数，在处理函数中打印收到信号的次数。连续多次
   快速按 Ctrl+C，观察计数是否等于按键次数。解释为什么可能不等。

2. 使用 `sigprocmask()` 阻塞 `SIGUSR1`，然后用 `kill()` 向自身发送 3 次
   `SIGUSR1`，再解除阻塞。观察处理函数被调用几次，解释原因。

3. 编写程序 fork() 一个子进程，父进程通过 `kill()` 向子进程发送 `SIGUSR1`，
   子进程收到后打印消息。注意处理竞态：确保子进程在父进程发送信号前已注册好
   处理函数。

4. 使用 `kill(pid, 0)` 编写一个简单的进程存活检测工具，给定 PID 判断进程是否存在。
