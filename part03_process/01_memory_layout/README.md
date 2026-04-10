# 3.1 进程内存布局

## 概述

每个 Linux 进程拥有独立的 **虚拟地址空间**（Virtual Address Space），由内核通过页表映射
到物理内存。理解进程内存布局是掌握 fork、exec、共享库加载等机制的基础。

---

## 虚拟地址空间布局（64-bit x86_64）

```
高地址
┌───────────────────────┐ 0x7FFF_FFFF_FFFF (用户空间上限)
│       Stack           │ ← 向低地址增长 (grows downward)
│       ↓↓↓             │
├───────────────────────┤
│                       │
│   (unmapped gap)      │
│                       │
├───────────────────────┤
│   Memory Mapping      │ ← mmap, 共享库, 匿名映射
│   Segment             │
├───────────────────────┤
│                       │
│   (unmapped gap)      │
│                       │
├───────────────────────┤
│       ↑↑↑             │
│       Heap            │ ← 向高地址增长 (grows upward)
│   (brk/sbrk/mmap)    │
├───────────────────────┤
│       BSS             │ ← 未初始化全局/静态变量 (zeroed)
├───────────────────────┤
│       Data            │ ← 已初始化全局/静态变量
├───────────────────────┤
│       Text (Code)     │ ← 可执行代码 (read-only + execute)
├───────────────────────┤
低地址                     0x0000_0000_0000 (保留，NULL 指针区)
```

### 各段详解

| 段名 | 内容 | 权限 | 说明 |
|------|------|------|------|
| **Text** | 机器代码 | r-x | 只读+可执行，多进程可共享 |
| **Data** | 已初始化的全局/静态变量 | rw- | 如 `int g = 42;` |
| **BSS** | 未初始化的全局/静态变量 | rw- | 内核初始化为 0，不占 ELF 文件空间 |
| **Heap** | 动态分配的内存 | rw- | malloc/free 管理，brk 或 mmap 扩展 |
| **mmap** | 内存映射区域 | 可变 | 共享库、文件映射、匿名大块分配 |
| **Stack** | 函数调用栈 | rw- | 局部变量、返回地址、函数参数 |

---

## /proc/PID/maps 分析

`/proc/self/maps` 或 `/proc/<PID>/maps` 可查看进程的完整内存映射：

```
地址范围              权限  偏移     设备   inode   路径
55a3c8400000-55a3c8401000 r--p 00000000 08:01 1234  /usr/bin/myapp
55a3c8401000-55a3c8402000 r-xp 00001000 08:01 1234  /usr/bin/myapp   ← text
55a3c8402000-55a3c8403000 r--p 00002000 08:01 1234  /usr/bin/myapp
55a3c8403000-55a3c8404000 rw-p 00003000 08:01 1234  /usr/bin/myapp   ← data
55a3c9500000-55a3c9521000 rw-p 00000000 00:00 0     [heap]
7f8a12000000-7f8a12200000 rw-p 00000000 00:00 0                      ← anon mmap
7ffd4e300000-7ffd4e321000 rw-p 00000000 00:00 0     [stack]
7ffd4e3fe000-7ffd4e400000 r-xp 00000000 00:00 0     [vdso]
```

权限字段含义：
- `r` = 可读, `w` = 可写, `x` = 可执行
- `p` = 私有 (private/COW), `s` = 共享 (shared)

---

## 栈大小限制

Linux 默认栈大小通常为 **8MB**，可通过 `ulimit` 查看和修改：

```bash
# 查看当前栈大小限制 (单位: KB)
ulimit -s
# 输出: 8192

# 临时修改为 16MB
ulimit -s 16384

# 查看所有资源限制
ulimit -a
```

编程方式使用 `getrlimit`/`setrlimit`：

```c
#include <sys/resource.h>

struct rlimit rl;
getrlimit(RLIMIT_STACK, &rl);
printf("soft=%lu, hard=%lu\n", rl.rlim_cur, rl.rlim_max);
```

---

## ASLR (Address Space Layout Randomization)

ASLR 是一种安全机制，每次运行程序时随机化各段的起始地址，防止攻击者预测地址。

```bash
# 查看当前 ASLR 设置
cat /proc/sys/kernel/randomize_va_space
# 0 = 关闭, 1 = 部分随机化, 2 = 完全随机化(默认)

# 临时关闭 ASLR（需要 root）
echo 0 > /proc/sys/kernel/randomize_va_space

# 单次运行禁用 ASLR
setarch $(uname -m) -R ./my_program
```

ASLR 随机化的区域：
- **Stack** 起始地址
- **mmap** 基地址（影响共享库加载地址）
- **Heap** 起始地址（ASLR=2 时）
- **PIE 可执行文件** 的 text/data 段基地址

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [proc_memory.c](proc_memory.c) | 打印各段地址、读取 /proc/self/maps、展示 ASLR 效果 |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o proc_memory proc_memory.c

# 运行多次观察 ASLR 效果
./proc_memory
./proc_memory

# 禁用 ASLR 后对比
setarch $(uname -m) -R ./proc_memory
```

---

## 关键要点

1. 虚拟地址空间让每个进程"看到"完整的独立地址空间
2. Text 段只读共享，Data/BSS 进程私有
3. Stack 从高地址向低增长，Heap 从低地址向高增长
4. `/proc/PID/maps` 是诊断内存问题的利器
5. ASLR 通过随机化地址提高安全性，但调试时可临时关闭
