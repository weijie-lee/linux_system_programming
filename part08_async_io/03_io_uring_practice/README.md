# 8.3 io_uring 编程实战

## 概述

本节直接使用系统调用（`syscall()`）操作 io_uring，不依赖任何第三方库。
通过手动管理 SQ/CQ 环形缓冲区，深入理解 io_uring 的底层工作机制。

## 裸系统调用操作步骤

### 1. io_uring_setup — 创建实例

```c
struct io_uring_params params;
memset(&params, 0, sizeof(params));
int ring_fd = syscall(__NR_io_uring_setup, entries, &params);
```

返回值：
- `ring_fd` — io_uring 实例的文件描述符
- `params` 被内核填充，包含 SQ/CQ 的偏移量信息

### 2. mmap — 映射共享内存

需要三次 mmap：
- **SQ ring**：偏移 `IORING_OFF_SQ_RING`
- **CQ ring**：偏移 `IORING_OFF_CQ_RING`
- **SQE 数组**：偏移 `IORING_OFF_SQES`

### 3. 填充 SQE — 描述 I/O 操作

将 SQE 写入 SQE 数组，更新 SQ tail 指针。

### 4. io_uring_enter — 提交并等待

```c
syscall(__NR_io_uring_enter, ring_fd, to_submit, min_complete,
        IORING_ENTER_GETEVENTS, NULL);
```

### 5. 收割 CQE — 获取结果

从 CQ ring 读取 CQE，更新 CQ head 指针。

## SQE/CQE 关键字段

```
SQE (64 bytes):
┌──────────┬──────────┬──────────┬──────────┐
│  opcode  │  flags   │  ioprio  │    fd    │
├──────────┴──────────┴──────────┴──────────┤
│                offset (u64)               │
├───────────────────────────────────────────┤
│             addr / buf_ptr (u64)          │
├───────────────────────────────────────────┤
│      len (u32)     │   op_flags (u32)     │
├────────────────────┴──────────────────────┤
│              user_data (u64)              │
└───────────────────────────────────────────┘

CQE (16 bytes):
┌───────────────────────────────────────────┐
│              user_data (u64)              │
├────────────────────┬──────────────────────┤
│     res (s32)      │    flags (u32)       │
└────────────────────┴──────────────────────┘
```

## 示例程序

- [io_uring_raw.c](io_uring_raw.c) — 使用原始系统调用实现 io_uring 文件读取

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o io_uring_raw io_uring_raw.c
```

无需额外链接库，所有接口通过 `syscall()` 调用。

## 注意事项

- 需要 Linux 5.1+ 内核
- 手动管理 ring buffer 比较繁琐，生产环境推荐使用 liburing
- 本示例重在理解原理，不做性能优化
