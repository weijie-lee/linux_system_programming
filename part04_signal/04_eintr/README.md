# 4.4 信号与系统调用交互（EINTR）

---

## 概述

当进程正在执行一个"慢"系统调用（如 `read()` 等待用户输入、`accept()` 等待连接）
时，如果信号到达并且有对应的 handler，内核会：
1. 中断系统调用
2. 执行信号处理函数
3. 系统调用返回 `-1`，`errno` 设为 `EINTR`

这个行为是正确的——内核告诉你"系统调用被中断了，不是真的出错"。但如果不处理
`EINTR`，程序就会误认为发生了 I/O 错误。

> **学习目标**：理解哪些系统调用会返回 EINTR、EINTR 的处理模式（重试循环）、
> SA_RESTART 的自动重启行为及其局限性。

---

## 核心概念

### 1. 慢系统调用（Slow System Calls）

**慢系统调用**是可能永远阻塞的系统调用，包括：

| 类别 | 示例 |
|------|------|
| 终端/管道/套接字读写 | `read()`, `write()`, `readv()`, `writev()` |
| 网络连接 | `accept()`, `connect()` |
| I/O 多路复用 | `select()`, `poll()`, `epoll_wait()` |
| 等待 | `wait()`, `waitpid()`, `pause()`, `sigsuspend()` |
| 文件锁 | `flock()`, `fcntl(F_SETLKW)` |
| 消息/信号量 | `msgrcv()`, `msgsnd()`, `semop()` |
| 睡眠 | `sleep()`, `nanosleep()`, `clock_nanosleep()` |

**快系统调用**（如操作磁盘文件的 `read()`/`write()`）通常很快完成，
但也可能被信号中断。

### 2. EINTR 处理模式

标准的 EINTR 重试循环：

```c
ssize_t n;
while ((n = read(fd, buf, sizeof(buf))) == -1) {
    if (errno == EINTR) {
        continue;  /* interrupted by signal, retry */
    }
    perror("read");  /* real error */
    break;
}
```

更简洁的写法（利用逗号运算符或 do-while）：

```c
ssize_t n;
do {
    n = read(fd, buf, sizeof(buf));
} while (n == -1 && errno == EINTR);
```

### 3. SA_RESTART — 自动重启

使用 `sigaction()` 注册 handler 时设置 `SA_RESTART` 标志，可以让内核
在信号处理完成后**自动重启**被中断的系统调用，而不是返回 EINTR：

```c
struct sigaction sa;
sa.sa_handler = handler;
sigemptyset(&sa.sa_mask);
sa.sa_flags = SA_RESTART;  /* auto-restart interrupted syscalls */
sigaction(SIGALRM, &sa, NULL);
```

### 4. SA_RESTART 的局限

**并非所有系统调用都会被 SA_RESTART 自动重启**。以下调用即使设置了
SA_RESTART 也不会自动重启：

| 不受 SA_RESTART 影响的调用 | 说明 |
|---------------------------|------|
| `select()` / `pselect()` | 总是返回 EINTR |
| `poll()` / `ppoll()` | 总是返回 EINTR |
| `epoll_wait()` / `epoll_pwait()` | 总是返回 EINTR |
| `sleep()` / `usleep()` | 返回剩余秒数 / EINTR |
| `nanosleep()` | 返回 EINTR，剩余时间写入 rem 参数 |
| `connect()` | 非阻塞时返回 EINPROGRESS |
| `semop()` / `msgrcv()` / `msgsnd()` | 带 IPC_NOWAIT 时 |

**受 SA_RESTART 影响的调用**（会被自动重启）：
- `read()`, `write()`, `readv()`, `writev()`
- `ioctl()`, `fcntl()`
- `wait()`, `waitpid()`
- `accept()`, `recv()`, `send()`, `recvfrom()`, `sendto()`
- `flock()`

### 5. 决策流程

```
  系统调用被信号中断
       │
       ▼
  ┌─────────────────────────┐
  │ handler 设置了 SA_RESTART? │
  └────────┬────────────────┘
           │
    ┌──────┴──────┐
    │ YES         │ NO
    ▼             ▼
  ┌────────┐   ┌──────────┐
  │ 该调用 │   │ 返回 -1  │
  │ 可重启?│   │ errno =  │
  └───┬────┘   │ EINTR    │
      │        └──────────┘
  ┌───┴───┐
  │YES    │NO
  ▼       ▼
 自动    返回 -1
 重启    errno = EINTR

 结论：即使使用 SA_RESTART，也应该编写 EINTR 处理代码作为防御性编程。
```

---

## read() 的部分读与 EINTR

`read()` 可能在读取了**部分数据**后被信号中断。此时：
- 如果已经读取了一些字节，`read()` 返回已读取的字节数（不是 EINTR）
- 如果尚未读取任何字节，`read()` 返回 -1 且 `errno == EINTR`

因此完整的 read 包装需要处理两种情况：

```c
/* Read exactly 'count' bytes, handling both EINTR and partial reads */
ssize_t read_all(int fd, void *buf, size_t count)
{
    size_t total = 0;
    while (total < count) {
        ssize_t n = read(fd, (char *)buf + total, count - total);
        if (n == -1) {
            if (errno == EINTR)
                continue;   /* signal interrupted, retry */
            return -1;      /* real error */
        }
        if (n == 0)
            break;          /* EOF */
        total += (size_t)n;
    }
    return (ssize_t)total;
}
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `eintr_demo.c` | 演示 EINTR 现象、手动重试循环、SA_RESTART 对比 |

编译方式：

```bash
make
./eintr_demo
make clean
```

---

## 常见陷阱

### 1. 忽略 EINTR

```c
ssize_t n = read(fd, buf, size);
if (n == -1) {
    perror("read failed");  /* BUG: might just be EINTR! */
    exit(EXIT_FAILURE);
}
```

### 2. 盲目依赖 SA_RESTART

即使设置了 SA_RESTART，`select()`/`poll()`/`epoll_wait()` 也不会自动重启。
网络服务器的事件循环必须处理 EINTR。

### 3. nanosleep 的剩余时间

`nanosleep()` 被信号中断后，剩余时间写入第二个参数。如果要睡满指定时间，
必须用剩余时间重新调用：

```c
struct timespec req = {.tv_sec = 5, .tv_nsec = 0};
struct timespec rem;
while (nanosleep(&req, &rem) == -1) {
    if (errno == EINTR) {
        req = rem;  /* sleep the remaining time */
        continue;
    }
    perror("nanosleep");
    break;
}
```

### 4. write() 的部分写与 EINTR

和 `read()` 一样，`write()` 可能部分写入后被中断。必须追踪已写入的字节数：

```c
ssize_t write_all(int fd, const void *buf, size_t count)
{
    size_t total = 0;
    while (total < count) {
        ssize_t n = write(fd, (const char *)buf + total, count - total);
        if (n == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        total += (size_t)n;
    }
    return (ssize_t)total;
}
```

---

## 面试高频题

1. **什么是 EINTR？什么时候会出现？** — 当一个慢系统调用被信号中断时，
   返回 -1 且 errno 设为 EINTR。不是真正的错误，表示"被中断，可以重试"。

2. **如何正确处理 EINTR？** — 使用 while 循环：如果返回 -1 且 errno==EINTR，
   则重试调用。

3. **SA_RESTART 能解决所有 EINTR 问题吗？** — 不能。select/poll/epoll_wait、
   sleep 系列等调用不受 SA_RESTART 影响。防御性编程仍应处理 EINTR。

4. **read() 被信号中断后已读取了部分数据，返回什么？** — 返回已读取的
   字节数（正数），不返回 EINTR。只有未读取任何数据时才返回 EINTR。

5. **为什么 epoll_wait 不支持 SA_RESTART？** — 设计者认为事件驱动的程序
   需要在信号到达时做出响应（如检查退出标志），自动重启会阻碍这一点。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 慢系统调用 | 可能永远阻塞的调用（read/write/accept/select...） |
| EINTR | 慢调用被信号中断时返回 -1, errno=EINTR |
| 重试循环 | `while(ret==-1 && errno==EINTR)` 重新调用 |
| SA_RESTART | 自动重启被中断的调用（部分有效） |
| 不可重启调用 | select/poll/epoll_wait/sleep 不受 SA_RESTART 影响 |
| 部分读写 | read/write 可能在传输部分数据后被中断 |
| 防御性编程 | 即使用 SA_RESTART，也应处理 EINTR |

---

## 练习题

1. 编写程序使用 `read(STDIN_FILENO, ...)` 等待输入，注册一个 SIGALRM handler
   （不设 SA_RESTART），设置 `alarm(3)`。观察 3 秒后 read 返回 EINTR。
   然后改为设置 SA_RESTART，观察 read 是否自动重启。

2. 实现 `read_all()` 和 `write_all()` 函数，正确处理 EINTR 和部分读写。
   用管道和信号测试其正确性。

3. 编写一个使用 `epoll_wait()` 的事件循环，注册 SIGINT handler。
   验证即使设置了 SA_RESTART，epoll_wait 在收到 SIGINT 时仍返回 EINTR。

4. 使用 `nanosleep()` 实现一个精确的睡眠函数 `sleep_ms(int milliseconds)`，
   正确处理 EINTR，确保总是睡满指定时间。
