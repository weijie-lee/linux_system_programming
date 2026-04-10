# 2.5 文件元数据与目录操作

---

## 概述

每个文件在文件系统中不仅有数据内容，还有丰富的**元数据（metadata）**：类型、权限、大小、时间戳、所有者、inode 号、链接数等。这些元数据存储在 inode 中，通过 `stat` 家族系统调用获取。

目录在 Linux 中本质上是一种特殊的文件，其"数据"是一张**文件名 → inode 号**的映射表。理解目录操作和硬链接/符号链接的区别，是文件系统编程的基础。

> **学习目标**：掌握 stat/fstat/lstat 的使用和 struct stat 各字段含义，理解硬链接与符号链接的本质区别，能够实现目录递归遍历。

---

## 核心概念

### 1. stat / fstat / lstat

```c
#include <sys/stat.h>

int stat(const char *pathname, struct stat *statbuf);   /* 跟随符号链接 */
int fstat(int fd, struct stat *statbuf);                /* 对已打开的 fd */
int lstat(const char *pathname, struct stat *statbuf);  /* 不跟随符号链接 */

/* Linux-specific */
int fstatat(int dirfd, const char *pathname, struct stat *statbuf, int flags);
```

**区别**：

| 函数 | 参数 | 符号链接 |
|------|------|---------|
| `stat` | 路径名 | 跟随（返回目标文件的信息） |
| `lstat` | 路径名 | 不跟随（返回链接本身的信息） |
| `fstat` | 文件描述符 | 不适用 |

### 2. struct stat 详解

```c
struct stat {
    dev_t     st_dev;     /* 文件所在设备的 ID */
    ino_t     st_ino;     /* inode 号 */
    mode_t    st_mode;    /* 文件类型 + 权限位 */
    nlink_t   st_nlink;   /* 硬链接数 */
    uid_t     st_uid;     /* 所有者 UID */
    gid_t     st_gid;     /* 所属组 GID */
    dev_t     st_rdev;    /* 设备文件的设备 ID */
    off_t     st_size;    /* 文件大小（字节） */
    blksize_t st_blksize; /* 推荐的 I/O 块大小 */
    blkcnt_t  st_blocks;  /* 实际分配的 512 字节块数 */
    struct timespec st_atim;  /* 最后访问时间 */
    struct timespec st_mtim;  /* 最后修改时间 */
    struct timespec st_ctim;  /* 最后状态变更时间 */
};
```

### 3. st_mode — 文件类型与权限

`st_mode` 是一个 16 位字段，同时编码了文件类型和权限：

```
┌─────────────────────────────────────────────────┐
│  st_mode (16 bits)                               │
├──────────┬──┬──────────┬──────────┬──────────────┤
│ 文件类型  │  │ setuid/  │ 权限位    │              │
│ (4 bits)  │  │ setgid/  │ (9 bits)  │              │
│           │  │ sticky   │           │              │
│ S_IFMT    │  │ (3 bits) │ rwxrwxrwx │              │
├──────────┤  ├──────────┤──────────┤              │
│ 1111     │  │ sst      │ rwxrwxrwx│              │
│ ↓↓↓↓     │  │ ↓↓↓      │ ooogggrrr│              │
└──────────┴──┴──────────┴──────────┴──────────────┘
```

**文件类型宏**：

| 宏 | 测试 | 说明 |
|-----|------|------|
| `S_ISREG(m)` | 普通文件 | `-` |
| `S_ISDIR(m)` | 目录 | `d` |
| `S_ISLNK(m)` | 符号链接 | `l` |
| `S_ISFIFO(m)` | 命名管道(FIFO) | `p` |
| `S_ISSOCK(m)` | Unix 域套接字 | `s` |
| `S_ISCHR(m)` | 字符设备 | `c` |
| `S_ISBLK(m)` | 块设备 | `b` |

**权限位**：

```c
S_IRUSR  0400  /* owner read */
S_IWUSR  0200  /* owner write */
S_IXUSR  0100  /* owner execute */
S_IRGRP  0040  /* group read */
S_IWGRP  0020  /* group write */
S_IXGRP  0010  /* group execute */
S_IROTH  0004  /* others read */
S_IWOTH  0002  /* others write */
S_IXOTH  0001  /* others execute */

S_ISUID  04000 /* set-user-ID */
S_ISGID  02000 /* set-group-ID */
S_ISVTX  01000 /* sticky bit */
```

### 4. 三个时间戳

| 字段 | 缩写 | 含义 | 更新时机 |
|------|------|------|---------|
| `st_atim` | atime | 最后访问时间 | read、exec |
| `st_mtim` | mtime | 最后修改时间 | write（文件内容变化） |
| `st_ctim` | ctime | 最后状态变更时间 | chmod、chown、link（inode 变化） |

> **注意**：Linux 默认使用 `relatime` 挂载选项，atime 只在 atime < mtime 或距上次更新超过 24 小时时才更新（减少磁盘写入）。

### 5. 硬链接 vs 符号链接

```
硬链接 (hard link):
  文件名 A ────► inode 42 ◄──── 文件名 B
                  │
                  ▼
               数据块

  - 多个文件名指向同一个 inode
  - st_nlink = 2
  - 删除 A 后，B 仍然有效
  - 不能跨文件系统
  - 不能链接目录（防止环）


符号链接 (symbolic link):
  文件名 A ──── inode 42 ────► 数据块
                                  │
  文件名 link ── inode 99 ──► "/path/to/A"  (链接内容)
                                  │
                                  └─ 解析时跟随路径找到 A

  - 链接文件有独立的 inode
  - 链接内容是目标路径字符串
  - 可以跨文件系统
  - 可以链接目录
  - 删除目标后链接变为"悬空"（dangling）
```

```c
/* 创建硬链接 */
link("/path/to/original", "/path/to/hardlink");

/* 创建符号链接 */
symlink("/path/to/original", "/path/to/symlink");

/* 读取符号链接的内容 */
char target[PATH_MAX];
ssize_t len = readlink("/path/to/symlink", target, sizeof(target) - 1);
target[len] = '\0';

/* 删除链接（硬链接或符号链接都用 unlink） */
unlink("/path/to/link");
```

### 6. 目录操作

```c
#include <dirent.h>

DIR *opendir(const char *name);         /* 打开目录 */
struct dirent *readdir(DIR *dirp);      /* 读取下一个目录项 */
void rewinddir(DIR *dirp);             /* 回到目录开头 */
int closedir(DIR *dirp);               /* 关闭目录 */

struct dirent {
    ino_t          d_ino;       /* inode number */
    off_t          d_off;       /* offset to next entry */
    unsigned short d_reclen;    /* length of this record */
    unsigned char  d_type;      /* file type (DT_REG, DT_DIR, etc.) */
    char           d_name[256]; /* file name (null-terminated) */
};
```

**d_type 常量**：

| 常量 | 值 | 说明 |
|------|-----|------|
| `DT_REG` | 8 | 普通文件 |
| `DT_DIR` | 4 | 目录 |
| `DT_LNK` | 10 | 符号链接 |
| `DT_FIFO` | 1 | 管道 |
| `DT_SOCK` | 12 | 套接字 |
| `DT_CHR` | 2 | 字符设备 |
| `DT_BLK` | 6 | 块设备 |
| `DT_UNKNOWN` | 0 | 未知（某些文件系统不提供） |

> **注意**：并非所有文件系统都在 `d_type` 中返回有效信息。安全做法是当 `d_type == DT_UNKNOWN` 时用 `stat()` 补充查询。

---

## 其他元数据操作

### chmod / fchmod — 修改权限

```c
#include <sys/stat.h>

int chmod(const char *pathname, mode_t mode);
int fchmod(int fd, mode_t mode);
```

### chown / fchown / lchown — 修改所有者

```c
#include <unistd.h>

int chown(const char *pathname, uid_t owner, gid_t group);
int fchown(int fd, uid_t owner, gid_t group);
int lchown(const char *pathname, uid_t owner, gid_t group);  /* 不跟随符号链接 */
```

### truncate / ftruncate — 截断文件

```c
#include <unistd.h>

int truncate(const char *path, off_t length);
int ftruncate(int fd, off_t length);
```

### mkdir / rmdir — 目录创建/删除

```c
#include <sys/stat.h>
int mkdir(const char *pathname, mode_t mode);

#include <unistd.h>
int rmdir(const char *pathname);  /* 仅删除空目录 */
```

### rename — 重命名

```c
#include <stdio.h>
int rename(const char *oldpath, const char *newpath);
/* 原子操作：如果 newpath 已存在，则被替换 */
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `stat_demo.c` | 获取并显示文件元数据：类型、权限、大小、时间戳、inode、链接数 |
| `dir_traverse.c` | 递归遍历目录树，打印文件类型和大小（mini `find` 命令） |

编译方式：

```bash
make              # build all
./stat_demo /etc/passwd
./stat_demo /dev/null
./dir_traverse /tmp
make clean        # cleanup
```

---

## 常见陷阱

### 1. stat 与 lstat 的区别

```c
/* 如果 /tmp/link 是指向 /etc/passwd 的符号链接 */

struct stat st;
stat("/tmp/link", &st);   /* st 描述的是 /etc/passwd */
lstat("/tmp/link", &st);  /* st 描述的是符号链接本身 */

/* 递归遍历目录时，如果用 stat 而不是 lstat，
   可能跟随符号链接进入无限循环！ */
```

### 2. 硬链接的限制

```c
/* 不能对目录创建硬链接 */
link("/home/user/dir", "/home/user/dir_link");  /* EPERM */

/* 不能跨文件系统 */
link("/home/user/file", "/tmp/file_link");  /* EXDEV (if different fs) */
```

### 3. readdir 的线程安全

```c
/* readdir 返回的指针指向内部静态缓冲区 */
struct dirent *entry = readdir(dir);
/* 下次调用 readdir 会覆盖这个缓冲区 */
/* 多线程必须用 readdir_r (已废弃) 或加锁 */
```

### 4. TOCTOU 竞态

```c
/* TOCTOU (Time Of Check To Time Of Use) race condition */
struct stat st;
stat("file", &st);
if (S_ISREG(st.st_mode)) {
    /* 此时 file 可能已经被替换为符号链接！ */
    open("file", O_RDWR);  /* 可能打开了意料之外的文件 */
}

/* 更安全的做法: 先 open，再 fstat */
int fd = open("file", O_RDWR | O_NOFOLLOW);
fstat(fd, &st);
```

---

## 练习题

1. **实现 ls -l 格式**：写一个程序，对命令行给定的文件/目录，输出类似 `ls -l` 的格式（权限字符串 rwxrwxrwx、链接数、所有者、大小、修改时间、文件名）。

2. **统计目录大小**：递归遍历一个目录，累加所有普通文件的 `st_size`，输出总大小。与 `du -sb` 的结果对比。

3. **查找大文件**：递归遍历目录，找出所有大于 1MB 的文件，按大小排序输出。

4. **硬链接检测**：遍历一个目录树，找出所有拥有多个硬链接的文件（st_nlink > 1），并尝试找到它们的其他链接位置。

5. **悬空链接检测**：遍历目录，找出所有符号链接，对每个链接分别用 stat 和 lstat。如果 stat 失败（ENOENT）而 lstat 成功，则该链接是悬空的。
