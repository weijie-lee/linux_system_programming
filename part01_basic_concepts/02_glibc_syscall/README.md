# 1.2 glibc 与系统调用的关系

## 概述

**glibc（GNU C Library）** 是 Linux 上最常用的 C 标准库实现，它在用户程序和内核之间扮演着**桥梁**的角色。几乎所有的 C 程序（包括你用 `gcc` 编译的程序）都动态链接了 glibc。

glibc 的核心职责：

1. **封装系统调用**：为每个系统调用提供 C 函数接口（wrapper function），处理寄存器设置、`syscall` 指令执行和错误码转换。
2. **POSIX 兼容**：提供 POSIX 标准要求的 API，使程序可以跨不同的 Unix-like 系统移植。
3. **性能优化**：通过 vDSO（virtual Dynamic Shared Object）等机制，让某些频繁调用的系统调用无需进入内核。
4. **错误处理**：将内核返回的负数错误码转换为 `errno`，并统一返回 -1。

理解 glibc 如何封装系统调用，有助于你：
- 理解 `strace` 输出和实际函数调用之间的对应关系
- 知道何时使用 glibc 封装、何时需要直接用 `syscall()`
- 理解 vDSO 为何能让 `gettimeofday()` 等调用如此之快

---

## 核心概念

### glibc 封装函数的工作流程

当你在 C 程序中调用 `write(fd, buf, count)` 时，实际经历以下步骤：

```
用户代码                  glibc                         内核
   │                       │                              │
   │  write(fd, buf, n)    │                              │
   │ ─────────────────────→│                              │
   │                       │  1. 设置寄存器:               │
   │                       │     rax = __NR_write (1)     │
   │                       │     rdi = fd                 │
   │                       │     rsi = buf                │
   │                       │     rdx = n                  │
   │                       │  2. syscall 指令             │
   │                       │ ────────────────────────────→│
   │                       │                              │  执行 sys_write()
   │                       │  ←────────────────────────── │  返回值在 rax
   │                       │  3. 检查返回值:               │
   │                       │     if (rax < 0):            │
   │                       │       errno = -rax           │
   │                       │       return -1              │
   │                       │     else:                    │
   │                       │       return rax             │
   │  ←───────────────────│                              │
   │  返回 n 或 -1         │                              │
```

### glibc 的 errno 处理机制

内核系统调用通过 `rax` 返回结果：
- 成功：返回非负值（具体含义取决于系统调用）
- 失败：返回负的错误码（如 -ENOENT = -2, -EACCES = -13）

glibc 的封装函数负责转换：

```c
// glibc 内部的简化逻辑（伪代码）
long __syscall_wrapper(long nr, ...)
{
    long ret = INLINE_SYSCALL(nr, ...);   // 执行 syscall 指令

    if (ret < 0 && ret > -4096) {         // 内核错误码范围
        __set_errno(-ret);                 // 设置 errno（线程局部变量）
        return -1;                         // 统一返回 -1
    }
    return ret;
}
```

> **为什么是 -4096？** Linux 系统调用约定：返回值在 [-4095, -1] 范围内表示错误，其绝对值就是 errno 值。因为有效的用户空间指针或文件描述符不会落在这个范围内。

### POSIX 兼容

glibc 实现了 POSIX.1-2008（及后续版本）标准定义的接口：

| 层次 | 例子 | 说明 |
|------|------|------|
| POSIX 标准 | `open()`, `read()`, `write()`, `fork()` | 跨 Unix 系统的可移植接口 |
| Linux 特有 | `epoll_create()`, `signalfd()`, `io_uring_setup()` | Linux 独有的系统调用 |
| C 标准 | `printf()`, `malloc()`, `strlen()` | ISO C 标准库函数（不涉及系统调用） |

glibc 的一个重要价值是：即使底层内核接口发生变化，glibc 也会尽量保持 API 兼容，使旧程序无需修改即可在新内核上运行。

### vDSO（virtual Dynamic Shared Object）

#### 问题

某些系统调用（如 `gettimeofday()`、`clock_gettime()`、`time()`）被非常频繁地调用，但它们只是读取内核维护的数据，不修改任何状态。对这些调用，每次都进入内核态开销太大。

#### 解决方案

内核将这些函数的代码和所需数据映射到每个进程的用户空间，形成一个**虚拟的共享库** —— **vDSO（virtual Dynamic Shared Object）**：

```
进程虚拟地址空间:
┌──────────────────┐
│    用户代码        │
├──────────────────┤
│    用户堆/栈      │
├──────────────────┤
│    共享库         │  ← libc.so, libpthread.so, ...
├──────────────────┤
│    [vdso]        │  ← 内核注入的虚拟共享库（约 1-2 页）
├──────────────────┤
│    [vvar]        │  ← 内核只读数据页（时钟数据等）
├──────────────────┤
│    ...           │
└──────────────────┘
```

- **[vdso]** 页包含用户态可执行的函数代码（如 `__vdso_gettimeofday`）
- **[vvar]** 页包含内核持续更新的只读数据（如当前时间）
- glibc 的 `gettimeofday()` 检测到 vDSO 可用时，直接调用 vDSO 中的函数
- **整个过程完全在用户态完成**，无需 `syscall` 指令，无需模式切换

#### vDSO 加速的系统调用

| 系统调用 | vDSO 函数 | 说明 |
|----------|-----------|------|
| `gettimeofday()` | `__vdso_gettimeofday` | 获取当前时间 |
| `clock_gettime()` | `__vdso_clock_gettime` | 高精度时钟 |
| `time()` | `__vdso_time` | 获取秒级时间 |
| `getcpu()` | `__vdso_getcpu` | 获取当前 CPU 编号 |

#### 验证 vDSO 映射

```bash
# 查看进程的 vDSO 映射
$ cat /proc/self/maps | grep -E '\[vdso\]|\[vvar\]'
7ffff7fc0000-7ffff7fc4000 r--p 00000000 00:00 0   [vvar]
7ffff7fc4000-7ffff7fc6000 r-xp 00000000 00:00 0   [vdso]

# 查看 vDSO 中导出的符号
$ dd if=/proc/self/mem bs=1 skip=$((0x7ffff7fc4000)) count=8192 2>/dev/null | \
  objdump -T /dev/stdin 2>/dev/null | grep vdso
# 或者更简单地：
$ objdump -T /lib/x86_64-linux-gnu/linux-vdso.so.1 2>/dev/null
```

### glibc 版本与兼容性

```bash
# 查看系统 glibc 版本
$ ldd --version
ldd (GNU libc) 2.35

# 查看程序链接的 glibc
$ ldd /bin/ls | grep libc
    libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6

# 查看 glibc 的符号版本
$ objdump -T /lib/x86_64-linux-gnu/libc.so.6 | grep " write$"
```

---

## 内核视角

### vDSO 的内核实现

内核在进程创建时自动映射 vDSO：

```c
// 简化的内核逻辑
// arch/x86/entry/vdso/vma.c

static int setup_vdso(struct linux_binprm *bprm)
{
    /* 将 vDSO 代码页映射到进程地址空间 */
    vdso_addr = get_unmapped_area(..., vdso_size, ...);
    map_vdso(vdso_addr, vdso_image);

    /* 将 vvar 数据页映射到进程地址空间（只读） */
    vvar_addr = vdso_addr - vvar_size;
    map_vvar(vvar_addr);

    return 0;
}
```

### vvar 数据页

内核通过定时器中断持续更新 vvar 页中的数据：

```c
// 简化示意
struct vdso_data {
    u64     seq;                  // 序列号（用于无锁读取）
    s64     wall_time_sec;        // 墙钟时间（秒）
    s64     wall_time_nsec;       // 墙钟时间（纳秒）
    u64     clock_mode;           // TSC, HPET, etc.
    u64     cycle_last;           // 上次更新时的 TSC 值
    u64     mult, shift;          // TSC → 纳秒的转换参数
    // ...
};
```

vDSO 中的 `__vdso_gettimeofday` 函数读取这些数据，并结合当前 TSC（Time Stamp Counter）值计算精确时间，整个过程无需进入内核。

---

## 代码实战

### 示例 1：glibc 封装 vs 原始系统调用（glibc_vs_raw.c）

本示例比较 glibc 封装和直接 `syscall()` 的行为：

```c
// glibc 封装：自动处理 errno
pid_t pid1 = getpid();

// 直接 syscall：结果相同
pid_t pid2 = (pid_t)syscall(SYS_getpid);

// gettimeofday 通过 vDSO 加速，实际上不会进入内核
struct timeval tv;
gettimeofday(&tv, NULL);  // 在用户态通过 vDSO 完成
```

### 示例 2：vDSO 性能演示（vdso_demo.c）

测量 vDSO 加速调用与真正系统调用的性能差异：

```c
// clock_gettime() 通过 vDSO，极快
for (int i = 0; i < N; i++)
    clock_gettime(CLOCK_MONOTONIC, &ts);

// getpid() 真正进入内核，较慢
for (int i = 0; i < N; i++)
    syscall(SYS_getpid);
```

同时读取 `/proc/self/maps` 展示 vDSO 的内存映射。

---

## 实验观察

### 使用 ldd 查看 glibc 链接

```bash
$ ldd ./glibc_vs_raw
    linux-vdso.so.1 (0x00007ffff7fc4000)    # ← vDSO
    libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6
    /lib64/ld-linux-x86-64.so.2              # ← 动态链接器
```

注意 `linux-vdso.so.1` —— 这就是内核注入的 vDSO，它没有对应的磁盘文件。

### 使用 ltrace 查看 glibc 函数调用

```bash
# ltrace 跟踪用户态库函数调用（与 strace 跟踪系统调用不同）
$ ltrace ./glibc_vs_raw 2>&1 | head -20
getpid()                                = 12345
syscall(39)                             = 12345
gettimeofday(0x7ffd..., NULL)          = 0
clock_gettime(1, 0x7ffd...)            = 0
printf("...")                           = 42
```

### strace 中观察 vDSO 的效果

```bash
# strace 不会显示通过 vDSO 完成的调用！
$ strace -e trace=gettimeofday ./vdso_demo 2>&1 | grep gettimeofday
# 你会发现 gettimeofday 几乎不出现，因为它通过 vDSO 在用户态完成

# 对比：getpid 通过真正的系统调用
$ strace -e trace=getpid -c ./vdso_demo
```

### 使用 perf 观察 vDSO

```bash
# 记录函数调用栈，可以看到 vDSO 函数
$ perf record -g ./vdso_demo
$ perf report
# 在调用栈中可以看到 [vdso] 标记的函数
```

---

## 常见陷阱

### 1. 不理解 vDSO 导致性能分析困惑

```bash
# ❌ 困惑：程序调用了 100 万次 gettimeofday()，但 strace -c 只显示少量
# 原因：gettimeofday() 通过 vDSO 执行，不经过内核，strace 看不到

# ✅ 理解：vDSO 调用是纯用户态操作，strace 无法跟踪
# 如需分析，使用 ltrace 或 perf
```

### 2. 假设所有 glibc 函数都是系统调用

```c
// ❌ 误解：printf 是系统调用
// ✅ 正确：printf 是 glibc 用户态函数，内部可能调用 write() 系统调用
//          但 printf 还会做格式化、缓冲等纯用户态操作

// ❌ 误解：malloc 是系统调用
// ✅ 正确：malloc 是 glibc 用户态内存分配器
//          内部可能调用 brk() 或 mmap() 来向内核申请内存
//          但大多数 malloc 调用只在用户态操作已有的内存池
```

### 3. glibc 版本差异

```c
// ❌ 假设 gettid() 在所有系统上都有 glibc 封装
// glibc 2.30 之前没有 gettid() 封装，需要用 syscall(SYS_gettid)

// ✅ 便携的写法
#include <sys/syscall.h>
pid_t tid = (pid_t)syscall(SYS_gettid);
```

### 4. 静态链接与 vDSO

```bash
# 静态链接的程序也能使用 vDSO，因为 vDSO 是由内核在运行时映射的
$ gcc -static -o test test.c
$ ldd ./test
    not a dynamic executable
# 但内核仍然会映射 vDSO 到进程地址空间
$ cat /proc/$(pgrep test)/maps | grep vdso
# vDSO 映射仍然存在
```

### 5. 混淆 glibc 和 musl

```bash
# Alpine Linux 等使用 musl 而非 glibc
# musl 的系统调用封装方式不同，行为可能有细微差别
# 例如 musl 的 errno 处理和线程实现与 glibc 不同
# 编写可移植代码时要注意这些差异
```

---

## 小节总结

| 概念 | 要点 |
|------|------|
| glibc 角色 | 系统调用的封装层，提供 POSIX 兼容接口 |
| 封装内容 | 设置寄存器、执行 syscall 指令、错误码转 errno、返回值处理 |
| vDSO | 内核注入的用户态共享库，让 gettimeofday 等调用无需进入内核 |
| vvar | 内核持续更新的只读数据页，vDSO 函数读取它来获取时间等信息 |
| errno 机制 | glibc 将内核返回的负数错误码（-ENOENT 等）转换为正数存入线程局部 errno |
| 观察工具 | ldd（查看链接库）、ltrace（跟踪库函数）、strace（跟踪系统调用） |

---

## 练习题

1. **基础**：编写程序调用 `gettimeofday()` 100 万次，用 `strace -c` 统计。你能看到 100 万次 `gettimeofday` 系统调用吗？为什么？

2. **实验**：使用 `ldd` 查看 `/bin/ls`、`/bin/cat`、`/usr/bin/python3` 分别链接了哪些共享库。哪些库出现在所有程序中？

3. **观察**：读取你自己进程的 `/proc/self/maps`，找到 `[vdso]` 和 `[vvar]` 的地址范围。它们分别有多大？权限是什么？

4. **思考**：如果你用 `gcc -static` 编译一个调用 `gettimeofday()` 的程序，vDSO 优化还能生效吗？为什么？（提示：vDSO 是内核映射的，不依赖动态链接器）

5. **进阶**：使用 `ltrace` 和 `strace` 分别跟踪同一个简单程序（如 `hello world`），比较它们的输出。`ltrace` 显示了哪些 `strace` 看不到的调用？反过来呢？
