# Part 6: 线程 (Thread)

本部分系统地介绍 Linux 下 POSIX 线程编程的核心知识，从基础创建到高级同步原语，
涵盖原子操作、内存序、常见并发陷阱，以及线程/进程/协程的对比选型。

## 目录

| 章节 | 主题 | 关键内容 |
|------|------|----------|
| [6.1 pthread 基础](01_pthread_basics/) | 线程创建与管理 | pthread_create/join/detach, 线程属性, clone() |
| [6.2 同步原语](02_sync_primitives/) | mutex、条件变量、读写锁、自旋锁、信号量 | 竞态条件, 互斥锁, 条件变量, 读写锁, 自旋锁, POSIX 信号量 |
| [6.3 线程取消与 TLS](03_cancel_tls/) | 线程取消、线程本地存储 | pthread_cancel, cleanup handler, __thread, pthread_key_* |
| [6.4 原子操作与内存序](04_atomic_memorder/) | C11 原子操作, 内存屏障 | atomic_*, memory_order_*, CAS, GCC built-in atomics |
| [6.5 死锁、惊群、虚假唤醒](05_deadlock_thundering/) | 常见并发陷阱 | Coffman 条件, lock ordering, thundering herd, spurious wakeup |
| [6.6 线程 vs 进程 vs 协程](06_thread_vs_process/) | 并发模型对比 | 创建开销, 上下文切换, 内存隔离, ucontext, 现代协程 |

## 编译说明

所有示例代码使用 C11 标准，编译时需链接 pthread 库：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o <output> <source.c>
```

部分原子操作示例可能还需要 `-latomic`：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -latomic -o <output> <source.c>
```

## 学习路线

```
6.1 pthread 基础
 │
 ├──→ 6.2 同步原语 ──→ 6.4 原子操作与内存序
 │         │
 │         └──→ 6.5 死锁、惊群、虚假唤醒
 │
 ├──→ 6.3 线程取消与 TLS
 │
 └──→ 6.6 线程 vs 进程 vs 协程
```

建议先掌握 6.1 基础，然后学习 6.2 同步原语，再深入 6.4 原子操作和 6.5 并发陷阱。
6.3 和 6.6 可独立学习。
