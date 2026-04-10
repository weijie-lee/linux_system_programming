# 2.1 文件描述符的本质（file/inode/dentry 三张表）

---

## 概述

文件描述符（file descriptor, fd）是 Linux 系统编程中最基础的概念。每当你调用 `open()`、`socket()`、`pipe()` 等系统调用时，内核返回一个小的非负整数——这就是文件描述符。但这个数字背后隐藏着一套精密的三级数据结构体系。

理解这套体系对于掌握以下知识至关重要：

- 为什么 `dup(fd)` 后两个 fd 共享同一个文件偏移量？
- 为什么 `fork()` 后父子进程的 fd 也共享偏移量？
- 为什么两个进程各自 `open()` 同一文件后偏移量独立？
- 为什么 `close()` 不一定释放内核资源？

> **学习目标**：掌握 fd → struct file → inode 三级结构及其关系，理解 fd 的分配规则，能够用 `/proc/self/fd` 观察运行时状态。

---

## 核心概念

### 1. 三级结构总览

Linux 内核维护三层数据结构来管理打开的文件：

```
进程 A (task_struct)              进程 B (task_struct)
┌──────────────────┐              ┌──────────────────┐
│ files_struct      │              │ files_struct      │
│ ┌──────────────┐ │              │ ┌──────────────┐ │
│ │ fd_array[]   │ │              │ │ fd_array[]   │ │
│ │ 0: ──────────────────┐       │ │ 0: ──────────────────┐
│ │ 1: ──────────────┐   │       │ │ 1: ──────────────┐   │
│ │ 2: ──────────┐   │   │       │ │ 2: ──────────┐   │   │
│ │ 3: ────┐     │   │   │       │ │ 3: ────┐     │   │   │
│ └────────│─────│───│───│─┘     │ └────────│─────│───│───│─┘
└──────────│─────│───│───│─┘     └──────────│─────│───│───│─┘
           │     │   │   │                  │     │   │   │
           ▼     ▼   ▼   ▼                  ▼     ▼   ▼   ▼
    ┌──────────────────────────── 系统级打开文件表 ────────────────────────┐
    │                        (struct file 数组)                           │
    │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐                │
    │  │ struct file  │  │ struct file  │  │ struct file  │  ...          │
    │  │ f_pos: 100   │  │ f_pos: 0     │  │ f_pos: 50   │               │
    │  │ f_flags: R   │  │ f_flags: W   │  │ f_flags: RW  │              │
    │  │ f_count: 2   │  │ f_count: 3   │  │ f_count: 1   │              │
    │  │ f_op: ───────│  │ f_op: ───────│  │ f_op: ───────│              │
    │  │ f_inode:─┐   │  │ f_inode:─┐   │  │ f_inode:─┐   │             │
    │  └──────────│───┘  └──────────│───┘  └──────────│───┘              │
    └─────────────│────────────────│──────────────────│───────────────────┘
                  │                │                  │
                  ▼                ▼                  ▼
    ┌──────────────────────────── inode 表 ──────────────────────────────┐
    │                                                                     │
    │  ┌──────────────┐  ┌──────────────┐                                │
    │  │ inode (VFS)   │  │ inode (VFS)   │   ...                        │
    │  │ i_mode        │  │ i_mode        │                               │
    │  │ i_size        │  │ i_size        │                               │
    │  │ i_nlink       │  │ i_nlink       │                               │
    │  │ i_ino         │  │ i_ino         │                               │
    │  │ i_fop: ──►ops │  │ i_fop: ──►ops │                              │
    │  └──────────────┘  └──────────────┘                                │
    └─────────────────────────────────────────────────────────────────────┘
```

### 2. 第一层：进程级文件描述符表（fd table）

每个进程的 `task_struct` 中有一个 `files_struct` 指针，指向该进程的文件描述符表。

```c
/* Simplified from linux/fdtable.h */
struct files_struct {
    atomic_t        count;          /* reference count */
    struct fdtable  *fdt;           /* current fd table */
    int             next_fd;        /* cache of next free fd */
    /* ... */
};

struct fdtable {
    unsigned int    max_fds;        /* current capacity */
    struct file __rcu **fd;         /* array of struct file pointers */
    unsigned long   *close_on_exec; /* FD_CLOEXEC bitmap */
    unsigned long   *open_fds;      /* bitmap of open fds */
    /* ... */
};
```

**关键要点**：

- fd 本质上是 `fd_array[]` 的下标（索引）
- 每个进程有独立的 fd 表
- fd 0、1、2 默认对应 stdin、stdout、stderr
- 新分配的 fd 总是取**当前最小的未使用值**
- fd 表大小可以动态增长（`ulimit -n` 设置上限，默认 1024）

### 3. 第二层：系统级打开文件表（open file table）

每次调用 `open()` 都会在内核中创建一个 `struct file` 对象：

```c
/* Simplified from linux/fs.h */
struct file {
    loff_t              f_pos;      /* current file offset */
    unsigned int        f_flags;    /* open flags (O_RDONLY, etc.) */
    fmode_t             f_mode;     /* read/write permissions */
    atomic_long_t       f_count;    /* reference count */
    struct path         f_path;     /* dentry + mount info */
    struct inode        *f_inode;   /* associated inode */
    const struct file_operations *f_op;  /* VFS operation table */
    /* ... */
};
```

**关键要点**：

- `f_pos`（文件偏移量）存在这一层——这就是为什么 dup/fork 共享偏移量
- `f_count` 引用计数——多个 fd 可以指向同一个 struct file
- `f_flags` 记录打开模式——O_RDONLY、O_WRONLY、O_APPEND 等
- 每次 `open()` 创建新的 struct file，即使是同一个文件
- `close()` 只是减少 f_count，当 f_count 降为 0 时才真正释放

### 4. 第三层：inode 表

inode 代表文件系统中的一个文件实体：

```c
/* Simplified from linux/fs.h */
struct inode {
    umode_t         i_mode;     /* file type + permissions */
    uid_t           i_uid;      /* owner */
    gid_t           i_gid;      /* group */
    loff_t          i_size;     /* file size */
    unsigned long   i_ino;      /* inode number */
    nlink_t         i_nlink;    /* hard link count */
    struct timespec64 i_atime;  /* access time */
    struct timespec64 i_mtime;  /* modification time */
    struct timespec64 i_ctime;  /* status change time */
    const struct file_operations *i_fop;  /* default operations */
    struct address_space *i_mapping;      /* page cache */
    /* ... */
};
```

**关键要点**：

- 一个文件在内存中只有一个 inode 对象（即使被多次打开）
- inode 不包含文件名——文件名在目录项（dentry）中
- 多个 struct file 可以指向同一个 inode
- inode 中有互斥锁（i_mutex）保护并发访问

### 5. dentry（目录项缓存）

虽然不是"三张表"的核心，但 dentry 是连接文件名和 inode 的桥梁：

```c
/* Simplified from linux/dcache.h */
struct dentry {
    struct qstr         d_name;     /* file name */
    struct inode        *d_inode;   /* associated inode */
    struct dentry       *d_parent;  /* parent directory */
    struct list_head    d_child;    /* child entries */
    /* ... */
};
```

路径解析过程：`"/home/user/test.txt"` → 逐级查找 dentry → 最终找到 inode。

---

## fd 共享的几种场景

### 场景 1：dup() / dup2()

```
进程 A
┌──────────────┐
│ fd_array[]   │
│ 3: ──────┐   │        ┌─────────────┐      ┌──────────┐
│ 4: ──────┼───┼───────►│ struct file  │─────►│  inode   │
│          │   │        │ f_pos: 100   │      │          │
│          └───┼───────►│ f_count: 2   │      │          │
└──────────────┘        └─────────────┘      └──────────┘
```

- fd 3 和 fd 4 指向**同一个** struct file
- 共享文件偏移量（f_pos）和打开标志（f_flags）
- f_count = 2

### 场景 2：fork()

```
父进程                                       子进程
┌──────────────┐                            ┌──────────────┐
│ fd_array[]   │                            │ fd_array[]   │
│ 3: ──────────┼─────┐    ┌─────────────┐  │ 3: ──────────┼────┐
└──────────────┘     ├───►│ struct file  │◄─┘──────────────┘    │
                     │    │ f_pos: 100   │                      │
                     └───►│ f_count: 2   │◄─────────────────────┘
                          └─────────────┘
```

- fork() 复制了 fd 表，但 struct file 不复制
- 父子进程的同号 fd 指向**同一个** struct file
- 共享偏移量——父进程 write 后子进程的偏移量也前进

### 场景 3：独立 open() 同一文件

```
进程 A                    进程 B
┌──────────────┐         ┌──────────────┐
│ fd_array[]   │         │ fd_array[]   │
│ 3: ──────────┼──┐      │ 3: ──────────┼──┐
└──────────────┘  │      └──────────────┘  │
                  ▼                        ▼
          ┌─────────────┐         ┌─────────────┐
          │ struct file  │         │ struct file  │    ┌──────────┐
          │ f_pos: 100   │         │ f_pos: 0     │───►│  inode   │
          │ f_count: 1   │─────────│ f_count: 1   │    │          │
          └─────────────┘  同一    └─────────────┘    └──────────┘
                           inode
```

- 两次 open() 创建**两个不同的** struct file
- 各自有独立的偏移量
- 但指向**同一个** inode

---

## fd 分配规则

**规则：内核总是分配当前最小的未使用 fd。**

```c
/* 验证 fd 分配规则 */
int fd1 = open("a.txt", O_RDONLY);  /* gets fd 3 (0,1,2 taken by stdio) */
int fd2 = open("b.txt", O_RDONLY);  /* gets fd 4 */
close(fd1);                          /* fd 3 now free */
int fd3 = open("c.txt", O_RDONLY);  /* gets fd 3 again (smallest free) */
```

这个规则在实现 I/O 重定向时非常关键。例如：

```c
close(STDOUT_FILENO);   /* fd 1 now free */
open("output.txt", O_WRONLY | O_CREAT, 0644);  /* gets fd 1 */
/* Now printf() writes to output.txt! */
```

---

## /proc/self/fd — 观察文件描述符

`/proc/<pid>/fd/` 目录下每个符号链接对应一个打开的文件描述符：

```bash
$ ls -la /proc/self/fd
lrwx------ 1 user user 64 ... 0 -> /dev/pts/0
lrwx------ 1 user user 64 ... 1 -> /dev/pts/0
lrwx------ 1 user user 64 ... 2 -> /dev/pts/0

$ cat /proc/self/fdinfo/0
pos:    0
flags:  0100002
mnt_id: 28
ino:    3
```

`/proc/<pid>/fdinfo/<fd>` 可以查看文件偏移量（pos）和打开标志（flags）。

---

## 内核视角

### open() 系统调用的执行流程

```
用户态: open("/home/user/test.txt", O_RDWR)
    │
    ▼ (系统调用入口, syscall number = __NR_openat)
内核态:
    │
    ├─ 1. 路径查找 (path_lookup)
    │     ├─ 从 "/" 开始，逐级查找 dentry 缓存
    │     ├─ 缓存未命中则读磁盘，创建 dentry
    │     └─ 最终找到目标 inode
    │
    ├─ 2. 权限检查 (may_open)
    │     ├─ DAC: 检查 uid/gid 与文件权限位
    │     └─ MAC: LSM 钩子 (SELinux/AppArmor)
    │
    ├─ 3. 分配 struct file (alloc_empty_file)
    │     ├─ 设置 f_flags, f_mode
    │     ├─ 关联 inode 和 dentry
    │     ├─ 设置 f_op (从 inode->i_fop)
    │     └─ 初始化 f_pos = 0
    │
    ├─ 4. 分配 fd (get_unused_fd_flags)
    │     ├─ 从 fd 表中找最小空闲位
    │     └─ 如需扩展 fd 表则扩展
    │
    └─ 5. 绑定 fd → struct file (fd_install)
          └─ fd_array[fd] = file
    │
    ▼
用户态: 收到返回值 fd (e.g., 3)
```

### close() 系统调用的执行流程

```
close(fd)
    │
    ├─ 1. 从 fd 表中取出 struct file 并清空槽位
    │
    ├─ 2. f_count-- (原子操作)
    │
    ├─ 3. if (f_count == 0)
    │     ├─ 调用 f_op->release() (文件系统特定清理)
    │     ├─ 释放 struct file 对象
    │     └─ inode 引用计数减 1
    │           └─ if (i_nlink == 0 && 引用 == 0)
    │                 └─ 释放磁盘块，删除 inode
    │
    └─ 4. 返回 0 (成功)
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `fd_table_demo.c` | 打开多个文件、打印 fd 值、观察 /proc/self/fd、验证 fd 复用 |

编译方式：

```bash
make          # build all
./fd_table_demo
make clean    # cleanup
```

---

## 常见陷阱

### 1. fd 泄漏

```c
void process_file(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return;

    /* ... do work ... */

    if (error_condition) {
        return;  /* BUG: fd leaked! */
    }

    close(fd);
}
```

每次 open 后忘记 close，fd 表最终耗尽，后续 open 返回 EMFILE。

### 2. 关闭错误的 fd

```c
int fd = open("file.txt", O_RDONLY);
close(fd);
/* ... some code ... */
close(fd);  /* BUG: double close! */
/* fd 可能已被其他 open() 复用，close 掉了别人的 fd */
```

### 3. 忘记 fd 从 0 开始编号

```c
int fd = open("file.txt", O_RDONLY);
if (fd == 0) {
    /* This is NOT an error! fd 0 is valid (rare but possible if stdin was closed) */
}
if (fd < 0) {
    /* THIS is the correct error check */
}
```

### 4. 假设 fd 3 一定是第一个用户 fd

如果某个库在 main() 之前打开了文件，或者 stdin/stdout/stderr 被关闭了，fd 分配可能不符合预期。

---

## 练习题

1. **fd 分配实验**：写一个程序，先打开 5 个文件（得到 fd 3-7），然后关闭 fd 5，再打开一个新文件。验证新 fd 是否为 5。

2. **fork 后的 fd 共享**：父进程打开一个文件并 write 10 字节，然后 fork。子进程再 write 10 字节后退出。父进程 wait 后用 lseek(fd, 0, SEEK_CUR) 读取当前偏移量。偏移量是 10 还是 20？为什么？

3. **dup 与独立 open 的区别**：对同一个文件，分别用 `dup(fd)` 和 `open()` 获取第二个 fd。在第一个 fd 上 write 后，比较两个新 fd 的文件偏移量。解释观察到的差异。

4. **fd 泄漏检测**：写一个函数，调用 `opendir("/proc/self/fd")` + `readdir()` 统计当前进程打开的 fd 数量。在一个循环中不断 open 文件但不 close，观察 fd 数量增长。当达到上限时会发生什么？

5. **观察 fdinfo**：写一个程序，打开一个文件，写入 100 字节，然后读取并打印 `/proc/self/fdinfo/<fd>` 的内容。验证 pos 字段是否为 100。
