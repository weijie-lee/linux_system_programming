# 3.3 exec 家族、wait/waitpid、僵尸/孤儿进程

## 概述

`exec` 家族函数用已有的可执行文件 **替换** 当前进程的地址空间；`wait`/`waitpid` 用于
父进程等待子进程终止并回收其资源。如果这两者配合不当，就会产生 **僵尸进程** 或 **孤儿进程**。

---

## exec 家族

exec 函数 **不创建新进程**，而是用新程序替换当前进程的代码、数据、堆、栈：

```c
#include <unistd.h>

/* 以路径指定程序 */
int execl(const char *path, const char *arg, ... /* (char *)NULL */);
int execv(const char *path, char *const argv[]);
int execle(const char *path, const char *arg, ... /* (char *)NULL, char *const envp[] */);

/* 以文件名指定程序 (搜索 PATH) */
int execlp(const char *file, const char *arg, ... /* (char *)NULL */);
int execvp(const char *file, char *const argv[]);

/* 最底层系统调用 */
int execve(const char *path, char *const argv[], char *const envp[]);
```

### 命名规律

| 后缀 | 含义 | 示例 |
|------|------|------|
| `l` | 参数为可变参数列表 (list) | `execl("/bin/ls", "ls", "-l", NULL)` |
| `v` | 参数为字符串数组 (vector) | `execv("/bin/ls", argv)` |
| `p` | 搜索 PATH 环境变量 | `execlp("ls", "ls", "-l", NULL)` |
| `e` | 自定义环境变量 | `execle("/bin/ls", "ls", NULL, envp)` |

### 关键特性

- exec 成功后 **不会返回**（当前进程映像被替换）
- exec 失败返回 -1 并设置 errno
- PID 不变（同一个进程，只是换了程序）
- 已打开的文件描述符（没有 `FD_CLOEXEC`）会保留

---

## wait / waitpid

```c
#include <sys/wait.h>

pid_t wait(int *status);
pid_t waitpid(pid_t pid, int *status, int options);
```

### wait vs waitpid

| 特性 | `wait()` | `waitpid()` |
|------|----------|-------------|
| 等待对象 | 任意一个子进程 | 指定 PID 或进程组 |
| 阻塞 | 总是阻塞 | 可用 `WNOHANG` 非阻塞 |
| 灵活性 | 低 | 高 |

### waitpid 的 pid 参数

| pid 值 | 含义 |
|--------|------|
| `> 0` | 等待指定 PID 的子进程 |
| `== 0` | 等待与调用者同进程组的任意子进程 |
| `== -1` | 等待任意子进程（等同 wait） |
| `< -1` | 等待进程组 ID 等于 \|pid\| 的任意子进程 |

### 状态检查宏

```c
if (WIFEXITED(status)) {
    int code = WEXITSTATUS(status);    /* 正常退出码 (0~255) */
}
if (WIFSIGNALED(status)) {
    int sig = WTERMSIG(status);        /* 被哪个信号杀死 */
    #ifdef WCOREDUMP
    int core = WCOREDUMP(status);      /* 是否产生 core dump */
    #endif
}
if (WIFSTOPPED(status)) {
    int sig = WSTOPSIG(status);        /* 被哪个信号暂停 */
}
if (WIFCONTINUED(status)) {
    /* 子进程收到 SIGCONT 继续运行 */
}
```

---

## 僵尸进程 (Zombie)

### 定义

子进程已终止，但父进程尚未调用 `wait()` 回收它的状态信息。此时子进程成为 **僵尸进程**
（在 `ps` 中显示为 `Z` 状态）。

### 特征

- 已释放了大部分资源（内存、文件描述符等）
- 仍占用进程表项（保存退出状态、PID、资源使用统计）
- 无法被 `kill` 命令杀死（已经死了！）
- 过多僵尸进程会耗尽进程表

### 避免方法

1. 父进程调用 `wait()`/`waitpid()`
2. 使用 `SIGCHLD` 信号处理器中调用 `waitpid(-1, ..., WNOHANG)`
3. 两次 fork 技巧（子进程 fork 后立即退出，孙进程被 init 收养）
4. 设置 `signal(SIGCHLD, SIG_IGN)`（Linux 特有）

---

## 孤儿进程 (Orphan)

### 定义

父进程先于子进程终止，子进程成为 **孤儿进程**，被 init 进程（PID 1）或 subreaper 收养。

### 特征

- 孤儿进程的 PPID 变为 1（或 subreaper 的 PID）
- 由 init 自动调用 `wait()` 回收，不会成为僵尸
- 孤儿进程本身运行不受影响

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [exec_demo.c](exec_demo.c) | fork+exec 运行外部命令，演示不同 exec 变体 |
| [wait_demo.c](wait_demo.c) | 创建多子进程，逐一等待，收集退出状态 |
| [zombie_demo.c](zombie_demo.c) | 创建僵尸进程，ps 观察，然后正确回收 |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o exec_demo exec_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -o wait_demo wait_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -o zombie_demo zombie_demo.c

./exec_demo
./wait_demo
./zombie_demo
```

---

## 关键要点

1. exec 替换进程映像，不创建新进程，PID 不变
2. fork + exec 是运行新程序的标准模式
3. 父进程 **必须** wait 子进程，否则产生僵尸
4. 孤儿进程被 init 收养，会被自动回收
5. `waitpid` 比 `wait` 更灵活，支持非阻塞和指定等待目标
