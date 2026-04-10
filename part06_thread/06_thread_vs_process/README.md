# 6.6 线程 vs 进程 vs 协程

## 三种并发模型对比

| 特性 | 进程 (Process) | 线程 (Thread) | 协程 (Coroutine) |
|------|----------------|---------------|------------------|
| 调度方式 | 内核抢占式 | 内核抢占式 | 用户态协作式 |
| 创建开销 | 高 (~ms) | 中 (~10μs) | 低 (~μs) |
| 上下文切换 | 慢 (TLB flush) | 中等 | 极快 (用户态) |
| 内存隔离 | 完全隔离 | 共享地址空间 | 共享地址空间 |
| 故障隔离 | 强 | 弱 | 弱 |
| 通信方式 | IPC (管道/共享内存/socket) | 共享内存+同步原语 | 直接调用/channel |
| 栈大小 | 大 (~8MB) | 可配置 (~2MB) | 很小 (~KB) |
| 并行能力 | 多核并行 | 多核并行 | 单线程并发* |
| 典型数量 | 数百 | 数千 | 数万~数百万 |

*注：协程本身不能并行，但可以在多个线程上调度协程（如 Go 的 M:N 模型）。

## 何时使用进程

- 需要强故障隔离（一个崩溃不影响其他）
- 运行不可信代码（沙箱）
- 利用 COW (Copy-On-Write) 的 fork 场景
- 如 Nginx worker、Chrome 多进程架构
- 已有独立程序需要组合时

## 何时使用线程

- 需要共享大量数据（无需 IPC 开销）
- CPU 密集型并行计算
- 需要多核并行
- 如数据库连接池、Web 服务器请求处理

## 何时使用协程

- I/O 密集型应用（大量等待网络/磁盘）
- 需要极高并发数（数万连接）
- 事件驱动架构
- 如 Web 服务器、微服务、爬虫

## 协程 (Coroutine)

### 概念

协程是用户态的"轻量级线程"，由程序自身调度而非内核调度。

```
传统线程模型:
  Thread 1 ──→ [阻塞 I/O] ──→ [等待中...] ──→ [数据到达] ──→ 继续

协程模型:
  Coroutine A ──→ [发起 I/O] ──→ yield ──→ ... ──→ [数据到达] ──→ 继续
  Coroutine B ──→ ... ──→ resume ──→ [执行] ──→ yield ──→ ...
  (在同一个线程上交替执行)
```

### ucontext API (POSIX, 已标记为废弃但仍可用)

```c
#include <ucontext.h>

ucontext_t ctx;

getcontext(&ctx);                /* 获取当前上下文 */
makecontext(&ctx, func, 0);     /* 设置上下文入口函数 */
swapcontext(&old_ctx, &new_ctx); /* 切换上下文 */
setcontext(&ctx);                /* 恢复上下文 (不返回) */
```

### 现代协程方案

| 语言/库 | 模型 | 特点 |
|---------|------|------|
| Go goroutine | M:N (多协程:多线程) | runtime 自动调度，channel 通信 |
| Rust async/await | 零开销抽象 | 编译期状态机，需要 runtime (tokio) |
| Python asyncio | 单线程事件循环 | async/await 语法 |
| C libco (腾讯) | 1:1 用户态协程 | hook 系统调用，兼容同步代码 |
| C setjmp/longjmp | 原始跳转 | 不保存完整上下文，需谨慎使用 |
| C ucontext | POSIX 上下文切换 | 完整上下文保存，已标记废弃 |

## Linux 内核视角

```
进程 (fork):
  clone(SIGCHLD)  → 独立地址空间、独立文件表、独立信号处理

线程 (pthread_create):
  clone(CLONE_VM | CLONE_FS | CLONE_FILES | CLONE_SIGHAND | CLONE_THREAD)
  → 共享地址空间、文件表、信号处理

协程:
  无系统调用 → 纯用户态切换 (swapcontext / setjmp/longjmp / 汇编)
```

内核调度器只看到"task_struct"，不区分进程和线程。
协程对内核完全透明。

## 示例文件

| 文件 | 说明 |
|------|------|
| [comparison_bench.c](comparison_bench.c) | 线程创建 vs fork 基准测试 |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o comparison_bench comparison_bench.c
```

## 参考资料

- NPTL 设计文档: Ulrich Drepper, "Designing the New POSIX Thread Library"
- 协程: "Coroutines in C" by Simon Tatham
- Go 调度器: "The Go scheduler" (runtime/proc.go)
