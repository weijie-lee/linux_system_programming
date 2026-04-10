# 3.2 fork 与写时复制

## 概述

`fork()` 是 Unix/Linux 中创建新进程的基本方式。它通过复制调用进程来创建子进程，
而 **写时复制（Copy-on-Write, COW）** 机制使得这个复制过程高效——只在实际写入时
才复制物理内存页。

---

## fork() 语义

```c
#include <unistd.h>
pid_t fork(void);
```

### 核心行为

1. 创建一个与父进程 **几乎完全相同** 的子进程
2. 子进程获得父进程的：
   - 虚拟地址空间的副本（代码段、数据段、堆、栈）
   - 已打开的文件描述符（共享同一底层文件描述）
   - 信号处理方式
   - 环境变量
   - 当前工作目录
3. 子进程 **不同于** 父进程的：
   - PID（新的唯一进程 ID）
   - PPID（父进程的 PID）
   - 进程资源统计归零
   - 挂起信号集清空
   - 文件锁不继承

### 返回值约定

```
fork() 返回值:
  > 0  → 在父进程中, 返回值是子进程的 PID
  = 0  → 在子进程中
  < 0  → 失败 (errno 被设置)
```

```c
pid_t pid = fork();
if (pid < 0) {
    perror("fork");          /* 错误处理 */
} else if (pid == 0) {
    /* 子进程代码 */
} else {
    /* 父进程代码, pid = 子进程PID */
}
```

---

## 写时复制 (COW) 机制

### 为什么需要 COW？

如果 `fork()` 真的复制整个地址空间，开销巨大（一个 1GB 内存的进程 fork 就要复制 1GB）。
实际上，大多数 fork 之后会立即 `exec`，复制的内存会被丢弃，纯属浪费。

### COW 工作原理

```
fork() 之前:
  父进程页表 → 物理页 A, B, C (读写权限)

fork() 之后:
  父进程页表 → 物理页 A, B, C (只读 + COW标记)
  子进程页表 → 物理页 A, B, C (只读 + COW标记)
  引用计数:    A=2, B=2, C=2

父进程写入页 B:
  1. 触发 page fault (缺页异常)
  2. 内核发现是 COW 页
  3. 分配新物理页 B', 复制 B 的内容到 B'
  4. 父进程页表指向 B' (恢复读写权限)
  5. 子进程页表仍指向 B (如果引用计数降为1，恢复读写权限)
  引用计数:    A=2, B=1, B'=1, C=2
```

### 关键点

| 特性 | 说明 |
|------|------|
| 共享物理页 | fork 后父子进程共享所有物理页 |
| 只读保护 | 共享页标记为只读，写入触发缺页 |
| 按需复制 | 只有被写入的页才会被复制 |
| 页粒度 | 复制以页（通常 4KB）为单位 |
| 引用计数 | 内核跟踪每个物理页的引用数 |

---

## 观察 COW 的方法

### 使用 /proc/PID/smaps

```bash
# 查看某个映射的页面统计
cat /proc/<PID>/smaps | grep -A 20 "[heap]"
```

关键字段：
- `Rss` - 驻留在物理内存中的大小
- `Shared_Clean` / `Shared_Dirty` - 与其他进程共享的页
- `Private_Clean` / `Private_Dirty` - 进程私有的页

### 使用 /proc/PID/status

```bash
cat /proc/<PID>/status | grep -E "VmSize|VmRSS|VmData"
```

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [fork_basic.c](fork_basic.c) | 基本 fork 演示：PID、返回值、独立执行 |
| [cow_demo.c](cow_demo.c) | COW 演示：共享变量、写后分离、smaps 对比 |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o fork_basic fork_basic.c
gcc -std=c11 -Wall -Wextra -O0 -g -o cow_demo cow_demo.c

./fork_basic
./cow_demo
```

---

## 关键要点

1. `fork()` 在父进程返回子 PID，在子进程返回 0
2. 子进程是父进程的副本，但拥有独立的 PID 和地址空间
3. COW 使 fork 几乎零开销——只复制页表，不复制物理页
4. 写入触发缺页中断，内核按需复制单个页
5. fork + exec 是创建新程序的经典模式，COW 使其高效
