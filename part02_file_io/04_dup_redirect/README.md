# 2.4 dup/dup2 与重定向

---

## 概述

`dup` 和 `dup2` 系统调用用于复制文件描述符。它们是实现 **I/O 重定向**的基础机制。当你在 shell 中输入 `cmd > file` 或 `cmd 2>&1` 时，shell 内部使用的就是 `dup2`。

理解 dup/dup2 需要回顾 2.1 节中的三级结构：dup 只是让新的 fd 指向同一个 `struct file`，因此两个 fd 共享文件偏移量和打开标志。

> **学习目标**：理解 dup/dup2 语义及其在内核中的实现，掌握 I/O 重定向的原理，能够实现 stdout/stderr 重定向并恢复。

---

## 核心概念

### 1. dup() — 复制文件描述符

```c
#include <unistd.h>

int dup(int oldfd);
```

- 创建 oldfd 的副本，新 fd 是当前最小的未使用 fd
- 新旧 fd 共享同一个 `struct file`（共享偏移量、状态标志）
- 新 fd 的 close-on-exec（FD_CLOEXEC）标志被清除
- 返回新 fd，失败返回 -1

```
dup(3) → 返回 4

fd_array[]                  struct file
┌────────┐
│ 0: ──► │ stdin            ┌─────────────┐
│ 1: ──► │ stdout           │ struct file  │
│ 2: ──► │ stderr           │ f_pos: 100   │
│ 3: ────┼────────────────► │ f_count: 2   │  ← refcount 增加
│ 4: ────┼────────────────► │ f_flags: RW  │
└────────┘                  └─────────────┘
```

### 2. dup2() — 复制到指定 fd

```c
#include <unistd.h>

int dup2(int oldfd, int newfd);
```

- 将 oldfd 复制到 newfd
- 如果 newfd 已打开，**先关闭 newfd** 再复制（原子操作）
- 如果 oldfd == newfd，什么也不做，直接返回 newfd
- 新 fd 的 FD_CLOEXEC 标志被清除
- 返回 newfd，失败返回 -1

```
dup2(3, 1) → stdout(1) 现在指向 fd 3 的 struct file

fd_array[]                    struct file
┌────────┐
│ 0: ──► │ stdin              ┌─────────────────┐
│ 1: ────┼──────────────────► │ struct file (fd3)│
│ 2: ──► │ stderr             │ f_pos: 0         │
│ 3: ────┼──────────────────► │ f_count: 2       │
└────────┘                    └─────────────────┘
    原来 fd 1 指向的 struct file 被 close
```

### 3. dup3() — Linux 特有扩展

```c
#define _GNU_SOURCE
#include <unistd.h>

int dup3(int oldfd, int newfd, int flags);
```

- 与 dup2 类似，但可以指定 flags
- 唯一支持的 flags 是 `O_CLOEXEC`
- 如果 oldfd == newfd，返回 EINVAL（与 dup2 不同）

### 4. fcntl 实现 dup

```c
#include <fcntl.h>

int new_fd = fcntl(oldfd, F_DUPFD, min_fd);
/* 等价于 dup，但新 fd >= min_fd */

int new_fd = fcntl(oldfd, F_DUPFD_CLOEXEC, min_fd);
/* 同上，但设置 FD_CLOEXEC */
```

---

## Shell 重定向的内部实现

### `cmd > file` 的实现

```c
/* Shell 执行 "ls > output.txt" 的简化流程 */
pid_t pid = fork();
if (pid == 0) {
    /* Child process */
    int fd = open("output.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    dup2(fd, STDOUT_FILENO);  /* stdout → output.txt */
    close(fd);                /* fd no longer needed */
    execlp("ls", "ls", NULL); /* ls writes to stdout, which is now output.txt */
    _exit(1);
}
wait(NULL);
```

### `cmd >> file` 的实现

```c
int fd = open("output.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
dup2(fd, STDOUT_FILENO);
close(fd);
```

### `cmd 2>&1` 的实现

```c
dup2(STDOUT_FILENO, STDERR_FILENO);  /* stderr → same as stdout */
```

### `cmd > file 2>&1` 的实现

```c
int fd = open("file", O_WRONLY | O_CREAT | O_TRUNC, 0644);
dup2(fd, STDOUT_FILENO);             /* stdout → file */
dup2(STDOUT_FILENO, STDERR_FILENO);  /* stderr → stdout (which is file) */
close(fd);
```

### 管道 `cmd1 | cmd2` 的实现

```c
int pipefd[2];
pipe(pipefd);  /* pipefd[0]=read end, pipefd[1]=write end */

if (fork() == 0) {
    /* cmd1: write end */
    close(pipefd[0]);
    dup2(pipefd[1], STDOUT_FILENO);  /* stdout → pipe write end */
    close(pipefd[1]);
    execlp("cmd1", "cmd1", NULL);
}

if (fork() == 0) {
    /* cmd2: read end */
    close(pipefd[1]);
    dup2(pipefd[0], STDIN_FILENO);   /* stdin → pipe read end */
    close(pipefd[0]);
    execlp("cmd2", "cmd2", NULL);
}

close(pipefd[0]);
close(pipefd[1]);
wait(NULL);
wait(NULL);
```

---

## dup 共享的内容

### 共享 vs 不共享

| 属性 | dup() | 独立 open() |
|------|-------|-------------|
| struct file | **共享** | 各自独立 |
| 文件偏移量 (f_pos) | **共享** | 各自独立 |
| 打开标志 (f_flags) | **共享** | 各自独立 |
| FD_CLOEXEC 标志 | **不共享** | 各自独立 |
| inode | 共享 | 共享 |

```
dup 关系:
fd3 ──┐
      ├──► struct file (f_pos, f_flags 共享)
fd4 ──┘

独立 open:
fd3 ────► struct file A (f_pos=100)  ──┐
                                        ├──► inode
fd4 ────► struct file B (f_pos=0)   ──┘
```

---

## 保存和恢复 stdout

一个常见的模式是临时重定向 stdout 到文件，操作完后恢复：

```c
/* Save stdout */
int saved_stdout = dup(STDOUT_FILENO);

/* Redirect stdout to file */
int fd = open("output.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
dup2(fd, STDOUT_FILENO);
close(fd);

/* Now printf goes to output.txt */
printf("This goes to file!\n");
fflush(stdout);

/* Restore stdout */
dup2(saved_stdout, STDOUT_FILENO);
close(saved_stdout);

/* Now printf goes to terminal again */
printf("This goes to terminal!\n");
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `dup_demo.c` | dup 基础演示：复制 fd、共享偏移量、共享标志 |
| `redirect_demo.c` | 实现 stdout/stderr 重定向到文件，然后恢复 |

编译方式：

```bash
make              # build all
./dup_demo
./redirect_demo
make clean        # cleanup
```

---

## 常见陷阱

### 1. dup2 前忘记保存原 fd

```c
/* BUG: stdout is gone forever */
int fd = open("file.txt", O_WRONLY | O_CREAT, 0644);
dup2(fd, STDOUT_FILENO);  /* original stdout is closed and lost */
close(fd);
/* Cannot restore stdout! */

/* CORRECT: save first */
int saved = dup(STDOUT_FILENO);
dup2(fd, STDOUT_FILENO);
/* ... later ... */
dup2(saved, STDOUT_FILENO);
close(saved);
```

### 2. 忘记 close 多余的 fd

```c
int fd = open("file.txt", O_WRONLY | O_CREAT, 0644);
dup2(fd, STDOUT_FILENO);
/* BUG: fd is still open and leaking */
/* close(fd);  ← don't forget! */
```

### 3. dup2 的原子性

```c
/* NOT atomic -- race condition between close and dup */
close(newfd);
dup(oldfd);  /* may not get newfd if another thread opens a file */

/* ATOMIC -- dup2 does close+dup as one operation */
dup2(oldfd, newfd);
```

### 4. 重定向顺序错误

```bash
# WRONG: stderr goes to terminal, not file
cmd 2>&1 > file
# 2>&1 makes stderr=stdout(terminal), THEN > file makes stdout=file
# Result: stderr→terminal, stdout→file

# CORRECT: both go to file
cmd > file 2>&1
# > file makes stdout=file, THEN 2>&1 makes stderr=stdout(file)
# Result: stderr→file, stdout→file
```

---

## 练习题

1. **dup 偏移量共享**：open 一个文件，dup 得到第二个 fd。在第一个 fd 上 write 10 字节，用 lseek(fd2, 0, SEEK_CUR) 检查第二个 fd 的偏移量。验证两者共享偏移量。

2. **实现 shell 管道**：用 pipe + fork + dup2 + exec 实现 `ls -la /tmp | wc -l` 的功能。

3. **同时重定向 stdout 和 stderr**：实现 shell 命令 `./program > output.txt 2> error.txt` 的功能，将 stdout 和 stderr 分别重定向到不同文件。

4. **重定向后恢复**：写一个函数 `redirect_to_file(const char *filename)` 将 stdout 重定向到文件，以及 `restore_stdout()` 恢复到终端。在两个函数之间调用 printf 验证重定向有效，恢复后再次 printf 验证恢复成功。

5. **dup 与 FD_CLOEXEC**：用 dup 复制一个 fd，然后检查新 fd 的 FD_CLOEXEC 标志（用 `fcntl(fd, F_GETFD)`）。验证 dup 清除了 FD_CLOEXEC。然后用 `fcntl(oldfd, F_DUPFD_CLOEXEC, 0)` 复制，验证新 fd 设置了 FD_CLOEXEC。
