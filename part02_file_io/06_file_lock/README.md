# 2.6 文件锁

---

## 概述

当多个进程需要同时访问同一个文件时，需要**文件锁**来协调访问，防止数据损坏。Linux 提供了两种主要的文件锁机制：

- **flock()** — 整个文件的锁（BSD 风格）
- **fcntl()** — 字节范围锁（POSIX 风格）

两者在语义、继承规则和使用场景上有显著差异。理解这些差异对于编写正确的多进程文件操作程序至关重要。

> **学习目标**：理解咨询锁与强制锁的区别，掌握 flock 和 fcntl 锁的语义差异，理解锁在 fork/dup/close 时的行为。

---

## 核心概念

### 1. 咨询锁 vs 强制锁

```
咨询锁 (Advisory Lock):
  ┌─────────────┐     ┌─────────────┐
  │ 进程 A       │     │ 进程 B       │
  │ 请求锁 → 获得 │     │ 请求锁 → 等待 │  ← 配合的进程遵守锁协议
  └─────────────┘     └─────────────┘
  ┌─────────────┐
  │ 进程 C       │
  │ 不请求锁     │     ← 不配合的进程可以直接读写!
  │ 直接 write   │        锁对它无效
  └─────────────┘

强制锁 (Mandatory Lock):
  ┌─────────────┐     ┌─────────────┐
  │ 进程 A       │     │ 进程 C       │
  │ 请求锁 → 获得 │     │ 直接 write   │  ← 内核强制阻止!
  └─────────────┘     │ → 阻塞/失败   │
                      └─────────────┘
```

- **咨询锁**：内核只维护锁的记录，不强制执行。所有进程必须主动检查锁。Linux 默认使用咨询锁。
- **强制锁**：内核在 read/write 时强制检查锁。需要特殊挂载选项（`-o mand`）和文件权限设置（set-group-ID + 去除 group-execute）。**已被 Linux 5.15 移除**。

> **实践中几乎只使用咨询锁。** 强制锁的性能差且已被废弃。

### 2. flock() — BSD 整文件锁

```c
#include <sys/file.h>

int flock(int fd, int operation);
```

**operation 参数**：

| 值 | 说明 |
|-----|------|
| `LOCK_SH` | 共享锁（读锁）— 多个进程可同时持有 |
| `LOCK_EX` | 排他锁（写锁）— 独占，与任何其他锁互斥 |
| `LOCK_UN` | 解锁 |
| `LOCK_NB` | 非阻塞模式（可与上述 OR）— 获取不到则立即返回 EWOULDBLOCK |

**锁兼容性矩阵**：

```
          │ 已持有 LOCK_SH │ 已持有 LOCK_EX │
──────────┼────────────────┼────────────────┤
请求 LOCK_SH│     ✓ 兼容     │     ✗ 等待     │
请求 LOCK_EX│     ✗ 等待     │     ✗ 等待     │
```

**flock 的关键特性**：

```
1. 锁关联到"打开文件描述"（struct file），不是 fd

   fd3 ──┐
         ├──► struct file ──► flock 锁
   fd4 ──┘   (dup 共享)

   dup 得到的 fd 共享同一把锁
   close 任一 fd 不会释放锁（另一个 fd 还引用 struct file）

2. fork() 后子进程继承 struct file 引用

   父进程 fd3 ──┐
                ├──► struct file ──► flock 锁
   子进程 fd3 ──┘

   父子共享锁，任一方 close 不释放（引用计数）

3. 独立 open() 得到不同的 struct file

   进程 A: open("file") → struct file A → 独立的锁
   进程 B: open("file") → struct file B → 独立的锁
```

### 3. fcntl() — POSIX 字节范围锁

```c
#include <fcntl.h>

int fcntl(int fd, int cmd, struct flock *lock);
```

**cmd 参数**：

| 命令 | 说明 |
|------|------|
| `F_SETLK` | 设置锁（非阻塞，失败返回 -1） |
| `F_SETLKW` | 设置锁（阻塞等待，W = Wait） |
| `F_GETLK` | 测试锁（不实际加锁，查询是否有冲突锁） |

**struct flock**：

```c
struct flock {
    short l_type;    /* F_RDLCK (读锁), F_WRLCK (写锁), F_UNLCK (解锁) */
    short l_whence;  /* SEEK_SET, SEEK_CUR, SEEK_END */
    off_t l_start;   /* 锁定区域起始偏移（相对于 l_whence） */
    off_t l_len;     /* 锁定区域长度（0 = 到文件末尾） */
    pid_t l_pid;     /* 持有锁的进程 PID（仅 F_GETLK 填充） */
};
```

**锁定范围示例**：

```c
/* 锁定整个文件 */
struct flock fl = {
    .l_type = F_WRLCK,
    .l_whence = SEEK_SET,
    .l_start = 0,
    .l_len = 0        /* 0 = 从 start 到文件末尾（包括未来增长的部分） */
};

/* 锁定前 100 字节 */
struct flock fl = {
    .l_type = F_RDLCK,
    .l_whence = SEEK_SET,
    .l_start = 0,
    .l_len = 100
};

/* 锁定从偏移 200 开始的 50 字节 */
struct flock fl = {
    .l_type = F_WRLCK,
    .l_whence = SEEK_SET,
    .l_start = 200,
    .l_len = 50
};
```

**fcntl 锁的关键特性（与 flock 不同！）**：

```
1. 锁关联到 (进程, inode) 对，不是 fd

   同一进程的 fd3 和 fd4（即使是独立 open）共享同一套锁
   关闭 fd3 或 fd4 中的任一个会释放该进程在该 inode 上的所有锁!

   进程 A:
     fd3 = open("file")  → 加写锁
     fd4 = open("file")
     close(fd4)           → 锁被释放! (即使是在 fd3 上加的)

2. fork() 后子进程不继承锁

   父进程: 加锁 → fork()
   子进程: 没有锁（必须自己重新加锁）

3. close ANY fd on the same inode releases ALL locks

   这是最大的陷阱!
```

### 4. flock vs fcntl 对比

| 特性 | flock() | fcntl() |
|------|---------|---------|
| 锁粒度 | 整个文件 | 字节范围 |
| 标准 | BSD | POSIX |
| 锁的关联 | struct file (打开文件描述) | (进程, inode) |
| dup 后 | 共享同一锁 | 独立的锁 |
| fork 后 | 子进程共享锁 | 子进程不继承锁 |
| close 行为 | close 最后一个引用才释放 | close 任一 fd 释放所有锁 |
| NFS 支持 | 不支持 | 支持 |
| 死锁检测 | 无 | 有（F_SETLKW 返回 EDEADLK） |

### 5. Open File Description Locks (OFD Locks) — Linux 3.15+

OFD 锁结合了 flock 和 fcntl 的优点：

```c
/* 使用 fcntl 接口，但命令不同 */
struct flock fl = {
    .l_type = F_WRLCK,
    .l_whence = SEEK_SET,
    .l_start = 0,
    .l_len = 0,
    .l_pid = 0    /* OFD locks: l_pid must be 0 */
};

fcntl(fd, F_OFD_SETLK, &fl);   /* 非阻塞 */
fcntl(fd, F_OFD_SETLKW, &fl);  /* 阻塞 */
fcntl(fd, F_OFD_GETLK, &fl);   /* 测试 */
```

OFD 锁关联到 struct file（像 flock），但支持字节范围（像 fcntl），且 close 行为合理。**推荐在新代码中使用 OFD 锁。**

---

## 使用模式

### 锁文件模式（PID file）

```c
/* 创建锁文件，确保只有一个实例运行 */
int lock_fd = open("/var/run/myapp.pid", O_WRONLY | O_CREAT, 0644);
if (flock(lock_fd, LOCK_EX | LOCK_NB) < 0) {
    if (errno == EWOULDBLOCK) {
        fprintf(stderr, "Another instance is already running\n");
        exit(1);
    }
}
/* Write PID to lock file */
ftruncate(lock_fd, 0);
dprintf(lock_fd, "%d\n", getpid());
/* Keep lock_fd open for the lifetime of the program */
/* Lock is automatically released when process exits */
```

### 数据库风格的记录锁

```c
/* Lock record at position recno (each record is 100 bytes) */
struct flock fl = {
    .l_type = F_WRLCK,
    .l_whence = SEEK_SET,
    .l_start = recno * 100,
    .l_len = 100
};
fcntl(fd, F_SETLKW, &fl);

/* ... update record ... */

fl.l_type = F_UNLCK;
fcntl(fd, F_SETLK, &fl);
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `flock_demo.c` | 两个进程竞争整文件锁，展示阻塞行为 |
| `fcntl_lock.c` | fcntl 字节范围锁：读锁、写锁、锁测试 |

编译方式：

```bash
make              # build all
./flock_demo
./fcntl_lock
make clean        # cleanup
```

---

## 常见陷阱

### 1. fcntl close 释放所有锁

```c
/* THE biggest pitfall with POSIX (fcntl) locks */
int fd1 = open("file", O_RDWR);
/* Lock via fd1 */
struct flock fl = { .l_type = F_WRLCK, .l_whence = SEEK_SET,
                    .l_start = 0, .l_len = 0 };
fcntl(fd1, F_SETLKW, &fl);

int fd2 = open("file", O_RDONLY);  /* same file, different fd */
close(fd2);  /* BUG: this releases the lock held via fd1! */
/* 因为 fcntl 锁关联到 (进程, inode)，close 任何指向该 inode 的 fd 都会释放锁 */
```

### 2. 库代码打开同一文件

```c
/* Your code locks "data.db" */
fcntl(fd, F_SETLKW, &lock);

/* Some library internally opens and closes "data.db" */
sqlite3_open("data.db", &db);  /* opens the file */
sqlite3_close(db);              /* closes it -- YOUR lock is gone! */
```

### 3. flock 不跨 NFS

```c
/* flock on NFS may not work (depends on implementation) */
/* Use fcntl (POSIX) locks for NFS files */
```

### 4. 死锁

```c
/* 进程 A: 锁 file1, 等锁 file2 */
/* 进程 B: 锁 file2, 等锁 file1 */
/* → 死锁! */

/* fcntl 的 F_SETLKW 可以检测死锁，返回 EDEADLK */
/* flock 无法检测死锁，会永久阻塞 */
```

---

## 练习题

1. **flock 互斥测试**：写一个程序，fork 出 5 个子进程，每个子进程用 flock 排他锁保护对共享文件的写入。每个子进程写入 100 行 "Process N: line M"。验证文件中没有行间交错。

2. **fcntl 读写锁**：实现一个简单的"多读者-单写者"模型：多个进程用读锁同时读取文件，一个进程用写锁独占写入。观察读锁之间不互斥，但写锁阻塞所有其他锁。

3. **非阻塞锁探测**：用 LOCK_NB 实现一个 "lock status" 工具：给定一个文件名，报告该文件当前是否被锁定（共享锁/排他锁/无锁）。

4. **fcntl close 陷阱复现**：写一个程序，用 fcntl 对文件加锁，然后通过另一个 fd（open 同一文件）的 close 来意外释放锁。验证这个陷阱。

5. **PID 文件锁**：实现一个完整的 PID 文件锁机制：创建 `/tmp/myapp.pid`，写入 PID，获取 flock。启动第二个实例时检测并报错。程序正常退出或被 kill 时锁自动释放。
