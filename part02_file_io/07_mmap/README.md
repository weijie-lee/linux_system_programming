# 2.7 mmap 内存映射

---

## 概述

`mmap` (memory-mapped I/O) 是 Linux 系统编程中最强大的 I/O 机制之一。它将文件（或其他对象）直接映射到进程的虚拟地址空间，使得访问文件数据就像访问内存一样简单——通过指针解引用即可读写，无需 `read`/`write` 系统调用。

mmap 的应用场景广泛：

- **高性能文件 I/O**：零拷贝（zero-copy）文件访问
- **进程间共享内存**：MAP_SHARED 让多个进程共享同一物理页
- **动态链接器**：加载共享库 (.so)
- **内存分配器**：malloc 底层使用 mmap 分配大块内存
- **数据库引擎**：直接将数据文件映射到内存

> **学习目标**：理解 mmap 的虚拟内存原理，掌握 MAP_SHARED 和 MAP_PRIVATE 的区别，能够用 mmap 实现文件 I/O 和进程间通信。

---

## 核心概念

### 1. mmap 的工作原理

```
进程虚拟地址空间                    物理内存              磁盘
┌───────────────────┐
│ Stack             │
│ ...               │
│ ┌───────────────┐ │
│ │ mmap 映射区域  │─────┐
│ │ 0x7f...0000   │ │    │
│ │ 0x7f...1000   │─│────│──► ┌─────────────┐
│ │ 0x7f...2000   │ │    │    │ 物理页框     │◄───► ┌──────────┐
│ │ 0x7f...3000   │─│────│──► │ (page frame) │      │ 文件数据  │
│ └───────────────┘ │    │    └─────────────┘      │ 在磁盘上  │
│ ...               │    │                          └──────────┘
│ Heap              │    │
│ Data/BSS          │    ▼
│ Text              │  页表 (page table)
└───────────────────┘  虚拟地址 → 物理地址映射

访问流程:
1. 进程访问 mmap 区域的虚拟地址 (如 ptr[100])
2. MMU 查页表
3. 如果对应物理页不存在 → 缺页异常 (page fault)
4. 内核从磁盘读入文件数据到物理页框
5. 更新页表，重新执行访问
6. 后续访问直接命中物理页（无系统调用开销）
```

### 2. mmap API

```c
#include <sys/mman.h>

void *mmap(void *addr, size_t length, int prot, int flags,
           int fd, off_t offset);

int munmap(void *addr, size_t length);

int msync(void *addr, size_t length, int flags);

int mprotect(void *addr, size_t length, int prot);

int madvise(void *addr, size_t length, int advice);
```

### 3. mmap 参数详解

**prot — 内存保护标志**：

| 标志 | 说明 |
|------|------|
| `PROT_READ` | 可读 |
| `PROT_WRITE` | 可写 |
| `PROT_EXEC` | 可执行 |
| `PROT_NONE` | 不可访问 |

**flags — 映射类型**：

| 标志 | 说明 |
|------|------|
| `MAP_SHARED` | 共享映射：修改会写回文件，其他映射同一文件的进程可见 |
| `MAP_PRIVATE` | 私有映射：修改不影响文件（写时复制 COW） |
| `MAP_ANONYMOUS` | 匿名映射：不关联文件，内存初始化为零 |
| `MAP_FIXED` | 精确映射到 addr 地址（危险，可能覆盖已有映射） |
| `MAP_POPULATE` | 预先触发缺页，将所有页加载到内存（减少后续缺页） |
| `MAP_HUGETLB` | 使用大页（huge pages） |
| `MAP_NORESERVE` | 不预留 swap 空间 |

### 4. MAP_SHARED vs MAP_PRIVATE

```
MAP_SHARED (共享映射):
┌─────────────┐     ┌─────────────┐
│ 进程 A       │     │ 进程 B       │
│ mmap(SHARED) │     │ mmap(SHARED) │
│ ptr_a ───────┼──┐  │ ptr_b ───────┼──┐
└─────────────┘  │  └─────────────┘  │
                 │                    │
                 ▼                    ▼
              ┌──────────────────────────┐
              │    同一组物理页           │◄──► 磁盘文件
              │  A 的修改 B 立即可见      │
              │  修改最终写回文件         │
              └──────────────────────────┘

MAP_PRIVATE (私有映射 + 写时复制):
┌─────────────┐     ┌─────────────┐
│ 进程 A       │     │ 进程 B       │
│ mmap(PRIVATE)│     │ mmap(PRIVATE)│
│ 只读时共享   │     │ 只读时共享   │
│              │     │              │
│ 写入时:      │     │              │
│ ┌──────────┐ │     │              │
│ │ 私有副本  │ │     │              │
│ │ (COW)    │ │     │              │
│ └──────────┘ │     │              │
└─────────────┘     └─────────────┘
  修改不影响文件          不受 A 影响
```

### 5. 四种映射组合

| 标志组合 | 说明 | 典型用途 |
|---------|------|---------|
| `MAP_SHARED` + 文件 | 共享文件映射 | 进程间共享文件数据，IPC |
| `MAP_PRIVATE` + 文件 | 私有文件映射 | 加载共享库 (.so 的 .text 段) |
| `MAP_SHARED \| MAP_ANONYMOUS` | 共享匿名映射 | 父子进程间共享内存 (IPC) |
| `MAP_PRIVATE \| MAP_ANONYMOUS` | 私有匿名映射 | malloc 大块分配、进程私有内存 |

### 6. msync — 同步映射到磁盘

```c
int msync(void *addr, size_t length, int flags);

/* flags: */
MS_SYNC      /* 同步写入，等待完成后返回 */
MS_ASYNC     /* 异步写入，标记为脏页后立即返回 */
MS_INVALIDATE /* 使同一文件的其他映射失效（强制重新从磁盘读取） */
```

对于 MAP_SHARED 映射，修改最终会写回磁盘，但时间不确定。`msync` 强制立即同步。

### 7. munmap — 解除映射

```c
int munmap(void *addr, size_t length);
```

- 解除 `[addr, addr+length)` 范围的映射
- MAP_SHARED 的脏页会写回（但时机不确定，建议先 msync）
- 进程退出时所有映射自动解除

---

## mmap vs read/write 性能对比

```
read/write 路径 (传统 I/O):
  用户空间 buf ←── copy_to_user ←── 页缓存 ←── 磁盘
                    (一次拷贝)

mmap 路径:
  用户空间直接访问 ←── 页表映射 ←── 页缓存 ←── 磁盘
                    (零拷贝!)

mmap 优势:
  ✓ 省去 copy_to_user/copy_from_user 的拷贝开销
  ✓ 不需要 read/write 系统调用
  ✓ 随机访问友好（不需要 lseek）
  ✓ 内核自动管理页缓存

mmap 劣势:
  ✗ 首次访问触发缺页异常（有开销）
  ✗ 小文件不划算（页面粒度 4KB）
  ✗ 映射建立/解除有开销
  ✗ 对顺序大文件读取，read + readahead 可能更好
  ✗ 错误处理困难（SIGBUS 信号代替返回值）
```

**经验法则**：

- 随机访问大文件 → mmap
- 顺序处理整个文件 → read（配合适当的缓冲区大小）
- 进程间共享数据 → mmap (MAP_SHARED)
- 小文件（< 几个页面）→ read/write

---

## SIGBUS 信号

当 mmap 映射区域出现访问错误时，内核发送 SIGBUS 信号：

```c
/* 常见触发 SIGBUS 的场景 */

/* 1. 文件被截断（其他进程 truncate 了文件） */
int fd = open("file", O_RDWR);
char *p = mmap(NULL, 8192, PROT_READ, MAP_SHARED, fd, 0);
/* 此时另一进程执行 truncate("file", 0) */
char c = p[4096];  /* SIGBUS! 文件已不足 4096 字节 */

/* 2. 映射超出文件大小（但在同一页内） */
/* 文件大小 100 字节，映射 4096 字节 */
/* 访问 p[0]~p[99] 正常，p[100]~p[4095] 内容为零（同一页内） */
/* 但访问 p[4096] 触发 SIGBUS（超出页边界且无对应文件数据） */
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `mmap_file.c` | 将文件映射到内存，读取/修改内容，用 msync 刷新 |
| `mmap_shared.c` | 用 MAP_SHARED\|MAP_ANONYMOUS 实现父子进程间共享内存通信 |

编译方式：

```bash
make              # build all
./mmap_file
./mmap_shared
make clean        # cleanup
```

---

## 常见陷阱

### 1. 映射长度必须 > 0

```c
/* BUG: mapping empty file */
int fd = open("empty_file", O_RDWR | O_CREAT | O_TRUNC, 0644);
void *p = mmap(NULL, 0, PROT_READ, MAP_SHARED, fd, 0);
/* EINVAL: length cannot be 0 */

/* CORRECT: extend file first */
ftruncate(fd, 4096);
void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
```

### 2. offset 必须页对齐

```c
/* BUG: offset not page-aligned */
void *p = mmap(NULL, 100, PROT_READ, MAP_SHARED, fd, 100);
/* EINVAL: offset must be multiple of page size (4096) */

/* CORRECT */
long page_size = sysconf(_SC_PAGESIZE);  /* typically 4096 */
void *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
```

### 3. MAP_PRIVATE 修改不写回文件

```c
/* Common mistake: expecting MAP_PRIVATE to save changes */
char *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
p[0] = 'X';    /* modifies private copy */
munmap(p, size);
/* File on disk is UNCHANGED */

/* Use MAP_SHARED to write back to file */
```

### 4. 忘记 munmap

```c
/* mmap without munmap -- address space leak */
for (int i = 0; i < 100000; i++) {
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    /* forgot munmap(p, 4096) -- virtual address space exhausted */
}
```

### 5. 使用已 munmap 的地址

```c
char *p = mmap(NULL, 4096, PROT_READ, MAP_SHARED, fd, 0);
munmap(p, 4096);
char c = p[0];  /* SIGSEGV! use-after-unmap */
```

---

## 练习题

1. **文件搜索**：用 mmap 将一个文本文件映射到内存，实现一个简单的 `grep` 功能：在映射的内存中搜索指定字符串，打印包含该字符串的行。

2. **文件拷贝**：用 mmap 实现文件拷贝。将源文件和目标文件都 mmap，然后 memcpy。与 read/write 方式比较性能。

3. **共享计数器**：父进程创建一个 MAP_SHARED|MAP_ANONYMOUS 的共享内存区域，其中包含一个整数计数器。fork 出 10 个子进程，每个子进程将计数器加 1000 次。验证最终计数器的值（需要原子操作或锁）。

4. **mmap 与 SIGBUS**：创建一个 100 字节的文件，mmap 映射 8192 字节。访问偏移 0-99（文件范围内）、100-4095（同页但超出文件）、4096+（第二页）。观察哪些访问触发 SIGBUS。安装 SIGBUS 信号处理器来优雅地处理这种情况。

5. **大文件随机读取对比**：创建一个 100MB 的文件，分别用 lseek+read 和 mmap 进行 10000 次随机位置读取（每次读 4 字节）。测量两种方式的耗时差异。
