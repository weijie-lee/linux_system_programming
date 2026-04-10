# 4.3 可重入函数与信号安全

---

## 概述

信号处理函数在**任意时刻**打断进程的正常执行流。如果主程序正在执行 `malloc()`，
而信号处理函数中也调用了 `malloc()`，两次调用可能同时操作 `malloc` 的内部链表，
导致**堆被破坏**。这就是**可重入性（reentrancy）** 和**信号安全（signal safety）**
问题的根源。

> **学习目标**：理解可重入函数的定义、async-signal-safe 函数列表、为什么
> 在信号处理函数中调用 `printf()`/`malloc()` 是危险的，以及安全的替代模式。

---

## 核心概念

### 1. 什么是可重入函数

一个函数是**可重入的（reentrant）**，如果它可以在执行过程中被中断，然后在
中断处理程序中再次安全调用，最终两次调用都能正确完成。

可重入函数的条件：
- **不使用全局变量或静态变量**（或对其使用互斥访问）
- **不调用 `malloc()`/`free()`**（堆管理器使用全局数据结构）
- **不使用标准 I/O（`printf`/`fprintf`/`fgets` 等）**（使用全局锁和缓冲区）
- **不修改 `errno`**（或保存/恢复 errno）
- 不调用任何非可重入函数

### 2. Async-Signal-Safe 函数

POSIX 定义了一个**异步信号安全（async-signal-safe）** 函数列表。
**只有这些函数可以在信号处理函数中安全调用**：

```
_Exit()       _exit()       abort()       accept()
access()      aio_error()   aio_return()  aio_suspend()
alarm()       bind()        cfgetispeed() cfgetospeed()
cfsetispeed() cfsetospeed() chdir()       chmod()
chown()       clock_gettime() close()     connect()
creat()       dup()         dup2()        execl()
execle()      execv()       execve()      fchmod()
fchown()      fcntl()       fdatasync()   fork()
fstat()       fsync()       ftruncate()   getegid()
geteuid()     getgid()      getgroups()   getpeername()
getpgrp()     getpid()      getppid()     getsockname()
getsockopt()  getuid()      kill()        link()
listen()      lseek()       lstat()       mkdir()
mkfifo()      open()        pause()       pipe()
poll()        posix_trace*  pselect()     raise()
read()        readlink()    recv()        recvfrom()
recvmsg()     rename()      rmdir()       select()
sem_post()    send()        sendmsg()     sendto()
setgid()      setpgid()     setsid()      setsockopt()
setuid()      shutdown()    sigaction()   sigaddset()
sigdelset()   sigemptyset() sigfillset()  sigismember()
signal()      sigpause()    sigpending()  sigprocmask()
sigqueue()    sigset()      sigsuspend()  sleep()
sockatmark()  socket()      socketpair()  stat()
symlink()     sysconf()     tcdrain()     tcflow()
tcflush()     tcgetattr()   tcgetpgrp()   tcsendbreak()
tcsetattr()   tcsetpgrp()   time()        timer_getoverrun()
timer_gettime() timer_settime() times()   umask()
uname()       unlink()      utime()       wait()
waitpid()     write()
```

**注意关键缺席**：
- ❌ `printf()` / `fprintf()` / `sprintf()` / `snprintf()`
- ❌ `malloc()` / `calloc()` / `realloc()` / `free()`
- ❌ `strtok()` / `strtol()` (一些实现使用全局状态)
- ❌ `syslog()`
- ❌ `exit()` (使用 `_exit()` 或 `_Exit()` 代替)

### 3. 为什么 printf() 在信号处理中危险

```
场景：printf() 中被信号中断

  主程序                            信号处理函数
  ======                            ===========

  printf("Hello ");
    │
    ├─ 获取 stdout 锁
    ├─ 开始格式化到缓冲区
    │      ┌─────────────────┐
    │◄─────│ 信号到达！中断  │
    │      └────────┬────────┘
    │               │
    │               ▼
    │          printf("Signal!\n");
    │            │
    │            ├─ 尝试获取 stdout 锁
    │            │  ┌──────────────────┐
    │            │  │ 锁已被主程序持有 │
    │            │  │ → 死锁！         │
    │            │  └──────────────────┘
    │            │  （或破坏缓冲区内容）
    │            ▼
    │
```

即使不死锁，也可能破坏内部缓冲区状态，导致输出乱码或程序崩溃。

### 4. 为什么 malloc() 在信号处理中危险

```
场景：malloc() 中被信号中断

  主程序                            信号处理函数
  ======                            ===========

  malloc(100);
    │
    ├─ 遍历空闲链表
    ├─ 找到合适的块
    ├─ 正在修改链表指针...
    │      ┌─────────────────┐
    │◄─────│ 信号到达！中断  │
    │      └────────┬────────┘
    │               │
    │               ▼
    │          malloc(50);
    │            │
    │            ├─ 遍历同一个空闲链表
    │            ├─ 链表处于不一致状态！
    │            ├─ 可能返回重叠的内存块
    │            ├─ 或者破坏链表结构
    │            ▼
    │         ☠ 堆被破坏 ☠
    │
```

### 5. volatile sig_atomic_t — 安全的信号通信

信号处理函数与主程序之间通信的标准模式是使用 `volatile sig_atomic_t` 类型的
全局标志变量：

```c
static volatile sig_atomic_t flag = 0;

void handler(int signo) {
    (void)signo;
    flag = 1;  /* just set a flag, nothing else */
}

int main(void) {
    /* ... register handler ... */
    while (!flag) {
        /* do work */
    }
    /* flag was set by signal handler */
    printf("Signal received!\n");  /* safe: called in main context */
}
```

**为什么需要 `volatile`**：

编译器优化可能将 `flag` 的值缓存在寄存器中，使主循环永远看不到 handler
对 `flag` 的修改。`volatile` 告诉编译器每次都从内存读取。

**为什么需要 `sig_atomic_t`**：

`sig_atomic_t` 保证对该类型的读写是**原子的**（不会被信号打断到一半）。
对于普通 `int`，在某些架构上读写可能不是原子的。

---

## 安全模式总结

```
┌──────────────────────────────────────────────────────────────┐
│              信号处理函数中的安全做法                           │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  ✅ 设置 volatile sig_atomic_t 标志                          │
│  ✅ 调用 async-signal-safe 函数（write, _exit, kill 等）     │
│  ✅ 读写 lock-free 的原子变量                                │
│                                                              │
│  ❌ printf() / fprintf() / puts()                            │
│  ❌ malloc() / free() / new / delete                         │
│  ❌ exit()（用 _exit() 代替）                                │
│  ❌ 加锁（pthread_mutex_lock 等）                            │
│  ❌ 调用其他非 async-signal-safe 函数                        │
│                                                              │
│  推荐模式：                                                  │
│    handler 中只设置标志                                      │
│    主循环中检查标志并执行实际逻辑                              │
│    或使用 signalfd() 完全避免信号处理函数（见 4.5）           │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `reentrant_demo.c` | 演示非可重入函数的危险性，以及 volatile sig_atomic_t 安全模式 |

编译方式：

```bash
make
./reentrant_demo
make clean
```

---

## 常见陷阱

### 1. "它在我的机器上没问题"

在信号处理函数中调用 `printf()` 或 `malloc()` 可能在测试中从不出问题，
但在高负载、高频率信号下才会触发。这类 bug 极难复现和调试。

### 2. 忘记 volatile

```c
static sig_atomic_t flag = 0;  /* BUG: missing volatile */

void handler(int sig) { (void)sig; flag = 1; }

int main(void) {
    /* register handler */
    while (!flag) { }  /* compiler may optimize to: while(1) {} */
}
```

编译器在 `-O2` 或更高优化级别下可能认为 `flag` 不会在循环体内改变，
将其优化为无限循环。

### 3. errno 被覆盖

信号处理函数可能修改 `errno`。如果主程序正在检查 `errno`，handler 的
修改会导致错误判断：

```c
void handler(int sig) {
    (void)sig;
    int saved_errno = errno;  /* save errno */
    write(STDOUT_FILENO, "!\n", 2);  /* write may set errno */
    errno = saved_errno;       /* restore errno */
}
```

### 4. 对 sig_atomic_t 做复合操作

```c
volatile sig_atomic_t counter = 0;

void handler(int sig) {
    (void)sig;
    counter++;  /* NOT guaranteed atomic! */
    /* counter++ is: read, increment, write — 3 separate operations */
    /* A signal during this sequence can cause lost updates */
}
```

`sig_atomic_t` 只保证**单次读或单次写**是原子的，`++` 是读-改-写，
不是原子操作。如果需要原子递增，使用 C11 `_Atomic` 或 `__atomic_add_fetch`。

---

## 面试高频题

1. **什么是可重入函数？** — 可以在执行过程中被中断并再次安全调用的函数。
   不使用全局/静态状态，不调用 malloc/printf。

2. **为什么信号处理函数中不能调用 printf？** — printf 使用内部锁和全局缓冲区，
   如果主程序正在 printf 中被信号中断，handler 再调用 printf 可能死锁
   或破坏缓冲区。

3. **volatile sig_atomic_t 中 volatile 和 sig_atomic_t 各起什么作用？** —
   `volatile` 防止编译器优化掉对变量的读取；`sig_atomic_t` 保证单次
   读/写的原子性。

4. **如何在信号处理函数中安全地输出信息？** — 使用 `write()`（async-signal-safe），
   手动格式化字符串，或只设置标志由主循环打印。

5. **strtok() 为什么不可重入？** — `strtok()` 使用内部静态指针记录解析位置。
   使用 `strtok_r()` 代替。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 可重入 | 函数可被中断并再次安全调用 |
| async-signal-safe | POSIX 定义的可在信号处理中安全调用的函数列表 |
| printf/malloc 危险 | 使用全局锁和数据结构，中断后再次调用导致死锁或数据损坏 |
| volatile | 防止编译器缓存变量值到寄存器 |
| sig_atomic_t | 保证单次读/写的原子性 |
| 安全模式 | handler 只设标志，主循环检查标志后执行逻辑 |
| write() | async-signal-safe 的输出函数 |

---

## 练习题

1. 编写程序在主程序中循环调用 `strtok()` 解析字符串，信号处理函数中也调用
   `strtok()` 解析另一个字符串。发送大量信号，观察是否出现解析错误。
   然后改用 `strtok_r()` 修复。

2. 编写程序在主循环中不使用 `volatile`（只用 `sig_atomic_t`），用 `-O2` 编译，
   观察程序是否能响应信号退出。然后加上 `volatile` 再次编译比较。

3. 实现一个安全的信号处理框架：handler 只将信号编号写入一个 pipe 的写端，
   主循环从 pipe 读端读取并处理。这是 self-pipe trick 的基础。

4. 编写程序在信号处理函数中调用 `malloc()` 分配内存并写入数据。
   在主程序中同时高频调用 `malloc()/free()`，并用 `alarm()` 高频发送信号。
   使用 valgrind 或 AddressSanitizer 观察是否出现堆损坏。
