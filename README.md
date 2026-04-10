# Linux 系统编程 —— 从 C 语言基础到高性能网络服务

> 一套完整的 Linux 系统编程学习知识库，涵盖 C 语言强化、文件 I/O、进程、信号、IPC、线程、网络编程、io_uring、容器底层、性能调优等全部核心主题。每个知识点都配有原理讲解、完整可编译的示例代码、实验观察方法和练习题。

---

## 学习路线总览

| 阶段 | 章节 | 说明 |
|------|------|------|
| 基础 | Part 0 | C 语言强化：指针、内存模型、动态内存、结构体、字符串、宏、编译链接 |
| 基础 | Part 1 | 基础概念：用户态/内核态、glibc、工具链、错误处理 |
| 核心 | Part 2 | 文件 I/O：fd 本质、基本 I/O、缓冲、dup/重定向、mmap |
| 核心 | Part 3 | 进程：内存布局、fork/exec/wait、守护进程、调度 |
| 核心 | Part 4 | 信号：信号机制、sigaction、可重入、EINTR、signalfd |
| 核心 | Part 5 | 进程间通信：管道、共享内存、消息队列、信号量、Unix 域套接字 |
| 核心 | Part 6 | 线程：pthread、同步原语、原子操作、死锁 |
| 重点 | Part 7 | 网络编程：TCP/UDP、IO 多路复用、Reactor、零拷贝、高并发服务器 |
| 进阶 | Part 8 | 现代异步 I/O：io_uring 架构与实战 |
| 进阶 | Part 9 | 容器底层：Namespace、Cgroup、迷你容器、seccomp |
| 进阶 | Part 10 | 性能分析与调试：strace、gdb、perf、/proc |

---

## 目录

### 第零部分：C 语言强化（系统编程必备）
- [0.1 指针深入](part00_c_fundamentals/01_pointer_deep_dive/)
- [0.2 内存模型（栈/堆/BSS/数据段/代码段）](part00_c_fundamentals/02_memory_model/)
- [0.3 动态内存管理](part00_c_fundamentals/03_dynamic_memory/)
- [0.4 结构体、联合体、位域、内存对齐](part00_c_fundamentals/04_struct_union_align/)
- [0.5 字符串处理与陷阱](part00_c_fundamentals/05_string_handling/)
- [0.6 宏与预处理](part00_c_fundamentals/06_macro_preprocessing/)
- [0.7 编译链接过程](part00_c_fundamentals/07_compile_and_link/)

### 第一部分：基础概念
- [1.1 用户态 vs 内核态、系统调用机制](part01_basic_concepts/01_userspace_kernel/)
- [1.2 glibc 与系统调用的关系](part01_basic_concepts/02_glibc_syscall/)
- [1.3 工具链：gcc、make、gdb、strace、man](part01_basic_concepts/03_toolchain/)
- [1.4 错误处理：errno、perror、strerror](part01_basic_concepts/04_error_handling/)

### 第二部分：文件 I/O
- [2.1 文件描述符的本质](part02_file_io/01_file_descriptor/)
- [2.2 open/read/write/close/lseek](part02_file_io/02_basic_io/)
- [2.3 标准 I/O 缓冲 vs 系统调用](part02_file_io/03_stdio_vs_sysio/)
- [2.4 dup/dup2 与重定向](part02_file_io/04_dup_redirect/)
- [2.5 文件元数据与目录操作](part02_file_io/05_file_metadata/)
- [2.6 文件锁](part02_file_io/06_file_lock/)
- [2.7 mmap 内存映射](part02_file_io/07_mmap/)

### 第三部分：进程
- [3.1 进程内存布局](part03_process/01_memory_layout/)
- [3.2 fork 与写时复制](part03_process/02_fork_cow/)
- [3.3 exec 家族、wait/waitpid、僵尸/孤儿进程](part03_process/03_exec_wait_zombie/)
- [3.4 进程组、会话、终端](part03_process/04_process_group_session/)
- [3.5 守护进程](part03_process/05_daemon/)
- [3.6 进程调度基础](part03_process/06_scheduling/)

### 第四部分：信号
- [4.1 信号产生、递送、处理流程](part04_signal/01_signal_basics/)
- [4.2 signal vs sigaction](part04_signal/02_signal_vs_sigaction/)
- [4.3 可重入函数与信号安全](part04_signal/03_reentrant/)
- [4.4 信号与系统调用交互（EINTR）](part04_signal/04_eintr/)
- [4.5 signalfd](part04_signal/05_signalfd/)

### 第五部分：进程间通信
- [5.1 管道与 FIFO](part05_ipc/01_pipe_fifo/)
- [5.2 共享内存](part05_ipc/02_shared_memory/)
- [5.3 消息队列、信号量](part05_ipc/03_msgqueue_semaphore/)
- [5.4 Unix 域套接字](part05_ipc/04_unix_socket/)

### 第六部分：线程
- [6.1 pthread 基础](part06_thread/01_pthread_basics/)
- [6.2 同步原语](part06_thread/02_sync_primitives/)
- [6.3 线程取消、TLS](part06_thread/03_cancel_tls/)
- [6.4 原子操作与内存序](part06_thread/04_atomic_memorder/)
- [6.5 死锁、惊群、虚假唤醒](part06_thread/05_deadlock_thundering/)
- [6.6 线程 vs 进程 vs 协程](part06_thread/06_thread_vs_process/)

### 第七部分：网络编程（核心重点）
- [7.1 TCP/IP 协议栈回顾](part07_network/01_tcpip_review/)
- [7.2 socket API](part07_network/02_socket_api/)
- [7.3 TCP/UDP 编程实战](part07_network/03_tcp_udp_practice/)
- [7.4 字节序、sockaddr、getaddrinfo](part07_network/04_byteorder_addr/)
- [7.5 socket 选项](part07_network/05_socket_options/)
- [7.6 阻塞/非阻塞、同步/异步](part07_network/06_blocking_nonblocking/)
- [7.7 I/O 多路复用：select → poll → epoll](part07_network/07_io_multiplexing/)
- [7.8 Reactor 模型](part07_network/08_reactor/)
- [7.9 零拷贝](part07_network/09_zero_copy/)
- [7.10 惊群问题与 SO_REUSEPORT](part07_network/10_thundering_herd/)
- [7.11 实战：手写高并发 echo 服务器](part07_network/11_echo_server/)

### 第八部分：现代异步 I/O
- [8.1 从 AIO 缺陷说起](part08_async_io/01_aio_deficiency/)
- [8.2 io_uring 架构](part08_async_io/02_io_uring_arch/)
- [8.3 io_uring 编程实战](part08_async_io/03_io_uring_practice/)
- [8.4 liburing 使用](part08_async_io/04_liburing/)

### 第九部分：容器底层
- [9.1 Namespace 详解](part09_container/01_namespace/)
- [9.2 clone + unshare 手写迷你容器](part09_container/02_mini_container/)
- [9.3 Cgroup v1 vs v2](part09_container/03_cgroup/)
- [9.4 用 cgroup 限制资源](part09_container/04_cgroup_limit/)
- [9.5 容器网络](part09_container/05_container_network/)
- [9.6 Capability、seccomp](part09_container/06_capability_seccomp/)

### 第十部分：性能分析与调试
- [10.1 strace、ltrace](part10_perf_debug/01_strace_ltrace/)
- [10.2 gdb 调试多进程/多线程](part10_perf_debug/02_gdb_multithread/)
- [10.3 perf](part10_perf_debug/03_perf/)
- [10.4 /proc 文件系统](part10_perf_debug/04_proc_filesystem/)
- [10.5 性能排查案例](part10_perf_debug/05_perf_cases/)

---

## 构建

```bash
# 构建全部
make

# 构建某一章
cd part00_c_fundamentals && make

# 构建某一节
cd part00_c_fundamentals/01_pointer_deep_dive && make

# 清理
make clean
```

## 代码规范

- 标准：C99 / C11
- 编译参数：`gcc -Wall -Wextra -O0 -g`
- 命名：`snake_case`
- 所有代码注释使用英文
- 所有系统调用均检查返回值
- 每个 `.c` 文件都是完整可独立编译运行的程序

## 参考书目

- *Advanced Programming in the UNIX Environment* (APUE), W. Richard Stevens
- *The Linux Programming Interface* (TLPI), Michael Kerrisk
- *UNIX Network Programming*, W. Richard Stevens
- *Computer Systems: A Programmer's Perspective* (CSAPP)
- Linux man pages (`man 2 xxx`, `man 3 xxx`)
