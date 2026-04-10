# 1.1 用户态 vs 内核态、系统调用机制

## 概述

操作系统最核心的设计之一是**将用户程序与内核隔离**。这种隔离通过 CPU 硬件提供的特权级（Privilege Levels）机制实现，保证了：

- **保护性**：用户程序无法直接访问内核数据结构或硬件，防止恶意或错误的程序破坏系统。
- **稳定性**：一个用户进程崩溃不会导致整个系统崩溃。
- **安全性**：内核作为资源的唯一仲裁者，可以实施访问控制策略。

用户程序需要内核服务（如文件读写、网络通信、进程创建）时，必须通过**系统调用（System Call）**这一受控接口进入内核态。系统调用是用户态与内核态之间唯一合法的"大门"。

理解用户态/内核态的区分以及系统调用的底层机制，是学习 Linux 系统编程的第一步。

---

## 核心概念

### CPU 特权级（Privilege Rings）

x86/x86_64 处理器提供了 4 个特权级（Ring 0 ~ Ring 3）：

```
        ┌──────────────────────┐
        │      Ring 3          │  ← 用户态（User Mode）
        │   用户应用程序        │     最低特权级
        ├──────────────────────┤
        │      Ring 2          │  ← Linux 不使用
        ├──────────────────────┤
        │      Ring 1          │  ← Linux 不使用
        ├──────────────────────┤
        │      Ring 0          │  ← 内核态（Kernel Mode）
        │   操作系统内核        │     最高特权级
        └──────────────────────┘
```

Linux 只使用两个特权级：
- **Ring 0（内核态）**：可以执行所有 CPU 指令，访问所有内存地址，直接操作硬件。
- **Ring 3（用户态）**：只能执行非特权指令，只能访问用户空间内存，不能直接执行 `in`/`out`、`cli`/`sti`、`hlt` 等特权指令。

CPU 通过 **CS 寄存器的低 2 位**（CPL，Current Privilege Level）来标识当前特权级：
- CPL = 0 → 内核态
- CPL = 3 → 用户态

### 用户态与内核态的内存隔离

在 x86_64 Linux 上，虚拟地址空间划分如下：

```
0xFFFFFFFFFFFFFFFF ┌────────────────────┐
                   │    内核空间          │  128 TB
                   │  （所有进程共享）     │
0xFFFF800000000000 ├────────────────────┤
                   │   不可用地址孔洞     │  (canonical hole)
0x00007FFFFFFFFFFF ├────────────────────┤
                   │    用户空间          │  128 TB
                   │ （每个进程独立）      │
0x0000000000000000 └────────────────────┘
```

- 用户态代码只能访问用户空间（低地址）。
- 内核态代码可以访问全部地址空间。
- 试图在用户态访问内核空间地址会触发 **段错误（Segmentation Fault）**。

### 用户态 → 内核态切换的触发方式

| 触发方式 | 说明 |
|----------|------|
| **系统调用** | 用户程序主动请求内核服务（唯一合法入口） |
| **异常（Exception）** | 如缺页异常（Page Fault）、除零错误、非法指令 |
| **硬件中断（Interrupt）** | 外部设备触发（键盘、网卡、定时器等） |

### 系统调用机制的演进

Linux 在 x86 架构上的系统调用入口经历了三代演进：

#### 第一代：`int 0x80`（软中断）

```nasm
; 32-bit Linux syscall convention
mov eax, 4          ; syscall number: sys_write
mov ebx, 1          ; fd = STDOUT
mov ecx, msg        ; buf
mov edx, len        ; count
int 0x80            ; trigger syscall via interrupt
```

**缺点**：软中断需要经过完整的中断处理流程（IDT 查找、保存全部寄存器、特权级切换），开销很大（约数百个 CPU 周期）。

#### 第二代：`sysenter`/`sysexit`（Intel 快速系统调用）

Intel Pentium II 引入的专用指令，跳过 IDT 查找，直接从预设的 MSR 寄存器读取内核入口地址。开销约为 `int 0x80` 的 1/4。

#### 第三代：`syscall`/`sysret`（AMD64，当前标准）

x86_64 架构使用的系统调用指令，是目前 64 位 Linux 的标准方式：

```nasm
; 64-bit Linux syscall convention (System V AMD64 ABI)
mov rax, 1          ; syscall number: sys_write
mov rdi, 1          ; arg1: fd = STDOUT
mov rsi, msg        ; arg2: buf
mov rdx, len        ; arg3: count
syscall             ; fast system call entry
```

**参数传递约定（x86_64）**：

| 寄存器 | 用途 |
|--------|------|
| `rax` | 系统调用号 |
| `rdi` | 第 1 个参数 |
| `rsi` | 第 2 个参数 |
| `rdx` | 第 3 个参数 |
| `r10` | 第 4 个参数 |
| `r8`  | 第 5 个参数 |
| `r9`  | 第 6 个参数 |
| `rax` | 返回值 |

> 注意：系统调用使用 `r10` 而非 `rcx` 传递第 4 个参数，因为 `syscall` 指令会用 `rcx` 保存返回地址。

### 系统调用表

内核维护一个**系统调用表（sys_call_table）**，本质是一个函数指针数组，索引就是系统调用号：

```c
// 简化示意
const sys_call_ptr_t sys_call_table[] = {
    [0]   = sys_read,
    [1]   = sys_write,
    [2]   = sys_open,
    [39]  = sys_getpid,
    [60]  = sys_exit,
    // ... 共 300+ 个系统调用
};
```

系统调用号定义在 `<asm/unistd_64.h>` 中（用户空间可通过 `<sys/syscall.h>` 获取）。

### 上下文切换开销

一次系统调用的完整过程：

```
用户态                                    内核态
  │                                         │
  │  1. 设置寄存器（系统调用号 + 参数）       │
  │  2. 执行 syscall 指令 ──────────────────→│
  │                                         │  3. 保存用户态上下文
  │                                         │  4. 查找 sys_call_table
  │                                         │  5. 执行内核函数
  │                                         │  6. 恢复用户态上下文
  │  ←──────────────────── 7. sysret 返回    │
  │  8. 检查返回值                           │
```

**典型开销**（现代 x86_64，使用 `syscall` 指令）：
- 单次系统调用：约 **50-200 纳秒**（取决于具体系统调用）
- `getpid()` 等简单调用：约 50-100 ns
- `read()`/`write()` 等涉及 I/O 的调用：可能达到微秒级（取决于 I/O 设备）

虽然单次开销不大，但在高频调用场景（如逐字节读写文件），累积开销非常可观。这就是为什么需要用户态缓冲（如 stdio 的缓冲区）。

---

## 内核视角

### entry_64.S —— 系统调用入口

当用户态执行 `syscall` 指令时，CPU 跳转到内核中 `MSR_LSTAR` 寄存器指向的地址，在 Linux 内核中对应 `arch/x86/entry/entry_64.S` 中的 `entry_SYSCALL_64`：

```nasm
; 简化的 entry_SYSCALL_64（伪代码）
entry_SYSCALL_64:
    swapgs                      ; 切换到内核的 GS 基址（per-cpu 数据）
    mov [rsp_scratch], rsp      ; 保存用户态栈指针
    mov rsp, [kernel_stack]     ; 切换到内核栈

    ; 保存用户态寄存器到内核栈（pt_regs 结构）
    push rcx                    ; 用户态 RIP（syscall 保存在 rcx）
    push r11                    ; 用户态 RFLAGS
    push rdi, rsi, rdx, ...    ; 系统调用参数

    ; 检查系统调用号是否合法
    cmp rax, NR_syscalls
    jae bad_syscall

    ; 通过系统调用表分派
    call [sys_call_table + rax*8]

    ; 返回值已在 rax 中
    ; 恢复用户态寄存器
    ; ...
    sysretq                     ; 返回用户态
```

### syscall dispatcher（系统调用分派器）

内核中的实际分派逻辑（C 代码简化）：

```c
// arch/x86/entry/common.c (simplified)
static void do_syscall_64(struct pt_regs *regs)
{
    unsigned long nr = regs->orig_ax;  // 系统调用号

    if (likely(nr < NR_syscalls)) {
        regs->ax = sys_call_table[nr](regs);  // 调用对应的内核函数
    } else {
        regs->ax = -ENOSYS;  // 无效的系统调用号
    }
}
```

### pt_regs —— 用户态上下文

内核用 `struct pt_regs` 保存进入内核时的全部用户态寄存器：

```c
struct pt_regs {
    unsigned long r15, r14, r13, r12;
    unsigned long rbp, rbx;
    unsigned long r11, r10, r9, r8;
    unsigned long rax, rcx, rdx, rsi, rdi;
    unsigned long orig_ax;     // 原始系统调用号
    unsigned long rip;         // 用户态返回地址
    unsigned long cs, eflags;
    unsigned long rsp, ss;     // 用户态栈
};
```

---

## API 详解

### `syscall()` —— 通用系统调用接口

```c
#include <unistd.h>
#include <sys/syscall.h>

long syscall(long number, ...);
```

**参数**：
- `number`：系统调用号（如 `SYS_write`、`SYS_getpid`、`__NR_write`）
- `...`：系统调用的参数（最多 6 个）

**返回值**：
- 成功：取决于具体系统调用
- 失败：返回 -1 并设置 `errno`

**使用场景**：
- glibc 没有提供封装的新系统调用
- 需要直接使用系统调用号的场景
- 教学目的，理解系统调用机制

**系统调用号常量**：

```c
#include <sys/syscall.h>    // SYS_xxx 宏
// 或
#include <asm/unistd.h>     // __NR_xxx 宏

// 两者等价：
// SYS_write == __NR_write == 1  (on x86_64)
// SYS_getpid == __NR_getpid == 39
```

---

## 代码实战

### 示例 1：直接系统调用（syscall_direct.c）

本示例绕过 glibc 封装函数，直接使用 `syscall()` 进行系统调用：

```c
// 使用 syscall() 直接调用 write 和 getpid
long pid = syscall(SYS_getpid);
syscall(SYS_write, STDOUT_FILENO, buf, len);
```

**要点**：
- 展示系统调用的本质——通过编号调用内核函数
- `syscall()` 本身是 glibc 提供的薄封装，最终会执行 `syscall` 指令
- 参数通过寄存器传递给内核

### 示例 2：封装 vs 直接调用对比（syscall_wrapper.c）

比较 glibc 封装函数和直接 `syscall()` 的结果与性能：

```c
// glibc wrapper
pid_t pid1 = getpid();

// raw syscall
pid_t pid2 = (pid_t)syscall(SYS_getpid);

// pid1 == pid2，结果完全一致
```

**要点**：
- glibc 封装增加的开销极小
- glibc 负责将返回值中的错误码转换为 `errno`
- 某些系统调用（如 `gettimeofday()`）通过 vDSO 优化，根本不需要真正进入内核

---

## 实验观察

### 使用 strace 观察系统调用

`strace` 是观察程序系统调用行为的最佳工具：

```bash
# 基本用法：跟踪所有系统调用
$ strace ./syscall_direct

# 只跟踪特定系统调用
$ strace -e trace=write,getpid ./syscall_direct

# 显示系统调用耗时
$ strace -T ./syscall_direct

# 统计系统调用次数和耗时
$ strace -c ./syscall_direct
```

**典型输出**：

```
execve("./syscall_direct", ...) = 0
...
getpid()                        = 12345
write(1, "PID via syscall(SYS_getpid): 12"..., 42) = 42
write(1, "Hello from syscall(SYS_write)!\n", 31) = 31
exit_group(0)                   = ?
```

### 观察系统调用号

```bash
# 查看系统调用号定义
$ grep -E "^#define __NR_(write|getpid|read|open)" /usr/include/asm/unistd_64.h

# 或者使用 ausyscall 工具
$ ausyscall --dump | head -20
```

### 使用 /proc/pid/syscall 观察

```bash
# 在一个终端运行 sleep 100
$ sleep 100 &
[1] 12345

# 在另一个终端查看该进程当前阻塞在哪个系统调用上
$ cat /proc/12345/syscall
35 0x... 0x... ...
# 35 = __NR_nanosleep
```

---

## 常见陷阱

### 1. 频繁系统调用导致性能问题

```c
// ❌ 错误：逐字节写入，每次调用 write() 都是一次系统调用
for (int i = 0; i < len; i++) {
    write(fd, &buf[i], 1);  // 极慢！
}

// ✅ 正确：一次性写入整个缓冲区
write(fd, buf, len);

// ✅ 更好：使用标准 I/O 库的缓冲
fprintf(fp, "%s", buf);  // 用户态缓冲，减少系统调用次数
```

### 2. 不必要的系统调用

```c
// ❌ 在循环中反复调用 getpid()（虽然 glibc 有缓存，但仍是坏习惯）
for (int i = 0; i < 1000000; i++) {
    pid_t pid = getpid();
    do_something(pid);
}

// ✅ 缓存结果
pid_t pid = getpid();
for (int i = 0; i < 1000000; i++) {
    do_something(pid);
}
```

### 3. 误解系统调用返回值

```c
// ❌ write() 不保证一次写完所有数据
ssize_t n = write(fd, buf, len);
// n 可能 < len（短写），需要循环处理

// ✅ 完整写入
ssize_t total = 0;
while (total < len) {
    ssize_t n = write(fd, buf + total, len - total);
    if (n < 0) {
        if (errno == EINTR) continue;  // 被信号中断，重试
        perror("write");
        break;
    }
    total += n;
}
```

### 4. 混淆用户态函数与系统调用

```c
// printf() 不是系统调用！它是 glibc 提供的用户态函数。
// printf() 内部最终会调用 write() 系统调用，但会先在用户态缓冲。
printf("hello");    // 可能不会立即触发 write()
fflush(stdout);     // 强制刷新缓冲，此时才调用 write()
```

---

## 面试高频题

### Q1：用户态和内核态有什么区别？为什么要区分？

**答**：用户态（Ring 3）和内核态（Ring 0）是 CPU 提供的两个不同特权级。用户态不能执行特权指令（如直接操作硬件、修改页表），不能访问内核空间内存。区分的目的是保护系统稳定性和安全性——用户程序只能通过系统调用这一受控接口请求内核服务，内核可以检查参数合法性、实施权限控制。

### Q2：系统调用的完整流程是什么？

**答**：以 x86_64 `write()` 为例：
1. 用户态：glibc 将参数放入寄存器（rdi=fd, rsi=buf, rdx=count），系统调用号放入 rax（=1）
2. 执行 `syscall` 指令，CPU 切换到 Ring 0，跳转到 `entry_SYSCALL_64`
3. 内核保存用户态上下文（pt_regs），切换到内核栈
4. 通过 `sys_call_table[rax]` 分派到 `sys_write()` 内核函数
5. `sys_write()` 执行实际工作（VFS → 文件系统 → 设备驱动）
6. 返回值放入 rax，恢复用户态上下文，执行 `sysret` 返回用户态
7. glibc 检查返回值，若为负数则设置 `errno` 为 `-rax` 并返回 -1

### Q3：为什么 `syscall` 指令比 `int 0x80` 快？

**答**：`int 0x80` 是通用的软中断机制，需要查找 IDT（中断描述符表）、保存完整上下文、经过中断处理通路。而 `syscall` 是专门为系统调用设计的指令，直接从 MSR 寄存器读取内核入口地址，只保存必要的寄存器（RIP → RCX, RFLAGS → R11），省去了 IDT 查找和完整中断框架的开销。

### Q4：一次系统调用的开销大约多少？如何减少？

**答**：现代 x86_64 上，一次简单系统调用（如 `getpid()`）约 50-100 纳秒。减少方法包括：
- 批量操作代替逐次调用（如 `writev()` 代替多次 `write()`）
- 使用用户态缓冲（stdio 库）
- 利用 vDSO 避免真正进入内核（如 `gettimeofday()`）
- 使用 `io_uring` 等异步接口批量提交 I/O 请求

### Q5：如何查看一个进程正在执行哪个系统调用？

**答**：
- `strace -p <pid>`：动态跟踪进程的系统调用
- `cat /proc/<pid>/syscall`：查看进程当前阻塞在哪个系统调用上
- `strace -c -p <pid>`：统计系统调用的次数和耗时

---

## 小节总结

| 概念 | 要点 |
|------|------|
| 特权级 | Linux 使用 Ring 0（内核态）和 Ring 3（用户态），CPU 通过 CS 寄存器 CPL 位标识 |
| 系统调用 | 用户态进入内核态的唯一合法途径 |
| 调用机制 | x86_64 使用 `syscall`/`sysret` 指令，参数通过 rdi/rsi/rdx/r10/r8/r9 传递 |
| 系统调用表 | 内核中的函数指针数组，以系统调用号为索引 |
| 开销 | 约 50-200 ns/次，高频场景需要注意优化 |
| 观察工具 | strace、/proc/pid/syscall |

---

## 练习题

1. **基础**：使用 `syscall()` 函数直接调用 `SYS_gettid`（获取线程 ID），并与 `getpid()` 的返回值比较。在单线程程序中它们是否相同？为什么？

2. **实验**：编写一个程序分别用 `write(STDOUT_FILENO, ...)` 写出 "Hello\n" 一百万次，记录总耗时。然后改用 `printf()` + 最后 `fflush()` 做同样的事，比较耗时差异。分析原因。

3. **观察**：使用 `strace -c` 分析 `ls -la /tmp` 命令的系统调用统计。哪个系统调用被调用次数最多？哪个耗时最长？

4. **思考**：为什么 Linux 选择只使用 Ring 0 和 Ring 3，而不使用 Ring 1 和 Ring 2？（提示：考虑可移植性和设计简洁性）

5. **进阶**：查阅 Linux 内核源码 `arch/x86/entry/entry_64.S` 中的 `entry_SYSCALL_64` 函数，找到 `swapgs` 指令，解释它的作用。
