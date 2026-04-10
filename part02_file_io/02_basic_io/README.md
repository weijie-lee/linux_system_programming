# 2.2 open/read/write/close/lseek 内核路径

---

## 概述

`open`、`read`、`write`、`close`、`lseek` 是 Linux 文件 I/O 的五大基础系统调用。它们直接进入内核，经过 VFS（Virtual File System）层分派到具体的文件系统实现（ext4、XFS、tmpfs 等）。

与标准 I/O 库（fopen/fread/fwrite）不同，这些系统调用是**无缓冲的**——每次调用都会触发一次用户态到内核态的切换。理解它们的语义和内核路径，是掌握后续所有高级 I/O 技术（mmap、sendfile、io_uring）的前提。

> **学习目标**：熟练使用五大基础系统调用，理解 open 的 flags/mode 参数，掌握 O_APPEND 的原子性保证，理解 lseek 与文件空洞。

---

## 核心概念

### 1. open() — 打开/创建文件

```c
#include <fcntl.h>

int open(const char *pathname, int flags);
int open(const char *pathname, int flags, mode_t mode);

/* Linux-specific: relative to directory fd */
int openat(int dirfd, const char *pathname, int flags, ...);
```

**flags 参数**（必须包含且只能包含其中一个访问模式）：

| 标志 | 说明 |
|------|------|
| `O_RDONLY` | 只读打开 |
| `O_WRONLY` | 只写打开 |
| `O_RDWR` | 读写打开 |

**常用可选标志**（可用 `|` 组合）：

| 标志 | 说明 |
|------|------|
| `O_CREAT` | 文件不存在则创建（需要 mode 参数） |
| `O_EXCL` | 与 O_CREAT 联用，文件已存在则失败（EEXIST）。保证创建的原子性 |
| `O_TRUNC` | 打开时截断文件为 0 长度 |
| `O_APPEND` | 每次写操作前自动 seek 到文件末尾（**原子操作**） |
| `O_NONBLOCK` | 非阻塞模式打开 |
| `O_CLOEXEC` | exec 时自动关闭（避免 fd 泄漏给子进程） |
| `O_SYNC` | 同步写——write 返回时数据已到达磁盘 |
| `O_DSYNC` | 数据同步——write 返回时文件数据（不含元数据）已到磁盘 |
| `O_DIRECT` | 绕过页缓存，直接 I/O（需对齐） |
| `O_NOFOLLOW` | 如果 pathname 是符号链接则失败 |

**mode 参数**（仅当使用 O_CREAT 或 O_TMPFILE 时）：

```c
/* 常用权限组合 */
open("file.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
/*                                                 ^^^^
 *   owner: rw- (6) = 110
 *   group: r-- (4) = 100
 *   other: r-- (4) = 100
 *
 * 实际权限 = mode & ~umask
 * 如果 umask = 022, 则实际权限 = 0644 & ~022 = 0644
 */
```

**返回值**：成功返回 fd（非负整数），失败返回 -1 并设置 errno。

### 2. read() — 从文件读取

```c
#include <unistd.h>

ssize_t read(int fd, void *buf, size_t count);
```

**关键语义**：

- 从当前文件偏移量（f_pos）开始读取**最多** count 字节
- 返回**实际读取的字节数**（可能小于 count）
- 返回 0 表示已到文件末尾（EOF）
- 返回 -1 表示错误
- 读取后 f_pos 自动前进实际读取的字节数

**read 返回小于 count 的情况**：

| 场景 | 说明 |
|------|------|
| 接近文件末尾 | 剩余数据不足 count 字节 |
| 从终端读取 | 通常一次返回一行 |
| 从管道/socket 读取 | 缓冲区中数据不足 count |
| 被信号中断 | 返回 -1, errno = EINTR |
| 非阻塞模式 | 返回 -1, errno = EAGAIN |

**健壮的 read 循环**：

```c
/* Read exactly n bytes (or until EOF) */
ssize_t read_all(int fd, void *buf, size_t n)
{
    size_t total = 0;
    while (total < n) {
        ssize_t r = read(fd, (char *)buf + total, n - total);
        if (r < 0) {
            if (errno == EINTR) continue;  /* interrupted, retry */
            return -1;                      /* real error */
        }
        if (r == 0) break;                 /* EOF */
        total += (size_t)r;
    }
    return (ssize_t)total;
}
```

### 3. write() — 向文件写入

```c
#include <unistd.h>

ssize_t write(int fd, const void *buf, size_t count);
```

**关键语义**：

- 从当前文件偏移量开始写入**最多** count 字节
- 返回实际写入的字节数（可能小于 count）
- 如果文件以 O_APPEND 打开，每次 write 前会原子地将 f_pos 设置为文件末尾
- 写入后 f_pos 自动前进实际写入的字节数

**O_APPEND 的原子性**：

```
不用 O_APPEND:           用 O_APPEND:
lseek(fd, 0, SEEK_END);  write(fd, buf, n);
write(fd, buf, n);        /* 内核保证 seek+write 是原子的 */
/* 这两步之间可能被         /* 多进程同时 append 不会互相覆盖 */
   其他进程插入 write */
```

这就是为什么日志文件通常以 O_APPEND 模式打开。

### 4. close() — 关闭文件

```c
#include <unistd.h>

int close(int fd);
```

**关键语义**：

- 释放 fd（fd 编号可被后续 open 复用）
- 对底层 struct file 引用计数减 1
- 当引用计数降为 0 时：释放 struct file，释放文件锁，减少 inode 引用
- 返回 0 成功，-1 失败

**close 的返回值应该检查吗？**

```c
/* 对于 NFS 等网络文件系统，close 时可能报写入错误 */
if (close(fd) < 0) {
    /* 此时数据可能未成功写入远端存储 */
    perror("close failed - data may be lost");
}
```

POSIX 规定 close 失败后 fd 的状态是**未定义的**（不同系统处理不同）。Linux 中即使 close 失败，fd 也已被释放。

### 5. lseek() — 调整文件偏移量

```c
#include <unistd.h>

off_t lseek(int fd, off_t offset, int whence);
```

**whence 参数**：

| 值 | 说明 |
|-----|------|
| `SEEK_SET` | 将偏移量设置为 offset（从文件头起算） |
| `SEEK_CUR` | 将偏移量设置为当前位置 + offset |
| `SEEK_END` | 将偏移量设置为文件大小 + offset |
| `SEEK_DATA` | 从 offset 起找到下一个有数据的位置（Linux 3.1+） |
| `SEEK_HOLE` | 从 offset 起找到下一个空洞的位置（Linux 3.1+） |

**返回值**：成功返回新的偏移量，失败返回 (off_t)-1。

**常用模式**：

```c
/* 获取当前偏移量 */
off_t cur = lseek(fd, 0, SEEK_CUR);

/* 获取文件大小 */
off_t size = lseek(fd, 0, SEEK_END);

/* 回到文件开头 */
lseek(fd, 0, SEEK_SET);

/* 从当前位置后退 10 字节 */
lseek(fd, -10, SEEK_CUR);
```

**文件空洞（File Hole）**：

lseek 允许将偏移量设置到超过文件末尾的位置。此时 write 会在文件中创建"空洞"：

```c
int fd = open("sparse.bin", O_WRONLY | O_CREAT | O_TRUNC, 0644);
write(fd, "A", 1);           /* offset 0: 'A' */
lseek(fd, 1024 * 1024, SEEK_SET);  /* seek to 1MB */
write(fd, "B", 1);           /* offset 1MB: 'B' */
/* 文件逻辑大小 = 1MB + 1, 但空洞部分不占磁盘块 */
/* 读取空洞区域返回全零 */
```

空洞文件（sparse file）的逻辑大小可以远大于实际占用的磁盘空间。

---

## VFS 内核路径

### read() 的内核执行路径

```
用户态: read(fd, buf, count)
    │
    ▼ (syscall: __NR_read)
内核态:
    │
    ├─ 1. fdget(fd) — 从 fd 表查找 struct file
    │
    ├─ 2. 检查 f_mode 是否允许读取
    │
    ├─ 3. rw_verify_area() — 安全检查 (LSM)
    │
    ├─ 4. 调用 file->f_op->read_iter()
    │     │
    │     ├─ VFS 通用实现: generic_file_read_iter()
    │     │     │
    │     │     ├─ 检查页缓存 (page cache)
    │     │     │   ├─ 命中: 直接 copy_to_user()
    │     │     │   └─ 未命中: 触发 readpage() / readahead()
    │     │     │              │
    │     │     │              ├─ 构造 BIO 请求
    │     │     │              ├─ 提交到块设备层
    │     │     │              ├─ I/O 调度器排序/合并
    │     │     │              ├─ 磁盘驱动执行 DMA
    │     │     │              └─ 中断通知完成
    │     │     │
    │     │     └─ copy_to_user(buf, page_data, count)
    │     │
    │     └─ [O_DIRECT 路径]: 绕过 page cache
    │           └─ 直接 DMA 到用户空间 buf
    │
    ├─ 5. 更新 f_pos
    │
    └─ 6. 返回实际读取字节数
```

### write() 的内核执行路径

```
用户态: write(fd, buf, count)
    │
    ▼ (syscall: __NR_write)
内核态:
    │
    ├─ 1. fdget(fd) — 查找 struct file
    │
    ├─ 2. [O_APPEND]: 原子地设置 f_pos = i_size
    │
    ├─ 3. 调用 file->f_op->write_iter()
    │     │
    │     ├─ generic_file_write_iter()
    │     │     │
    │     │     ├─ copy_from_user(page, buf, count)
    │     │     │     └─ 写入页缓存 (page cache)
    │     │     │
    │     │     ├─ 标记页为 dirty
    │     │     │
    │     │     └─ [O_SYNC]: 立即触发 writeback
    │     │          └─ 等待数据到达磁盘后才返回
    │     │
    │     └─ [O_DIRECT]: 绕过页缓存
    │           └─ 直接 DMA 从用户空间 buf 到磁盘
    │
    ├─ 4. 更新 f_pos 和 i_size (如果文件增长)
    │
    └─ 5. 返回实际写入字节数

注: 没有 O_SYNC 时, write 返回只意味着数据进入了页缓存,
    由内核 pdflush/writeback 线程稍后异步刷到磁盘。
    所以 write() 成功不代表数据已持久化！
```

---

## API 详解

### open 标志组合示例

```c
/* 创建新文件（如果已存在则截断） */
int fd = open("log.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);

/* 追加模式（日志写入的正确方式） */
int fd = open("app.log", O_WRONLY | O_CREAT | O_APPEND, 0644);

/* 排他创建（锁文件、临时文件） */
int fd = open("/tmp/lockfile", O_WRONLY | O_CREAT | O_EXCL, 0600);
if (fd < 0 && errno == EEXIST) {
    /* 文件已存在，可能有其他进程在运行 */
}

/* 同步写（数据库 WAL 文件） */
int fd = open("wal.log", O_WRONLY | O_CREAT | O_SYNC, 0600);

/* 非阻塞打开 FIFO（不等待另一端） */
int fd = open("/tmp/myfifo", O_RDONLY | O_NONBLOCK);

/* exec 时自动关闭（避免泄漏给子进程） */
int fd = open("config.txt", O_RDONLY | O_CLOEXEC);
```

### mode 与 umask 的关系

```
实际权限 = mode & ~umask

例:
  open("f", O_CREAT, 0666)   umask = 022
  实际权限 = 0666 & ~022 = 0666 & 0755 = 0644  (rw-r--r--)

  open("f", O_CREAT, 0777)   umask = 077
  实际权限 = 0777 & ~077 = 0777 & 0700 = 0700  (rwx------)
```

### pread / pwrite — 原子性定位+读写

```c
#include <unistd.h>

ssize_t pread(int fd, void *buf, size_t count, off_t offset);
ssize_t pwrite(int fd, const void *buf, size_t count, off_t offset);
```

- 在指定 offset 处读写，**不改变** f_pos
- 等价于 lseek + read/write，但是**原子的**
- 多线程共享 fd 时特别有用

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `open_read_write.c` | 完整的文件创建、写入、关闭、重新打开、读回、验证流程 |
| `lseek_demo.c` | lseek 各种 whence 演示、创建文件空洞、获取文件大小 |

编译方式：

```bash
make              # build all
./open_read_write
./lseek_demo
make clean        # cleanup
```

---

## 常见陷阱

### 1. O_CREAT 忘记 mode 参数

```c
/* BUG: O_CREAT without mode -- mode is random garbage from stack */
int fd = open("file.txt", O_WRONLY | O_CREAT);
/* 实际权限可能是任意值! */

/* CORRECT */
int fd = open("file.txt", O_WRONLY | O_CREAT, 0644);
```

GCC 不会报错（open 是变参函数），但实际权限会是栈上的随机值。

### 2. read 不保证读取 count 字节

```c
char buf[4096];
/* BUG: assuming read returns exactly 4096 */
read(fd, buf, sizeof(buf));
process(buf, sizeof(buf));  /* may process uninitialized data! */

/* CORRECT: use return value */
ssize_t n = read(fd, buf, sizeof(buf));
if (n > 0) process(buf, (size_t)n);
```

### 3. write 不保证写入 count 字节

```c
/* BUG: ignoring partial write */
write(fd, big_buf, 1000000);

/* CORRECT: write loop */
size_t total = 0, len = 1000000;
while (total < len) {
    ssize_t w = write(fd, big_buf + total, len - total);
    if (w < 0) {
        if (errno == EINTR) continue;
        break;  /* real error */
    }
    total += (size_t)w;
}
```

### 4. 混淆 O_TRUNC 和 O_APPEND

```c
/* 这会清空文件然后追加——等同于 O_TRUNC */
open("log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
/* 先截断为空，后续 write 追加到"末尾"（即开头） */
```

### 5. lseek 对管道/socket/终端无效

```c
off_t pos = lseek(STDIN_FILENO, 0, SEEK_CUR);
if (pos == (off_t)-1) {
    /* errno = ESPIPE: "Illegal seek" */
    /* 管道、socket、终端不支持 seek */
}
```

---

## 练习题

1. **完整的文件拷贝**：用 open/read/write/close 实现一个简单的 `cp` 命令。要求正确处理 read 的部分返回和 EINTR。用 `diff` 验证拷贝结果。

2. **O_APPEND 原子性测试**：两个进程同时以 O_APPEND 模式向同一文件追加编号行（"Process A: line 1\n" 等）。运行完后检查文件内容是否有行交叉覆盖。再用不带 O_APPEND 的 lseek+write 方式重复实验，观察差异。

3. **O_EXCL 实现锁文件**：用 O_CREAT|O_EXCL 实现一个简单的文件锁：创建 `/tmp/myapp.lock` 成功则运行，失败（EEXIST）则提示"另一个实例正在运行"。程序退出时删除锁文件。

4. **pread/pwrite 多线程读写**：创建一个 1MB 文件，启动 4 个线程，每个线程用 pwrite 写入不同的 256KB 区域。完成后用 pread 验证每个区域的内容。

5. **观察 O_SYNC 性能差异**：分别以普通模式和 O_SYNC 模式写入 10000 次（每次 4KB）。用 `time` 或 `clock_gettime` 比较两者的耗时差异。
