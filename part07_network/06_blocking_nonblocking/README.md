# 7.6 阻塞/非阻塞、同步/异步

## 概念澄清

这四个概念经常混淆，需要精确区分：

| 概念 | 关注点 | 说明 |
|------|--------|------|
| **阻塞 (Blocking)** | 调用方是否等待 | 调用线程被挂起，直到操作完成 |
| **非阻塞 (Non-blocking)** | 调用方是否等待 | 调用立即返回，数据未就绪时返回 EAGAIN |
| **同步 (Synchronous)** | 谁来完成 I/O | 调用者自己执行数据拷贝（内核→用户态） |
| **异步 (Asynchronous)** | 谁来完成 I/O | 内核完成全部 I/O，完成后通知调用者 |

关键区别：
- **阻塞/非阻塞**: 描述调用行为（是否立即返回）
- **同步/异步**: 描述 I/O 操作的完成方式（谁来做数据搬运）

## Unix 五种 I/O 模型

### 模型 1: 阻塞 I/O (Blocking I/O)

```
Application          Kernel
    │                  │
    │  recvfrom()      │
    ├─────────────────→│
    │                  │ wait for data
    │  (blocked)       │ ...
    │                  │ data ready
    │                  │ copy data
    │  return data     │ kernel → user
    │←─────────────────┤
    │                  │
```
- 整个过程阻塞：等待数据 + 复制数据
- 最简单，适合低并发场景

### 模型 2: 非阻塞 I/O (Non-blocking I/O)

```
Application          Kernel
    │                  │
    │  recvfrom()      │
    ├─────────────────→│ no data
    │  EAGAIN          │
    │←─────────────────┤
    │                  │
    │  recvfrom()      │
    ├─────────────────→│ no data
    │  EAGAIN          │
    │←─────────────────┤
    │                  │
    │  recvfrom()      │
    ├─────────────────→│ data ready!
    │                  │ copy data
    │  return data     │ kernel → user
    │←─────────────────┤
```
- 轮询 (polling)：反复调用直到数据就绪
- CPU 浪费大，实际很少单独使用
- 通常配合 I/O 多路复用使用

### 模型 3: I/O 多路复用 (I/O Multiplexing)

```
Application          Kernel
    │                  │
    │  select/poll/    │
    │  epoll_wait()    │
    ├─────────────────→│ monitor multiple fds
    │  (blocked)       │ ...
    │                  │ at least one fd ready
    │  return ready fds│
    │←─────────────────┤
    │                  │
    │  recvfrom()      │ (data is ready)
    ├─────────────────→│ copy data
    │  return data     │
    │←─────────────────┤
```
- 一个线程监控多个 fd
- 两次系统调用，但支持高并发
- **是高性能服务器的基石**

### 模型 4: 信号驱动 I/O (Signal-driven I/O)

```
Application          Kernel
    │                  │
    │  sigaction()     │
    │  (register       │
    │   SIGIO handler) │
    ├─────────────────→│
    │  return          │
    │←─────────────────┤
    │                  │
    │  (continue work) │ wait for data...
    │                  │
    │  SIGIO signal    │ data ready!
    │←ー ー ー ー ー ー┤
    │                  │
    │  recvfrom()      │
    ├─────────────────→│ copy data
    │  return data     │
    │←─────────────────┤
```
- 内核数据就绪时发送信号
- 不需要轮询，但信号处理复杂
- 实际使用较少，UDP 比 TCP 更适用

### 模型 5: 异步 I/O (Asynchronous I/O)

```
Application          Kernel
    │                  │
    │  aio_read()      │
    ├─────────────────→│
    │  return          │ (immediately)
    │←─────────────────┤
    │                  │
    │  (continue work) │ wait for data...
    │                  │ data ready
    │                  │ copy data to user buf
    │                  │ (kernel does everything)
    │  signal/callback │
    │←ー ー ー ー ー ー┤ done!
```
- 内核完成**全部工作**（包括数据拷贝到用户缓冲区）
- 应用无需做任何 I/O 操作，只需处理完成通知
- Linux 实现：POSIX aio（线程模拟）、io_uring（真异步，Linux 5.1+）

## 五种模型对比

```
                    等待数据    复制数据
阻塞 I/O:          阻塞        阻塞         ← 全程阻塞
非阻塞 I/O:        非阻塞(轮询) 阻塞         ← 仍然是同步
I/O 多路复用:      阻塞(在select) 阻塞       ← 同步，但高效
信号驱动:          非阻塞      阻塞         ← 同步
异步 I/O:          非阻塞      非阻塞       ← 真正的异步
```

**重要结论**：前 4 种模型都是**同步 I/O**（数据拷贝阶段需要进程参与），只有第 5 种是**异步 I/O**。

## 设置非阻塞模式

### 方法 1: fcntl（最常用）

```c
#include <fcntl.h>

int flags = fcntl(fd, F_GETFL, 0);
fcntl(fd, F_SETFL, flags | O_NONBLOCK);
```

### 方法 2: socket 创建时指定

```c
int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
```

### 方法 3: accept4

```c
int conn_fd = accept4(listen_fd, addr, addrlen, SOCK_NONBLOCK);
```

## 非阻塞 I/O 的 EAGAIN 处理

非阻塞 socket 上，当操作无法立即完成时：
- `read/recv`: 无数据可读 → 返回 -1，errno = `EAGAIN`
- `write/send`: 发送缓冲区满 → 返回 -1，errno = `EAGAIN`
- `connect`: 连接进行中 → 返回 -1，errno = `EINPROGRESS`
- `accept`: 无待处理连接 → 返回 -1，errno = `EAGAIN`

```c
/* Standard non-blocking read pattern */
ssize_t n = read(fd, buf, sizeof(buf));
if (n > 0) {
    /* got data */
} else if (n == 0) {
    /* peer closed connection */
} else {  /* n < 0 */
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        /* no data available right now, try again later */
    } else if (errno == EINTR) {
        /* interrupted by signal, retry */
    } else {
        /* real error */
    }
}
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [blocking_io.c](blocking_io.c) | 阻塞 I/O 演示：读操作阻塞等待数据 |
| [nonblocking_io.c](nonblocking_io.c) | 非阻塞 I/O 演示：设置 O_NONBLOCK，EAGAIN 轮询 |

## 编译与运行

```bash
make

# 终端 1: 启动阻塞 I/O 服务器
./blocking_io 9000

# 终端 2: 使用 nc 或 tcp_echo_client 连接
nc 127.0.0.1 9000

# 终端 1: 启动非阻塞 I/O 演示
./nonblocking_io 9001
```
