# 8.1 从 AIO 缺陷说起

## 概述

Linux 下的异步 I/O 经历了多个阶段的演进。在 `io_uring` 出现之前，开发者主要面对两种异步 I/O 方案，
它们各自存在严重的设计缺陷，最终推动了 `io_uring` 的诞生。

## POSIX AIO (aio_read / aio_write)

POSIX AIO 是 POSIX 标准定义的异步 I/O 接口，glibc 中的实现基于 **用户态线程池**。

### 核心 API

```c
#include <aio.h>

int aio_read(struct aiocb *aiocbp);    // 异步读
int aio_write(struct aiocb *aiocbp);   // 异步写
int aio_error(const struct aiocb *);   // 检查状态
ssize_t aio_return(struct aiocb *);    // 获取结果
int aio_suspend(const struct aiocb *const[], int, const struct timespec *);
```

### 缺陷

| 问题 | 说明 |
|------|------|
| 用户态线程池 | glibc 实现在用户态创建线程执行阻塞 I/O，并非真正异步 |
| 通知机制受限 | 只支持信号通知或轮询，不支持 epoll 集成 |
| 线程开销 | 每个 AIO 请求可能创建新线程，高并发下线程开销巨大 |
| 无法批量提交 | 每次只能提交一个请求，无批量操作支持 |
| 错误处理复杂 | aio_error + aio_return 的两步检查模式容易出错 |

## Linux Native AIO (io_submit)

Linux 内核提供了自己的异步 I/O 接口，通过 `io_setup`/`io_submit`/`io_getevents` 系统调用实现。

### 核心 API

```c
#include <linux/aio_abi.h>

long io_setup(unsigned nr_events, aio_context_t *ctx);
long io_submit(aio_context_t ctx, long nr, struct iocb **iocbs);
long io_getevents(aio_context_t ctx, long min_nr, long max_nr,
                  struct io_event *events, struct timespec *timeout);
long io_destroy(aio_context_t ctx);
```

### 缺陷

| 问题 | 说明 |
|------|------|
| **仅支持 O_DIRECT** | 不支持 buffered I/O，必须绕过页缓存 |
| 对齐要求严格 | buffer 必须按扇区大小对齐 |
| 不支持网络 I/O | 仅用于磁盘 I/O，socket 操作无法使用 |
| 可能退化为同步 | metadata 操作、文件系统满等情况下会阻塞 |
| 无法扩展操作类型 | 接口固定，无法支持 fsync、accept 等操作 |
| 上下文切换开销 | 每次 io_submit 都是系统调用，存在用户态-内核态切换 |

## 为什么需要 io_uring？

```
POSIX AIO 的问题           Linux Native AIO 的问题
┌─────────────────┐       ┌─────────────────────┐
│  用户态线程池    │       │  仅支持 O_DIRECT     │
│  不是真正异步    │       │  不支持网络 I/O       │
│  线程开销大      │       │  可能退化为同步       │
│  无法批量提交    │       │  操作类型不可扩展     │
└────────┬────────┘       └──────────┬──────────┘
         │                           │
         └──────────┬────────────────┘
                    ▼
          ┌─────────────────┐
          │    io_uring      │
          │  ✓ 真正异步       │
          │  ✓ 支持所有 I/O   │
          │  ✓ 零拷贝共享内存  │
          │  ✓ 批量提交       │
          │  ✓ 可扩展操作类型  │
          └─────────────────┘
```

## 示例程序

- [posix_aio_demo.c](posix_aio_demo.c) — POSIX AIO 基本用法，展示其局限性

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o posix_aio_demo posix_aio_demo.c -lrt
```
