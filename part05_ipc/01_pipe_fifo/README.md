# 5.1 管道与 FIFO

---

## 概述

管道（Pipe）是 Unix/Linux 中最古老、最简单的进程间通信机制。Shell 中的 `|` 运算符就是基于管道实现的。管道分为两种：

- **匿名管道（Anonymous Pipe）**：通过 `pipe()` 创建，只能用于有亲缘关系的进程（如父子进程）
- **命名管道（Named Pipe / FIFO）**：通过 `mkfifo()` 创建，存在于文件系统中，任意进程都可以访问

管道本质上是一个**内核缓冲区**，提供单向字节流（half-duplex）通信。如果需要双向通信，必须创建两个管道。

> **学习目标**：理解匿名管道和命名管道的工作原理，掌握管道容量、阻塞行为和 SIGPIPE 信号的处理，能够实现 Shell 管道 `|` 的核心逻辑。

---

## 核心概念

### 1. 匿名管道 pipe()

```c
#include <unistd.h>

int pipe(int pipefd[2]);
```

- `pipefd[0]`：**读端**（read end）
- `pipefd[1]`：**写端**（write end）
- 数据从写端流向读端，单向传输
- `pipe()` 必须在 `fork()` 之前调用，使父子进程共享管道文件描述符

**典型使用模式**：

```
  Parent                          Child
  ┌──────────┐                   ┌──────────┐
  │ pipefd[1]│──── write() ────→ │ pipefd[0]│
  │ (write)  │     kernel buf    │ (read)   │
  └──────────┘                   └──────────┘
```

**关键行为**：
- **读空管道**：如果写端仍然打开，`read()` 阻塞等待数据；如果写端已全部关闭，`read()` 返回 0（EOF）
- **写满管道**：如果读端仍然打开，`write()` 阻塞等待空间；如果读端已全部关闭，内核向写进程发送 **SIGPIPE** 信号，`write()` 返回 -1 并设置 `errno = EPIPE`

### 2. 管道容量

- Linux 默认管道容量：**65536 字节（64 KB）**（自 Linux 2.6.11）
- 可通过 `fcntl(fd, F_GETPIPE_SZ)` 查询
- 可通过 `fcntl(fd, F_SETPIPE_SZ, size)` 修改（需要权限，上限由 `/proc/sys/fs/pipe-max-size` 控制）
- 当写入量 ≤ `PIPE_BUF`（Linux 上为 4096 字节）时，`write()` 保证**原子性**

### 3. SIGPIPE 信号

当进程向一个**读端已关闭**的管道写入数据时：
- 内核向写进程发送 `SIGPIPE`（默认动作：终止进程）
- 如果忽略或捕获了 SIGPIPE，`write()` 返回 -1，`errno` 设为 `EPIPE`

### 4. 命名管道 FIFO

```c
#include <sys/types.h>
#include <sys/stat.h>

int mkfifo(const char *pathname, mode_t mode);
```

- 在文件系统中创建一个特殊文件（type `p`）
- 任何有权限的进程都可以 `open()` 该文件进行读写
- `open()` 默认阻塞：写端阻塞直到有读端打开，反之亦然
- 可用 `O_NONBLOCK` 打开以避免阻塞（此时读端可立即打开，写端在无读端时返回 `ENXIO`）
- 使用完毕后应 `unlink()` 删除 FIFO 文件

### 5. Shell 管道 `|` 的实现原理

Shell 执行 `cmd1 | cmd2` 的步骤：

1. 创建管道 `pipe(pipefd)`
2. `fork()` 创建子进程 A 执行 `cmd1`
   - 关闭读端 `pipefd[0]`
   - 将 `pipefd[1]` 重定向到 stdout（`dup2(pipefd[1], STDOUT_FILENO)`）
   - `exec(cmd1)`
3. `fork()` 创建子进程 B 执行 `cmd2`
   - 关闭写端 `pipefd[1]`
   - 将 `pipefd[0]` 重定向到 stdin（`dup2(pipefd[0], STDIN_FILENO)`）
   - `exec(cmd2)`
4. 父进程关闭管道两端，等待两个子进程

---

## 内核视角

### 管道的内核实现

管道在内核中是一个 **pipe_inode_info** 结构体，包含一个环形缓冲区（ring buffer），由多个 page 组成：

```
struct pipe_inode_info {
    struct mutex mutex;
    wait_queue_head_t rd_wait, wr_wait;
    unsigned int head, tail;
    unsigned int ring_size;
    struct pipe_buffer *bufs;  /* ring buffer of pages */
    ...
};
```

- 读写操作通过 `pipe_read()` 和 `pipe_write()` 内核函数完成
- 数据经过**两次拷贝**：用户空间 → 内核缓冲区 → 用户空间
- `splice()` 和 `tee()` 系统调用可以实现零拷贝管道数据传输

### FIFO 的内核实现

FIFO 在内核中复用了管道的基础设施：
- 创建 FIFO 时，内核在文件系统中创建一个 `S_IFIFO` 类型的 inode
- 当第一个进程 `open()` FIFO 时，内核分配 pipe_inode_info
- 多个进程可以同时打开同一个 FIFO 进行读/写

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `pipe_demo.c` | 匿名管道：父子进程通信、双向通信需要两个管道、管道容量查询 |
| `fifo_demo.c` | 命名管道：创建 FIFO、fork 模拟写进程/读进程、清理 |

编译方式：

```bash
make          # build all
./pipe_demo
./fifo_demo
make clean    # cleanup
```

---

## 常见陷阱

### 1. 忘记关闭不使用的管道端

如果父进程忘记关闭 `pipefd[0]`（读端），子进程的 `read()` 永远不会收到 EOF，因为管道的写端仍然有引用。

**规则**：fork 后，每个进程只保留自己需要的那一端，**立即关闭**另一端。

### 2. SIGPIPE 导致进程意外退出

```c
/* WRONG: no SIGPIPE handling, process may be killed silently */
write(pipefd[1], data, len);
```

**解决**：忽略 SIGPIPE 或安装信号处理函数，然后检查 `write()` 的返回值和 `errno`。

### 3. 管道原子性假设

只有当写入字节数 ≤ `PIPE_BUF`（4096）时，写入才是原子的。多个进程同时写入大于 PIPE_BUF 的数据时，数据可能**交错（interleave）**。

### 4. FIFO 的 open 阻塞

以只读方式 `open()` 一个没有写端的 FIFO 会阻塞（反之亦然）。解决方式：
- 使用 `O_NONBLOCK`
- 使用 `O_RDWR` 打开（同时充当读端和写端，避免阻塞）

---

## 面试高频题

1. **管道是半双工还是全双工？** — 半双工（单向）。全双工需要两个管道或使用 `socketpair()`。

2. **匿名管道和命名管道的区别？** — 匿名管道只能用于有亲缘关系的进程，通过 `pipe()` 创建；命名管道通过 `mkfifo()` 创建文件系统上的特殊文件，任何有权限的进程都可以使用。

3. **PIPE_BUF 的意义？** — 保证 ≤ PIPE_BUF 字节的写入是原子的，不会与其他进程的写入交错。Linux 上 PIPE_BUF = 4096。

4. **管道满了会怎样？读空管道呢？** — 写满管道时 write() 阻塞（如果读端打开）或收到 SIGPIPE（如果读端关闭）。读空管道时 read() 阻塞（如果写端打开）或返回 0 表示 EOF（如果写端关闭）。

5. **Shell 的管道 `|` 是怎么实现的？** — pipe() + fork() + dup2() + exec()，将前一个命令的 stdout 连接到后一个命令的 stdin。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| pipe() | 创建匿名管道，返回读端 fd[0] 和写端 fd[1] |
| 半双工 | 管道是单向的，双向通信需要两个管道 |
| 容量 | Linux 默认 64KB，PIPE_BUF=4096（原子写入上限） |
| SIGPIPE | 写已关闭读端的管道会收到 SIGPIPE |
| mkfifo | 创建命名管道，在文件系统中可见 |
| 关闭规则 | fork 后立即关闭不使用的管道端 |
| Shell `\|` | pipe + fork + dup2 + exec |

---

## 练习题

1. 编写一个程序，创建两个管道实现父子进程之间的双向通信：父进程发送一个字符串给子进程，子进程将其转为大写后发回父进程。

2. 编写一个简化版 Shell 管道：让用户输入两个命令（如 `ls -la` 和 `wc -l`），程序用管道将它们连接起来执行。

3. 编写一个程序验证管道的原子性：创建多个子进程同时向同一管道写入数据，观察当写入长度 ≤ PIPE_BUF 和 > PIPE_BUF 时的行为差异。

4. 编写两个独立程序 `fifo_writer` 和 `fifo_reader`，通过命名管道通信。writer 从 stdin 读取用户输入并写入 FIFO，reader 从 FIFO 读取数据并打印到 stdout。支持多个 writer 同时写入。
