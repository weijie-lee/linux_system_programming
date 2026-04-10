# 8.2 io_uring 架构

## 概述

`io_uring` 是 Linux 5.1 引入的全新异步 I/O 框架，由 Jens Axboe 设计。其核心创新在于
**内核与用户态共享内存的环形缓冲区**，实现了零拷贝的请求提交与完成通知，甚至可以做到
零系统调用的 I/O 提交。

## 核心架构

### SQ/CQ 环形缓冲区

io_uring 包含两个环形缓冲区（ring buffer），通过 `mmap()` 在内核与用户态之间共享：

```
 User Space                          Kernel Space
 ──────────                          ────────────

 ┌─────────────────────────────────────────────────────┐
 │            Shared Memory (mmap)                     │
 │                                                     │
 │  ┌──────────────────────┐  ┌──────────────────────┐ │
 │  │  Submission Queue     │  │  Completion Queue     │ │
 │  │  (SQ Ring)            │  │  (CQ Ring)            │ │
 │  │                       │  │                       │ │
 │  │  ┌───┬───┬───┬───┐   │  │  ┌───┬───┬───┬───┐   │ │
 │  │  │SQE│SQE│SQE│...│   │  │  │CQE│CQE│CQE│...│   │ │
 │  │  └───┴───┴───┴───┘   │  │  └───┴───┴───┴───┘   │ │
 │  │  head ──►     ◄── tail│  │  head ──►     ◄── tail│ │
 │  └──────────────────────┘  └──────────────────────┘ │
 │                                                     │
 └─────────────────────────────────────────────────────┘

 App writes SQEs ──────►  SQ  ──────► Kernel reads SQEs
                                          │
                                     (performs I/O)
                                          │
 App reads CQEs  ◄──────  CQ  ◄──────  Kernel writes CQEs
```

### SQE (Submission Queue Entry)

每个 SQE 是一个 64 字节的结构体，描述一次 I/O 操作：

```c
struct io_uring_sqe {
    __u8    opcode;     /* operation type: IORING_OP_READ, IORING_OP_WRITE, ... */
    __u8    flags;      /* IOSQE_FIXED_FILE, IOSQE_IO_DRAIN, IOSQE_IO_LINK, ... */
    __u16   ioprio;     /* I/O priority */
    __s32   fd;         /* file descriptor */
    __u64   off;        /* offset */
    __u64   addr;       /* buffer address or pointer to iovec */
    __u32   len;        /* buffer length or iovec count */
    union {
        __u32 rw_flags;
        __u32 fsync_flags;
        __u32 poll_events;
        __u32 sync_range_flags;
        __u32 msg_flags;
        __u32 timeout_flags;
        __u32 accept_flags;
        /* ... */
    };
    __u64   user_data;  /* passed back in CQE, used for correlation */
    /* ... padding ... */
};
```

### CQE (Completion Queue Entry)

每个 CQE 仅 16 字节，包含操作结果：

```c
struct io_uring_cqe {
    __u64   user_data;  /* copied from corresponding SQE */
    __s32   res;        /* result (like return value of read/write) */
    __u32   flags;      /* IORING_CQE_F_BUFFER, IORING_CQE_F_MORE, ... */
};
```

## 三个系统调用

### 1. io_uring_setup

```c
int io_uring_setup(unsigned entries, struct io_uring_params *p);
```

- 创建 io_uring 实例
- 返回一个文件描述符
- `entries` 指定 SQ 大小（会向上取整到 2 的幂）
- CQ 默认大小是 SQ 的 2 倍

### 2. io_uring_enter

```c
int io_uring_enter(int fd, unsigned to_submit, unsigned min_complete,
                   unsigned flags, sigset_t *sig);
```

- `to_submit`: 提交 SQ 中的 N 个 SQE 到内核
- `min_complete`: 等待至少 N 个 CQE 完成
- `flags`:
  - `IORING_ENTER_GETEVENTS` — 等待完成事件
  - `IORING_ENTER_SQ_WAKEUP` — 唤醒 SQPOLL 内核线程

### 3. io_uring_register

```c
int io_uring_register(int fd, unsigned opcode, void *arg, unsigned nr_args);
```

- 预注册资源（buffer、文件描述符）以避免每次 I/O 的 map/unmap 开销
- `IORING_REGISTER_BUFFERS` — 注册固定 buffer
- `IORING_REGISTER_FILES` — 注册固定文件描述符

## SQPOLL 模式（零系统调用提交）

```
 普通模式:
 ┌──────────┐  io_uring_enter()  ┌──────────┐
 │  App     │ ──────────────────► │  Kernel  │
 │          │ (syscall overhead)  │          │
 └──────────┘                     └──────────┘

 SQPOLL 模式:
 ┌──────────┐   shared memory    ┌──────────────────┐
 │  App     │ ◄─────────────────► │  Kernel Thread   │
 │          │  (no syscall!)      │  (sq_thread)     │
 │ writes   │                     │  polls SQ ring   │
 │ SQEs to  │                     │  submits to      │
 │ SQ ring  │                     │  block layer     │
 └──────────┘                     └──────────────────┘
```

启用方式：在 `io_uring_params` 中设置 `IORING_SETUP_SQPOLL` 标志。

```c
struct io_uring_params params;
memset(&params, 0, sizeof(params));
params.flags = IORING_SETUP_SQPOLL;
params.sq_thread_idle = 2000;  /* ms, kernel thread idle timeout */

int ring_fd = io_uring_setup(256, &params);
```

**工作原理**：
1. 内核创建一个专用线程（`sq_thread`），持续轮询 SQ ring
2. 应用只需将 SQE 写入共享内存，无需调用 `io_uring_enter()`
3. 内核线程空闲超时后进入休眠，应用需调用 `io_uring_enter(IORING_ENTER_SQ_WAKEUP)` 唤醒
4. 适用于延迟敏感的高性能场景（如 NVMe SSD、高频交易）

**注意**：SQPOLL 需要 `CAP_SYS_NICE` 或 root 权限。

## io_uring vs epoll 对比

| 特性 | epoll | io_uring |
|------|-------|----------|
| 模型 | 就绪通知（readiness） | 完成通知（completion） |
| 数据拷贝 | 通知就绪后仍需 read/write 系统调用 | 内核直接完成 I/O，应用直接读结果 |
| 系统调用次数 | 每次 I/O 至少 1 次 syscall | SQPOLL 模式下可以零 syscall |
| 批量操作 | epoll_wait 可批量获取事件 | SQ 批量提交 + CQ 批量收割 |
| 文件 I/O | 不适用（磁盘文件总是就绪） | 完美支持异步文件 I/O |
| 网络 I/O | 核心用途 | 同样支持（accept/recv/send） |
| 内存共享 | 无（每次 epoll_wait 拷贝事件） | SQ/CQ 通过 mmap 共享 |
| 链式操作 | 不支持 | IOSQE_IO_LINK 支持操作链 |
| 内核版本 | Linux 2.5.44 | Linux 5.1+ |

## 操作类型支持

io_uring 支持的操作类型远超传统 AIO：

```
文件 I/O:     IORING_OP_READ, IORING_OP_WRITE, IORING_OP_READV, IORING_OP_WRITEV
文件系统:     IORING_OP_FSYNC, IORING_OP_FALLOCATE, IORING_OP_STATX,
              IORING_OP_OPENAT, IORING_OP_CLOSE, IORING_OP_RENAMEAT,
              IORING_OP_UNLINKAT, IORING_OP_MKDIRAT
网络:         IORING_OP_ACCEPT, IORING_OP_CONNECT, IORING_OP_RECV,
              IORING_OP_SEND, IORING_OP_RECVMSG, IORING_OP_SENDMSG
定时:         IORING_OP_TIMEOUT, IORING_OP_TIMEOUT_REMOVE,
              IORING_OP_LINK_TIMEOUT
其他:         IORING_OP_POLL_ADD, IORING_OP_POLL_REMOVE,
              IORING_OP_CANCEL, IORING_OP_PROVIDE_BUFFERS
```

## 内存屏障

由于 SQ/CQ 是在用户态和内核之间共享的无锁数据结构，必须使用适当的内存屏障：

```c
/* After writing SQEs, before updating SQ tail */
io_uring_smp_store_release(sq->ktail, sq->sqe_tail);

/* After reading CQ head/tail, before accessing CQE data */
unsigned head = io_uring_smp_load_acquire(cq->khead);
```

在 x86 上这些通常编译为编译器屏障（compiler barrier），但在 ARM 等弱序架构上
会生成实际的内存屏障指令。
