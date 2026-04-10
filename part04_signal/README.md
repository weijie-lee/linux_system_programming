# Part 4: 信号 (Signal)

信号是 Linux 进程间异步通知的基本机制。内核或其他进程通过信号通知目标进程
发生了某种事件——用户按下 Ctrl+C、子进程退出、非法内存访问、定时器到期等。

理解信号机制是编写健壮系统程序的必备基础：不正确的信号处理会导致竞态条件、
不可重入 bug、被中断的系统调用丢失数据等难以调试的问题。

---

## 目录

| 章节 | 主题 | 目录 |
|------|------|------|
| [4.1 信号产生、递送、处理流程](01_signal_basics/) | 信号编号、产生方式、pending/mask/disposition、处理流程 | `01_signal_basics/` |
| [4.2 signal vs sigaction](02_signal_vs_sigaction/) | signal() 的缺陷、sigaction() 优势、SA_SIGINFO、信号掩码 | `02_signal_vs_sigaction/` |
| [4.3 可重入函数与信号安全](03_reentrant/) | async-signal-safe 函数、volatile sig_atomic_t、安全模式 | `03_reentrant/` |
| [4.4 信号与系统调用交互（EINTR）](04_eintr/) | 慢系统调用中断、EINTR 重试循环、SA_RESTART | `04_eintr/` |
| [4.5 signalfd](05_signalfd/) | 同步信号处理、signalfd API、与 epoll 集成 | `05_signalfd/` |

---

## 编译约定

本部分所有 C 代码均采用以下编译选项：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o <output> <source.c>
```

- **C11 标准**：使用 `-std=c11`
- **全部警告**：`-Wall -Wextra`
- **无优化**：`-O0` 便于调试和观察行为
- **调试信息**：`-g` 支持 GDB 调试

## 学习路线

```
信号基础 (4.1)
    │
    ▼
signal vs sigaction (4.2)
    │
    ├──────────────────────┐
    ▼                      ▼
可重入与信号安全 (4.3)    EINTR (4.4)
    │                      │
    └──────────┬───────────┘
               ▼
         signalfd (4.5)
```

建议按顺序学习 4.1 → 4.2 → 4.3，之后 4.4 可并行阅读。
4.5 (signalfd) 是现代化的替代方案，建议在理解传统信号机制后再学习。
