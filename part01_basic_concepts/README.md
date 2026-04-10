# 第一部分：基础概念

> 本部分涵盖 Linux 系统编程的基础概念，理解这些概念是后续深入学习文件 I/O、进程、信号、网络编程等核心主题的前提。

---

## 章节概览

| 节号 | 主题 | 核心内容 |
|------|------|----------|
| 1.1 | [用户态 vs 内核态、系统调用机制](01_userspace_kernel/) | CPU 特权级、用户态/内核态切换、系统调用入口（int 0x80 → sysenter → syscall）、系统调用表、上下文切换开销 |
| 1.2 | [glibc 与系统调用的关系](02_glibc_syscall/) | glibc 封装函数、POSIX 兼容、vDSO 加速机制、errno 处理 |
| 1.3 | [工具链：gcc、make、gdb、strace、man](03_toolchain/) | 编译器选项、Makefile 编写、GDB 调试技巧、strace 系统调用跟踪、man 手册查询 |
| 1.4 | [错误处理：errno、perror、strerror](04_error_handling/) | errno 线程局部性、错误检查模式、perror/strerror 使用、健壮的错误处理封装 |

---

## 学习路径

```
1.1 用户态 vs 内核态       理解程序如何与内核交互
       │
       ▼
1.2 glibc 与系统调用       理解 glibc 如何封装系统调用
       │
       ▼
1.3 工具链                 掌握开发、调试、观察工具
       │
       ▼
1.4 错误处理               掌握系统编程的错误处理范式
```

## 构建

```bash
# 构建本部分所有示例
make

# 构建某一节
cd 01_userspace_kernel && make

# 清理
make clean
```

## 前置知识

- 熟悉 C 语言基础（指针、结构体、内存管理）— 参见 [Part 0](../part00_c_fundamentals/)
- 基本了解 Linux 命令行操作
- 了解 x86/x86_64 基本架构（有助于理解特权级和寄存器传参）
