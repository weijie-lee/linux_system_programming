# Part 8: 现代异步 I/O (Modern Async I/O)

本篇从传统 POSIX AIO 和 Linux Native AIO 的缺陷出发，深入讲解 `io_uring` 这一革命性的异步 I/O 框架——
它的内核-用户态共享环形缓冲区架构、零系统调用提交模式，以及基于 `liburing` 的高效编程实践。

## 目录

| 章节 | 主题 | 关键内容 |
|------|------|----------|
| [8.1 从 AIO 缺陷说起](01_aio_deficiency/) | AIO Deficiencies | POSIX AIO 用户态线程池、Linux Native AIO 仅支持 O_DIRECT |
| [8.2 io_uring 架构](02_io_uring_arch/) | io_uring Architecture | SQ/CQ 环形缓冲区、共享内存、SQPOLL 模式 |
| [8.3 io_uring 编程实战](03_io_uring_practice/) | io_uring Raw Programming | 直接使用 syscall 操作 io_uring |
| [8.4 liburing 使用](04_liburing/) | liburing Usage | liburing API、Echo Server 实战 |

## 编译

```bash
make          # 编译所有示例
make clean    # 清理
```

## 内核版本要求

- io_uring: Linux 5.1+
- SQPOLL: Linux 5.4+
- 建议使用 Linux 5.10+ 以获得完整特性支持
