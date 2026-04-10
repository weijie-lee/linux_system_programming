# 6.1 pthread 基础

## 线程 vs 进程

| 特性 | 进程 (Process) | 线程 (Thread) |
|------|----------------|---------------|
| 地址空间 | 独立 | 共享 |
| 创建开销 | 高 (需要复制页表等) | 低 (共享大部分资源) |
| 上下文切换 | 较慢 (TLB flush) | 较快 (共享地址空间) |
| 通信方式 | IPC (pipe, shm, socket) | 直接读写共享内存 |
| 故障隔离 | 强 (一个崩溃不影响其他) | 弱 (一个崩溃全部崩溃) |
| 资源共享 | 文件描述符需显式传递 | 自动共享 fd、堆、全局变量 |

### 线程共享的资源
- 代码段 (.text)
- 数据段 (.data, .bss)
- 堆 (heap)
- 文件描述符表
- 信号处理函数
- 进程 ID, 进程组 ID
- 当前工作目录

### 线程私有的资源
- 线程 ID (tid)
- 寄存器组（包括 PC、SP）
- 栈 (stack)
- errno
- 信号掩码 (signal mask)
- 线程本地存储 (TLS)

## NPTL (Native POSIX Threads Library)

Linux 2.6+ 使用 NPTL 实现 POSIX 线程：
- 1:1 线程模型（每个用户线程对应一个内核线程）
- 使用 `clone()` 系统调用创建线程
- 使用 `futex()` 实现高效同步
- 符合 POSIX 1003.1c 标准

```
用户空间:  Thread A    Thread B    Thread C
              |           |           |
内核空间:  Task A      Task B      Task C   (clone() 创建)
              \          |          /
               +--- Process ---+
```

## 核心 API

### pthread_create — 创建线程

```c
int pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                   void *(*start_routine)(void *), void *arg);
```
- `thread`: 输出参数，存储新线程 ID
- `attr`: 线程属性，NULL 表示默认
- `start_routine`: 线程入口函数
- `arg`: 传给入口函数的参数
- 返回 0 成功，非 0 错误码（不设置 errno）

### pthread_join — 等待线程结束

```c
int pthread_join(pthread_t thread, void **retval);
```
- 阻塞调用线程，等待目标线程终止
- `retval` 获取线程返回值
- 类似进程的 `waitpid()`

### pthread_detach — 分离线程

```c
int pthread_detach(pthread_t thread);
```
- 分离后线程终止时自动释放资源
- 不可再 join
- 适用于不需要获取线程返回值的场景

### pthread_self — 获取自身线程 ID

```c
pthread_t pthread_self(void);
```

## 线程属性 (pthread_attr_t)

```c
pthread_attr_t attr;
pthread_attr_init(&attr);

/* 常用属性设置 */
pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);  /* 分离状态 */
pthread_attr_setstacksize(&attr, 1024 * 1024);                /* 栈大小 */
pthread_attr_setguardsize(&attr, 4096);                       /* 栈保护区大小 */
pthread_attr_setschedpolicy(&attr, SCHED_FIFO);               /* 调度策略 */

pthread_attr_destroy(&attr);  /* 用完后销毁 */
```

## clone() 系统调用

`pthread_create()` 底层调用 `clone()`：

```c
/* 线程创建时 clone 的典型 flags */
clone(child_fn, child_stack,
      CLONE_VM |        /* 共享虚拟内存 */
      CLONE_FS |        /* 共享文件系统信息 */
      CLONE_FILES |     /* 共享文件描述符表 */
      CLONE_SIGHAND |   /* 共享信号处理函数 */
      CLONE_THREAD |    /* 同一线程组 */
      CLONE_SYSVSEM |   /* 共享 System V 信号量 */
      CLONE_PARENT_SETTID |
      CLONE_CHILD_CLEARTID,
      parent_tidptr);
```

`fork()` 则使用不同的 flags，不共享这些资源。

## 示例文件

| 文件 | 说明 |
|------|------|
| [thread_create.c](thread_create.c) | 创建多线程，传递参数，共享全局数据 |
| [thread_join.c](thread_join.c) | 线程 join 获取返回值，detach 演示 |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o thread_create thread_create.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o thread_join thread_join.c
```

## 注意事项

1. **pthread 函数返回错误码**：不像系统调用设置 errno，pthread 函数直接返回错误码
2. **线程函数签名**：必须是 `void *(*)(void *)`，参数和返回值都是 `void *`
3. **传递参数注意生命周期**：不要传递栈上临时变量的地址给线程
4. **主线程退出**：main 返回或调用 `exit()` 会终止所有线程
5. **pthread_exit()**：只终止调用线程，不影响其他线程
