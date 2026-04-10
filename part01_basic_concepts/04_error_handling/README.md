# 1.4 错误处理：errno、perror、strerror

## 概述

Linux 系统编程中，**错误处理**不是可选的"锦上添花"，而是**必须掌握的基本功**。系统调用和库函数随时可能失败——文件不存在、权限不足、内存不够、网络中断……如果不正确地检查和处理这些错误，程序将出现难以调试的 bug、数据丢失甚至安全漏洞。

Linux 系统编程的错误处理围绕三个核心要素：

| 要素 | 说明 |
|------|------|
| **errno** | 全局（线程局部）错误码变量，记录最近一次失败的原因 |
| **perror()** | 将 errno 对应的错误信息打印到 stderr |
| **strerror()** | 将 errno 值转换为可读的错误描述字符串 |

本节将深入讲解这三个要素的原理和正确使用方式，并建立一套健壮的错误处理模式。

---

## 核心概念

### errno 的本质

#### 定义

`errno` 是一个**线程局部（thread-local）整型变量**，定义在 `<errno.h>` 中。每个线程都有自己独立的 `errno`，线程之间互不影响。

```c
#include <errno.h>

// errno 的实际定义（glibc 实现，简化）:
// extern int *__errno_location(void);
// #define errno (*__errno_location())
//
// 所以 errno 实际上是通过函数调用获取线程局部变量的指针
```

#### 使用规则（极其重要！）

**规则 1：只在函数返回失败时检查 errno**

```c
// ✅ 正确
int fd = open("/path/to/file", O_RDONLY);
if (fd < 0) {              // 先检查返回值
    // 此时 errno 有效
    perror("open");
}

// ❌ 错误：不检查返回值就读 errno
open("/path/to/file", O_RDONLY);
if (errno != 0) {          // 错！成功时 errno 可能是任何值
    perror("open");
}
```

**规则 2：必须在失败后立即读取 errno**

```c
// ❌ 错误：errno 被后续调用覆盖
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    printf("open failed\n");   // printf 可能修改 errno！
    perror("open");            // 此时 errno 可能已经不是 open 的错误码
}

// ✅ 正确：立即保存 errno
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    int saved_errno = errno;   // 立即保存
    printf("open failed\n");   // 这个调用可能修改 errno
    errno = saved_errno;       // 恢复
    perror("open");            // 现在 errno 是正确的
}

// ✅ 更好：先 perror 再做其他事
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    perror("open");            // 立即使用 errno
    // 后续处理...
}
```

**规则 3：成功调用后 errno 的值不确定**

```c
// ❌ 错误：成功调用不会清除 errno
errno = 0;
int fd = open("/etc/passwd", O_RDONLY);  // 假设成功
// 此时 errno 可能仍然是 0，也可能是其他值
// POSIX 规定：成功调用不要求设置 errno 为 0

// ✅ 正确做法：只在返回值指示失败时读 errno
if (fd < 0) {
    perror("open");  // 仅在此处使用 errno
}
```

### 常见 errno 值

| errno | 常量名 | 含义 | 典型触发场景 |
|-------|--------|------|-------------|
| 1 | `EPERM` | 操作不允许 | 非 root 操作特权文件 |
| 2 | `ENOENT` | 文件不存在 | open() 不存在的文件 |
| 3 | `ESRCH` | 进程不存在 | kill() 不存在的 PID |
| 4 | `EINTR` | 系统调用被信号中断 | read() 被信号打断 |
| 5 | `EIO` | I/O 错误 | 磁盘故障 |
| 9 | `EBADF` | 无效的文件描述符 | read() 已关闭的 fd |
| 11 | `EAGAIN` | 资源暂时不可用 | 非阻塞 I/O 无数据 |
| 12 | `ENOMEM` | 内存不足 | malloc()/mmap() 失败 |
| 13 | `EACCES` | 权限不足 | open() 无读权限的文件 |
| 17 | `EEXIST` | 文件已存在 | open(O_CREAT\|O_EXCL) 已存在的文件 |
| 22 | `EINVAL` | 无效参数 | 传入非法参数值 |
| 28 | `ENOSPC` | 设备空间不足 | write() 磁盘满 |
| 32 | `EPIPE` | 管道断裂 | write() 到已关闭的管道 |
| 110 | `ETIMEDOUT` | 连接超时 | connect() 超时 |
| 111 | `ECONNREFUSED` | 连接被拒绝 | connect() 目标端口未监听 |

完整列表：`man 3 errno` 或 `/usr/include/asm-generic/errno.h`

### errno 的线程安全

```c
// errno 是线程局部变量（thread-local storage）
// 每个线程有独立的 errno，互不干扰

// glibc 的实现：
// #define errno (*__errno_location())
// __errno_location() 返回当前线程的 errno 地址

// 这意味着：
// - 线程 A 设置 errno 不会影响线程 B
// - 在多线程程序中可以安全使用 errno
// - 但仍需注意：同一线程内连续调用可能覆盖 errno
```

---

## API 详解

### perror()

```c
#include <stdio.h>

void perror(const char *s);
```

**功能**：打印 `s: <errno 对应的错误描述>` 到 **stderr**。

**特点**：
- 输出到 stderr（不受 stdout 缓冲影响）
- 自动读取当前 errno 值
- 简单直接，适合快速错误报告

```c
// 示例
errno = ENOENT;
perror("open");
// 输出: open: No such file or directory

// s 为 NULL 或空字符串时
perror(NULL);    // 输出: No such file or directory
perror("");      // 输出: No such file or directory
```

### strerror()

```c
#include <string.h>

char *strerror(int errnum);
```

**功能**：返回 errnum 对应的错误描述字符串。

**特点**：
- 返回指向静态缓冲区的指针
- **⚠️ 非线程安全**：多线程可能同时修改静态缓冲区
- 适合单线程或需要格式化错误消息的场景

```c
// 示例
printf("Error: %s (errno=%d)\n", strerror(EACCES), EACCES);
// 输出: Error: Permission denied (errno=13)
```

### strerror_r()（线程安全版本）

```c
#include <string.h>

// POSIX (XSI-compliant) 版本：
int strerror_r(int errnum, char *buf, size_t buflen);
// 返回 0 成功，返回错误码失败

// GNU 版本（需要 _GNU_SOURCE）：
char *strerror_r(int errnum, char *buf, size_t buflen);
// 返回指向错误描述的指针（可能指向 buf 或静态字符串）
```

**特点**：
- **线程安全**：使用调用者提供的缓冲区
- 注意 POSIX 版本和 GNU 版本的接口差异

```c
// 使用 POSIX 版本
char buf[256];
int ret = strerror_r(ENOENT, buf, sizeof(buf));
if (ret == 0) {
    printf("Error: %s\n", buf);
}
```

### 返回值约定

不同函数的错误指示方式不同：

| 函数类别 | 成功 | 失败 | errno |
|----------|------|------|-------|
| 多数系统调用 | ≥ 0 | -1 | 设置 |
| `open()` | ≥ 0 (fd) | -1 | 设置 |
| `read()`/`write()` | > 0 (字节数) | -1 | 设置 |
| `malloc()` | 非 NULL | NULL | **可能**设置 |
| `fopen()` | 非 NULL | NULL | 设置 |
| `pthread_create()` | 0 | 错误码（正数） | **不设置** errno |
| `getaddrinfo()` | 0 | 错误码 | **不设置** errno |

> 特别注意：**pthread 系列函数**和 **getaddrinfo** 直接返回错误码，不通过 errno！

```c
// ❌ 错误：pthread 不使用 errno
int ret = pthread_create(&tid, NULL, func, NULL);
if (ret != 0) {
    perror("pthread_create");  // 错！errno 可能不是 pthread 的错误
}

// ✅ 正确：直接使用返回值
int ret = pthread_create(&tid, NULL, func, NULL);
if (ret != 0) {
    fprintf(stderr, "pthread_create: %s\n", strerror(ret));
}
```

---

## 代码实战

### 示例 1：errno 演示（errno_demo.c）

展示各种触发 errno 的场景：

```c
// 打开不存在的文件 → ENOENT
int fd = open("/nonexistent", O_RDONLY);
// fd == -1, errno == ENOENT (2)

// 权限不足 → EACCES
fd = open("/etc/shadow", O_RDONLY);
// fd == -1, errno == EACCES (13)（非 root 时）

// 无效参数 → EINVAL
int ret = kill(getpid(), 999);
// ret == -1, errno == EINVAL (22)
```

### 示例 2：错误处理封装（error_wrapper.c）

实现一套健壮的错误处理工具函数（借鉴 APUE 风格）：

```c
// 致命错误（带 errno 信息）
void err_sys(const char *fmt, ...);   // 打印消息 + errno + exit

// 致命错误（不带 errno）
void err_quit(const char *fmt, ...);  // 打印消息 + exit

// 非致命警告（带 errno）
void err_warn(const char *fmt, ...);  // 打印消息 + errno，不 exit

// 使用示例
int fd = open("file.txt", O_RDONLY);
if (fd < 0)
    err_sys("cannot open %s", "file.txt");
// 输出: cannot open file.txt: No such file or directory
// 然后 exit(1)
```

---

## 常见陷阱

### 1. 不检查返回值（最常见的错误！）

```c
// ❌ 灾难性错误：不检查返回值
int fd = open("data.txt", O_RDONLY);
read(fd, buf, sizeof(buf));   // 如果 open 失败，fd=-1，read 也会失败
write(out_fd, buf, n);        // 写入垃圾数据
close(fd);

// ✅ 正确：每个系统调用都检查
int fd = open("data.txt", O_RDONLY);
if (fd < 0) {
    perror("open data.txt");
    return -1;
}
ssize_t n = read(fd, buf, sizeof(buf));
if (n < 0) {
    perror("read");
    close(fd);
    return -1;
}
```

### 2. errno 被后续调用覆盖

```c
// ❌ errno 被 fprintf 覆盖
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    fprintf(stderr, "Failed to open file\n");  // 可能修改 errno
    perror("open");  // errno 可能不再是 ENOENT
}

// ✅ 先保存 errno
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    int saved = errno;
    fprintf(stderr, "Failed to open file\n");
    errno = saved;
    perror("open");  // 现在 errno 正确
}

// ✅ 或直接用 strerror 在一条语句中输出
int fd = open("/nonexistent", O_RDONLY);
if (fd < 0) {
    fprintf(stderr, "Failed to open file: %s\n", strerror(errno));
}
```

### 3. 成功调用后检查 errno

```c
// ❌ 错误：成功调用不清除 errno
errno = 999;  // 模拟之前的失败留下的值
int fd = open("/etc/passwd", O_RDONLY);  // 假设成功
if (errno != 0) {
    // 错！errno 仍然可能是 999
    perror("open");  // 误报错误
}

// ✅ 正确：通过返回值判断成功与否
int fd = open("/etc/passwd", O_RDONLY);
if (fd < 0) {
    perror("open");  // 仅在失败时检查 errno
}
```

### 4. strerror() 的线程安全问题

```c
// ❌ 多线程环境中使用 strerror()
void *thread_func(void *arg) {
    // strerror() 使用静态缓冲区
    // 多个线程同时调用可能互相覆盖
    printf("Error: %s\n", strerror(ENOENT));
    return NULL;
}

// ✅ 使用 strerror_r()
void *thread_func(void *arg) {
    char buf[256];
    strerror_r(ENOENT, buf, sizeof(buf));
    printf("Error: %s\n", buf);
    return NULL;
}
```

### 5. 混淆不同函数的错误报告方式

```c
// ❌ 对 pthread 函数使用 perror
int ret = pthread_mutex_lock(&mutex);
if (ret != 0) {
    perror("pthread_mutex_lock");  // 错！ret 是错误码，不在 errno 中
}

// ✅ 正确
int ret = pthread_mutex_lock(&mutex);
if (ret != 0) {
    fprintf(stderr, "pthread_mutex_lock: %s\n", strerror(ret));
}
```

### 6. 忘记处理 EINTR

```c
// ❌ 被信号中断后不重试
ssize_t n = read(fd, buf, count);
if (n < 0) {
    perror("read");  // 可能只是被信号打断，不是真的错误
    return -1;
}

// ✅ 处理 EINTR
ssize_t n;
do {
    n = read(fd, buf, count);
} while (n < 0 && errno == EINTR);

if (n < 0) {
    perror("read");  // 真正的错误
    return -1;
}
```

---

## 面试高频题

### Q1：errno 是线程安全的吗？为什么？

**答**：是的。在现代 Linux（glibc）中，`errno` 被实现为**线程局部存储（TLS）**。`#define errno (*__errno_location())` 中的 `__errno_location()` 函数返回当前线程私有的 errno 地址。每个线程有独立的 errno 变量，互不影响。

### Q2：perror() 和 strerror() 的区别？

**答**：
- `perror(s)` 将 `s: <错误描述>` 直接打印到 stderr，使用当前 errno 值，简单直接。
- `strerror(errnum)` 将指定的 errnum 转换为错误描述字符串并返回，不打印，可以用于格式化输出。
- `strerror()` 非线程安全（使用静态缓冲区），多线程应使用 `strerror_r()`。
- `perror()` 是线程安全的（内部使用 stderr 的锁）。

### Q3：为什么必须在系统调用失败后立即检查 errno？

**答**：因为 errno 只记录最近一次失败的错误码，任何后续的函数调用（包括 `printf`、`fprintf`、甚至成功的系统调用）都可能修改 errno。如果不立即读取，原始的错误信息就会丢失。最佳实践是：失败后立即 `int saved = errno;` 保存，或立即调用 `perror()`。

### Q4：malloc() 失败时 errno 一定会被设置吗？

**答**：C 标准不要求 `malloc()` 设置 errno。但 POSIX 规定如果 `malloc()` 失败应设置 `errno` 为 `ENOMEM`。在 Linux glibc 实现中，`malloc()` 失败确实会设置 `errno = ENOMEM`。但为了可移植性，不应完全依赖这一点。

### Q5：pthread 系列函数如何报告错误？

**答**：pthread 函数（如 `pthread_create`、`pthread_mutex_lock`）**不使用 errno**。它们直接通过返回值返回错误码（成功返回 0，失败返回正数的错误码如 EINVAL、ENOMEM 等）。应使用 `strerror(ret)` 而非 `perror()` 来获取错误描述。这是 POSIX 线程库的一个重要设计决策。

---

## 小节总结

| 概念 | 要点 |
|------|------|
| errno | 线程局部变量；只在返回值指示失败时有意义；必须立即读取 |
| perror() | 输出 `前缀: 错误描述` 到 stderr；简单直接；线程安全 |
| strerror() | 返回错误描述字符串；非线程安全；适合格式化输出 |
| strerror_r() | 线程安全版本的 strerror；注意 POSIX/GNU 两种接口 |
| 最佳实践 | 始终检查返回值→失败时立即保存 errno→输出有意义的错误消息 |
| 特殊情况 | pthread/getaddrinfo 不使用 errno，直接返回错误码 |

---

## 练习题

1. **基础**：编写程序尝试打开 5 个不同的路径（存在的、不存在的、无权限的等），对每次失败用 `strerror()` 输出错误码编号和对应的描述。

2. **陷阱复现**：编写程序复现"errno 被后续调用覆盖"的问题。先让 `open()` 失败（得到 ENOENT），然后调用 `printf()` 或 `fprintf()`，最后调用 `perror()` 观察输出是否还是 "No such file or directory"。

3. **线程安全**：编写多线程程序，两个线程同时调用 `strerror()` 和 `strerror_r()`，验证 `strerror()` 的非线程安全性（提示：在实际中很难复现竞态，但理解原理即可）。

4. **错误封装**：仿照 `error_wrapper.c` 的模式，为你自己的项目实现一套错误处理工具函数。要求支持：`log_error()`（记录但不退出）、`fatal_error()`（记录并退出）、带时间戳的日志输出。

5. **综合**：编写一个文件复制程序 `mycp src dst`，要求对所有可能的错误（打开失败、读取失败、写入失败、磁盘满、权限不足等）都给出明确的错误提示，并正确处理 EINTR。
