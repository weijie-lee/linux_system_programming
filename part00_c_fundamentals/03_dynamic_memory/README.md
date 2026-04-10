# 0.3 动态内存管理

## 概述

在 C 语言程序中，变量存储有三种基本方式：

| 方式 | 位置 | 生命周期 | 大小限制 |
|------|------|----------|----------|
| 自动变量（局部变量） | 栈（stack） | 函数执行期间 | 通常 8 MB（`ulimit -s`） |
| 静态/全局变量 | 数据段/BSS 段 | 程序整个运行期 | 编译时确定 |
| 动态分配 | 堆（heap） | 手动控制 | 受限于虚拟地址空间 |

**为什么需要动态内存？**

1. **大小在编译时未知** —— 例如读取一个文件，文件大小运行时才确定。
2. **生命周期跨越函数边界** —— 函数返回后数据仍需存在（栈帧已销毁）。
3. **栈空间有限** —— 默认 8 MB，分配大数组会导致栈溢出（`SIGSEGV`）。
4. **数据结构需要灵活增长** —— 链表、树、动态数组等。

```c
/* Stack overflow example — DO NOT do this */
void bad(void) {
    int arr[4 * 1024 * 1024]; /* 16 MB on stack -> SIGSEGV */
    arr[0] = 1;
}
```

动态内存管理是 C 语言系统编程中最重要也最容易出错的环节。掌握它的底层原理、正确用法和常见陷阱，是写出可靠系统程序的基础。

---

## 核心概念

### 堆（Heap）的本质

堆不是一个硬件概念，而是**用户态内存分配器**管理的一段虚拟内存区域。在 Linux 上，glibc 的 `ptmalloc2` 是默认的内存分配器。

```
高地址
┌─────────────────────┐
│       Stack          │  ← 向低地址增长
│         ↓            │
│                      │
│       (空闲)          │
│                      │
│         ↑            │
│       Heap           │  ← 向高地址增长
├─────────────────────┤
│  BSS (未初始化全局)    │
├─────────────────────┤
│  Data (已初始化全局)   │
├─────────────────────┤
│  Text (代码段)        │
└─────────────────────┘
低地址
```

### glibc 内存分配器（ptmalloc2）内部机制

当你调用 `malloc(100)` 时，并不是每次都触发系统调用。glibc 维护了一套复杂的**用户态缓存机制**：

#### Chunk（块）

每次 `malloc` 返回的内存块前面都有一个 **chunk header**（metadata），记录了块的大小和状态：

```
       chunk (malloc 内部管理)           用户拿到的指针
       ┌─────────────┬─────────┐       ↓
       │ prev_size    │ size |P │       ┌──────────────┐
       │ (8 bytes)    │(8 bytes)│       │  user data   │
       └─────────────┴─────────┘       │  ...         │
                                        └──────────────┘
```

- `prev_size`：前一个（物理相邻的）空闲 chunk 的大小。
- `size`：当前 chunk 的大小（包括 header）。最低位 `P` 表示前一个 chunk 是否在使用中。
- 用户拿到的指针指向 header 之后的 user data 区域。

这也是为什么 `free(ptr)` 不需要传大小 —— 分配器从 `ptr` 前面的 header 读取。

#### Bins（空闲链表）

`free()` 释放的内存不一定立即归还内核，而是放入不同的 **bins** 中以便复用：

| Bin 类型 | 大小范围 | 数据结构 | 说明 |
|----------|----------|----------|------|
| **Fast bins** | ≤ 160 bytes（默认） | 单链表（LIFO） | 不合并相邻块，速度最快 |
| **Small bins** | < 512 bytes（64位） | 双向链表（FIFO） | 精确匹配大小 |
| **Large bins** | ≥ 512 bytes | 双向链表（按大小排序） | 最佳适配 |
| **Unsorted bin** | 任意 | 双向链表 | 刚释放的块先放这里，作为缓冲 |
| **Tcache** | ≤ 1032 bytes | 单链表（per-thread） | glibc 2.26+ 线程本地缓存 |

#### Arena（分配区）

- **主分配区（main arena）**：使用 `brk/sbrk` 管理，每个进程只有一个。
- **非主分配区（thread arena）**：使用 `mmap` 管理，多线程环境下每个线程可以有自己的 arena，减少锁竞争。

分配流程简化版：

```
malloc(n)
  │
  ├─ n ≤ TCACHE_MAX? → 从 tcache 取
  │
  ├─ n ≤ FASTBIN_MAX? → 从 fast bin 取
  │
  ├─ n < SMALLBIN_MAX? → 从 small bin 取
  │
  ├─ 合并 fast bins → 放入 unsorted bin → 遍历 unsorted bin 尝试分配
  │
  ├─ 从 large bin 取
  │
  ├─ 切割 top chunk（brk 管理的大块）
  │
  └─ n ≥ MMAP_THRESHOLD (128KB)? → 直接 mmap
```

---

## 内核视角

用户态的 `malloc` 最终通过两个系统调用向内核申请内存：

### brk / sbrk

```c
#include <unistd.h>

int brk(void *addr);            /* 设置 program break 到 addr */
void *sbrk(intptr_t increment); /* 将 program break 增加 increment 字节 */
```

- **program break** 是堆的边界。`brk` 将其设置到指定地址，`sbrk` 增量调整。
- 主分配区的小块内存都通过 `brk` 扩展堆来获取。
- `brk` 只能**线性增长**，不能在中间释放 —— 所以 glibc 自己管理空闲列表。

### mmap（用于大块分配）

```c
void *mmap(void *addr, size_t length, int prot, int flags,
           int fd, off_t offset);
```

- 当分配大小 ≥ `MMAP_THRESHOLD`（默认 128 KB）时，glibc 调用 `mmap` 直接映射一段匿名内存。
- `free()` 时通过 `munmap` 归还，**不会出现堆碎片**。
- 但 `mmap/munmap` 的开销比从 bins 复用大得多（需要修改页表、可能 TLB flush）。

### 缺页异常（Page Fault）

`brk` 和 `mmap` 只是建立了虚拟地址到物理内存的**映射承诺**。实际的物理页面分配发生在**首次访问**时：

1. CPU 访问 `malloc` 返回的虚拟地址。
2. MMU 发现页表中没有对应的物理页 → 触发**缺页异常**（page fault）。
3. 内核分配一个物理页，更新页表，返回用户态继续执行。

这就是 Linux 的 **lazy allocation**（延迟分配）策略，也叫 **overcommit** —— `malloc` 成功不代表物理内存真的够用。

可通过 `/proc/sys/vm/overcommit_memory` 控制策略：
- `0`：启发式判断（默认）
- `1`：永远不拒绝（总是 overcommit）
- `2`：严格模式，不超过 swap + 物理内存 × overcommit_ratio

---

## API 详解

### malloc

```c
#include <stdlib.h>
void *malloc(size_t size);
```

- **功能**：分配 `size` 字节的未初始化内存。
- **返回值**：成功返回对齐到 `_Alignof(max_align_t)` 的指针（通常 16 字节对齐）；失败返回 `NULL` 并设置 `errno` 为 `ENOMEM`。
- **注意**：返回的内存**未初始化**，内容是不确定的。
- **`malloc(0)`**：行为是实现定义的，可能返回 `NULL` 也可能返回一个唯一指针（不可解引用）。

```c
int *p = malloc(10 * sizeof(int));
if (p == NULL) {
    perror("malloc");
    exit(EXIT_FAILURE);
}
/* use p */
free(p);
```

### calloc

```c
#include <stdlib.h>
void *calloc(size_t nmemb, size_t size);
```

- **功能**：分配 `nmemb × size` 字节的内存，并**全部初始化为 0**。
- **优势**：
  - 自动检查 `nmemb × size` 的**整数溢出**（如果溢出返回 `NULL`）。
  - 对于大块内存，内核通过 zero-page COW 优化，`calloc` 可能比 `malloc` + `memset` 更快。
- **返回值**：同 `malloc`。

```c
int *arr = calloc(100, sizeof(int));
/* arr[0] ~ arr[99] 全部为 0 */
```

### realloc

```c
#include <stdlib.h>
void *realloc(void *ptr, size_t size);
```

- **功能**：将 `ptr` 指向的内存块调整为 `size` 字节。
- **行为**：
  - 如果新 size 更大：可能原地扩展，也可能分配新块并拷贝旧数据。
  - 如果新 size 更小：通常原地收缩（多余部分释放）。
  - 如果 `ptr == NULL`：等价于 `malloc(size)`。
  - 如果 `size == 0`：行为是实现定义的（C11 起为未定义行为）。
- **返回值**：成功返回新指针（可能与 `ptr` 不同！）；失败返回 `NULL`，**原 `ptr` 仍然有效**。

⚠️ **经典陷阱**：

```c
/* WRONG — if realloc fails, we lose the original pointer! */
p = realloc(p, new_size);

/* CORRECT — use a temporary pointer */
void *tmp = realloc(p, new_size);
if (tmp == NULL) {
    /* p is still valid, handle error */
    free(p);
    return -1;
}
p = tmp;
```

### free

```c
#include <stdlib.h>
void free(void *ptr);
```

- **功能**：释放 `ptr` 指向的内存块（必须是 `malloc/calloc/realloc` 返回的）。
- **`free(NULL)`**：合法，什么都不做。
- **`free` 之后**：`ptr` 变成悬垂指针（dangling pointer），不得再使用。
- **注意**：`free` 不会将 `ptr` 设为 `NULL`，建议手动设置：`p = NULL;`

### aligned_alloc（C11）

```c
#include <stdlib.h>
void *aligned_alloc(size_t alignment, size_t size);
```

- **功能**：分配 `size` 字节、按 `alignment` 对齐的内存。
- **要求**：
  - `alignment` 必须是 2 的幂。
  - `size` 必须是 `alignment` 的整数倍（C11 标准要求）。
- **使用场景**：SIMD 指令需要 32/64 字节对齐，DMA 缓冲需要页对齐等。

```c
/* Allocate 1024 bytes, 64-byte aligned (e.g., for cache line) */
void *buf = aligned_alloc(64, 1024);
if (buf == NULL) {
    perror("aligned_alloc");
    exit(EXIT_FAILURE);
}
/* use buf */
free(buf); /* normal free works */
```

POSIX 还提供 `posix_memalign`（更早的接口）：

```c
int posix_memalign(void **memptr, size_t alignment, size_t size);
/* Returns 0 on success, error code on failure (does NOT set errno) */
```

---

## 代码实战

本节提供三个完整的演示程序：

### 1. `malloc_free_demo.c` —— 基础动态内存分配

演示 `malloc`、`calloc`、`free` 的标准用法：
- 分配内存并检查返回值
- `malloc` 返回的内存未初始化 vs `calloc` 自动清零
- 正确释放内存的流程

```bash
gcc -Wall -Wextra -std=c11 -O0 -g -o malloc_free_demo malloc_free_demo.c
./malloc_free_demo
```

### 2. `realloc_demo.c` —— realloc 与动态数组

演示 `realloc` 的使用模式：
- 构建一个按需增长的动态数组
- 用临时指针处理 `realloc` 失败的正确模式
- 缩小与扩大内存块

```bash
gcc -Wall -Wextra -std=c11 -O0 -g -o realloc_demo realloc_demo.c
./realloc_demo
```

### 3. `memory_leak_demo.c` —— 常见内存错误

故意展示常见错误，配合 `valgrind` 检测：
- 内存泄漏（忘记 `free`）
- Use-after-free
- Double free（注释中展示）

```bash
gcc -Wall -Wextra -std=c11 -O0 -g -o memory_leak_demo memory_leak_demo.c
valgrind --leak-check=full ./memory_leak_demo
```

---

## 实验观察

### 实验 1：用 strace 观察系统调用

```bash
# Compile the demo
gcc -Wall -Wextra -std=c11 -O0 -g -o malloc_free_demo malloc_free_demo.c

# Trace brk and mmap calls
strace -e trace=brk,mmap,munmap ./malloc_free_demo
```

你会观察到：
1. 程序启动时，`brk(NULL)` 获取当前 program break。
2. 第一次 `malloc` 触发 `brk(新地址)` 一次性扩展堆（通常 132 KB）。
3. 后续小块 `malloc` 不再触发系统调用（从 bins 中分配）。
4. 大块分配（≥ 128 KB）触发 `mmap`。

```bash
# 验证大块分配使用 mmap
strace -e trace=brk,mmap,munmap -o /dev/stderr \
    sh -c 'python3 -c "
import ctypes
libc = ctypes.CDLL(None)
# Small allocation — uses brk
p1 = libc.malloc(100)
# Large allocation — uses mmap
p2 = libc.malloc(256 * 1024)
libc.free(p1)
libc.free(p2)
"'
```

### 实验 2：用 valgrind 检测内存问题

```bash
# Compile with debug info (critical for valgrind)
gcc -Wall -Wextra -std=c11 -O0 -g -o memory_leak_demo memory_leak_demo.c

# Run with valgrind
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes \
    ./memory_leak_demo
```

Valgrind 报告解读：

```
==12345== HEAP SUMMARY:
==12345==     in use at exit: 400 bytes in 1 blocks   ← 泄漏的内存
==12345==   total heap usage: 3 allocs, 2 frees       ← allocs > frees = 有泄漏
==12345==
==12345== 400 bytes in 1 blocks are definitely lost in loss record 1 of 1
==12345==    at 0x4C2BBAF: malloc (vg_replace_malloc.c:299)
==12345==    by 0x40066A: leak_example (memory_leak_demo.c:XX)  ← 泄漏位置
```

### 实验 3：观察 /proc/[pid]/maps

```bash
# In one terminal, run a program that pauses
./malloc_free_demo &
PID=$!

# In another terminal, examine memory mappings
cat /proc/$PID/maps

# Look for [heap] region — this is managed by brk
# Look for anonymous mmap regions — large allocations
```

---

## 常见陷阱

### 陷阱 1：内存泄漏（Memory Leak）

```c
void process_data(void) {
    char *buf = malloc(1024);
    if (some_condition)
        return;       /* BUG: forgot to free buf! */
    /* ... */
    free(buf);
}
```

**后果**：长时间运行的程序（如服务器）内存持续增长，最终 OOM 被内核杀死。

**防范**：
- 使用 valgrind / AddressSanitizer（`-fsanitize=address`）定期检查。
- 养成"谁分配谁释放"的习惯。
- 函数中只在一个出口释放（用 `goto cleanup` 模式）。

```c
/* goto cleanup pattern */
int process_data(void) {
    int ret = -1;
    char *buf = malloc(1024);
    if (buf == NULL)
        return -1;

    char *buf2 = malloc(2048);
    if (buf2 == NULL)
        goto cleanup_buf;

    /* ... do work ... */
    ret = 0;

    free(buf2);
cleanup_buf:
    free(buf);
    return ret;
}
```

### 陷阱 2：Double Free

```c
free(p);
free(p);  /* Undefined Behavior! */
```

**后果**：破坏 malloc 的内部数据结构（bins 链表），导致后续分配返回重叠的块，进而导致数据损坏、崩溃，甚至被利用为安全漏洞。

**防范**：`free` 后立即将指针设为 `NULL`。`free(NULL)` 是安全的。

```c
free(p);
p = NULL;
```

### 陷阱 3：Use-After-Free

```c
free(p);
p->next = NULL;  /* Undefined Behavior! */
```

**后果**：读到被其他分配覆盖的数据，或写坏其他分配的数据。这是最常见的安全漏洞类型之一。

### 陷阱 4：堆缓冲区溢出

```c
char *buf = malloc(10);
strcpy(buf, "this string is way too long for the buffer");
/* Overwrite adjacent chunk headers → heap corruption */
```

**后果**：覆盖相邻 chunk 的 metadata，导致 `free` 或后续 `malloc` 崩溃。

### 陷阱 5：realloc 丢失原指针

```c
/* WRONG */
p = realloc(p, new_size);  /* If realloc fails, p is NULL, old memory is leaked */

/* CORRECT */
void *tmp = realloc(p, new_size);
if (tmp == NULL) {
    free(p);  /* or handle error while keeping p */
    return;
}
p = tmp;
```

### 陷阱 6：不检查 malloc 返回值

```c
int *arr = malloc(n * sizeof(int));
arr[0] = 42;  /* If malloc returned NULL → SIGSEGV */
```

在 overcommit 模式下，`malloc` 极少返回 `NULL`（除非虚拟地址空间耗尽）。但在嵌入式系统、容器受限环境中，内存很可能不足。**始终检查返回值**。

### 陷阱 7：整数溢出导致分配过小

```c
size_t n = get_user_input();    /* e.g., 0x100000001 on 32-bit */
int *arr = malloc(n * sizeof(int)); /* overflow → allocates tiny buffer */
```

**防范**：使用 `calloc(n, sizeof(int))` 它会内部检查溢出。或手动检查：

```c
if (n > SIZE_MAX / sizeof(int)) {
    /* overflow */
}
```

---

## 面试高频题

### Q1：malloc 的底层实现原理？

**要点**：glibc 的 ptmalloc2 在用户态维护多级空闲链表（tcache → fast bins → small/large bins → unsorted bin）。底层通过 `brk` 系统调用扩展堆（小块），或通过 `mmap` 映射匿名内存（大块，默认 ≥ 128 KB）。物理内存通过缺页异常延迟分配。

### Q2：malloc 和 calloc 的区别？

**要点**：
1. 参数不同：`calloc(nmemb, size)` vs `malloc(total_size)`。
2. `calloc` 初始化为 0，`malloc` 不初始化。
3. `calloc` 检查 `nmemb × size` 的整数溢出。
4. 对于大块内存，`calloc` 可能利用内核的 zero-page 优化，性能优于 `malloc + memset`。

### Q3：free 之后内存会立即归还操作系统吗？

**要点**：不一定。
- 小块内存（通过 `brk` 分配）：放入 bins 缓存复用，不归还 OS。只有堆顶的大片连续空闲区域可能通过 `brk` 收缩归还。
- 大块内存（通过 `mmap` 分配）：`free` 时直接 `munmap` 归还 OS。
- 可以通过 `malloc_trim(0)` 手动触发堆收缩。

### Q4：什么是内存碎片？如何缓解？

**要点**：
- **外部碎片**：空闲内存总量足够，但不连续，无法满足大块请求。
- **内部碎片**：分配的块比请求的大（对齐、最小块限制）。
- 缓解方法：使用内存池、对象池；选择合适的分配器（jemalloc、tcmalloc）；减少频繁的小块分配/释放。

### Q5：多线程环境下 malloc 是线程安全的吗？

**要点**：glibc 的 `malloc` 是线程安全的。ptmalloc2 使用多 arena + 锁机制。glibc 2.26+ 引入了 per-thread tcache，进一步减少锁竞争。但在高并发场景下，ptmalloc2 的锁竞争仍然是瓶颈，可以考虑 jemalloc 或 tcmalloc。

### Q6：AddressSanitizer 和 Valgrind 的区别？

| | AddressSanitizer (`-fsanitize=address`) | Valgrind (memcheck) |
|---|---|---|
| 实现方式 | 编译时插桩 | 运行时二进制翻译 |
| 性能开销 | ~2x | ~10-20x |
| 检测范围 | 越界、UAF、double free、leak | 同上 + 未初始化读取 |
| 需要重新编译 | 是 | 否 |

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 四大函数 | `malloc`（分配未初始化）、`calloc`（分配并清零）、`realloc`（调整大小）、`free`（释放） |
| 底层系统调用 | 小块 → `brk/sbrk`；大块（≥128KB）→ `mmap` |
| glibc 分配器 | ptmalloc2：chunk + bins (tcache / fast / small / large / unsorted) + arena |
| 物理内存 | 延迟分配（lazy allocation），首次访问触发缺页异常 |
| 必须检查返回值 | `malloc/calloc/realloc` 都可能返回 `NULL` |
| realloc 安全模式 | 用临时指针接收返回值，失败时原指针仍有效 |
| free 后设 NULL | 防止 dangling pointer 被误用 |
| 检测工具 | Valgrind（无需重编译）、AddressSanitizer（编译时插桩，更快） |
| goto cleanup | C 语言中管理多资源释放的经典模式 |

---

## 练习题

1. **动态字符串拼接**：编写函数 `char *str_concat(const char *s1, const char *s2)`，使用 `malloc` 分配恰好足够的内存来存放 `s1` 和 `s2` 的拼接结果（含 `\0`）。调用方负责 `free`。思考：为什么不能返回栈上的局部数组？

2. **动态矩阵**：编写函数 `int **matrix_alloc(int rows, int cols)` 分配一个 `rows × cols` 的二维整数矩阵，并全部初始化为 0。再编写 `void matrix_free(int **mat, int rows)` 释放它。使用 valgrind 验证没有内存泄漏。

3. **实现简易 `vector`**：实现一个结构体 `struct int_vector`，支持 `push_back`、`get`、`size`、`destroy` 操作。内部使用 `realloc` 按倍增策略（capacity 翻倍）增长。测试插入 100000 个元素并验证正确性。

4. **strace 实验**：编写一个程序，先 `malloc(100)` 再 `malloc(256 * 1024)`，用 `strace -e trace=brk,mmap,munmap` 运行，记录并解释输出中 `brk` 和 `mmap` 调用的区别。

5. **内存泄漏修复**：以下代码存在内存泄漏，找出泄漏位置并修复：
   ```c
   char *read_line(FILE *fp) {
       char *buf = malloc(256);
       if (buf == NULL) return NULL;
       if (fgets(buf, 256, fp) == NULL) {
           return NULL;  /* Where is the bug? */
       }
       return buf;
   }
   ```
