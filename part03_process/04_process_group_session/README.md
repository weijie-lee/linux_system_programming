# 3.4 进程组、会话、终端

## 概述

Linux 使用 **进程组 (Process Group)** 和 **会话 (Session)** 来组织进程，
这是终端 **作业控制 (Job Control)** 和 **守护进程** 实现的基础。

---

## 进程组 (Process Group)

### 概念

- 一组相关进程的集合，共享同一个 **进程组 ID (PGID)**
- 每个进程组有一个 **组长进程 (process group leader)**，其 PID == PGID
- 管道中的命令通常属于同一进程组：`ls | grep foo | wc -l`

### API

```c
#include <unistd.h>

pid_t getpgrp(void);                    /* 获取当前进程的 PGID */
pid_t getpgid(pid_t pid);               /* 获取指定进程的 PGID */
int   setpgid(pid_t pid, pid_t pgid);   /* 设置进程的 PGID */
```

### setpgid 规则

- `setpgid(0, 0)` → 将自己设为新进程组的组长
- `setpgid(pid, pgid)` → 将进程 pid 移到进程组 pgid
- 只能修改自己或子进程（在子进程 exec 之前）的 PGID
- 不能加入不同会话中的进程组

---

## 会话 (Session)

### 概念

- 一个或多个进程组的集合
- 每个会话有一个 **会话首进程 (session leader)**，其 PID == SID
- 通常对应一次用户登录（一个终端窗口 = 一个会话）

### API

```c
#include <unistd.h>

pid_t getsid(pid_t pid);    /* 获取进程的 SID */
pid_t setsid(void);         /* 创建新会话 (调用者不能是进程组长) */
```

### setsid() 效果

1. 调用进程成为新会话的 **会话首进程**
2. 调用进程成为新进程组的 **进程组长**
3. 新会话 **没有控制终端**
4. 失败条件：调用者已经是进程组长（EPERM）

---

## 控制终端 (Controlling Terminal)

### 关系图

```
┌─────────────────────────────────────────────┐
│                   Session                   │
│                                             │
│  ┌─────────────┐  ┌─────────────────────┐  │
│  │  前台进程组   │  │  后台进程组 (0..N)   │  │
│  │ (fg group)  │  │  (bg group)         │  │
│  │             │  │                     │  │
│  │  prog1      │  │  prog3 &           │  │
│  │  | prog2    │  │  prog4 | prog5 &   │  │
│  └──────┬──────┘  └─────────────────────┘  │
│         │                                   │
│    ┌────┴─────┐                             │
│    │ 控制终端  │ ← /dev/tty, /dev/pts/N    │
│    │ (ctty)   │                             │
│    └──────────┘                             │
└─────────────────────────────────────────────┘
```

### 关键概念

| 概念 | 说明 |
|------|------|
| 控制终端 | 会话首进程打开的终端设备 |
| 前台进程组 | 可以读写终端的进程组（一个会话只有一个） |
| 后台进程组 | 不能读终端的进程组（读终端会收到 SIGTTIN） |
| `/dev/tty` | 当前进程的控制终端的别名 |

### 终端信号

| 键/信号 | 发送给 | 默认动作 |
|---------|--------|----------|
| Ctrl+C → SIGINT | 前台进程组 | 终止 |
| Ctrl+\ → SIGQUIT | 前台进程组 | 终止 + core dump |
| Ctrl+Z → SIGTSTP | 前台进程组 | 暂停 |
| 终端关闭 → SIGHUP | 会话首进程 | 终止 |

---

## 作业控制 (Job Control)

Shell 中的作业控制命令：

```bash
command &           # 后台运行
Ctrl+Z              # 暂停前台作业
jobs                # 列出所有作业
fg %1               # 将作业 1 调到前台
bg %1               # 在后台恢复作业 1
kill %1              # 发送 SIGTERM 给作业 1
```

作业控制的实现依赖于 Shell 对进程组的操控：
- Shell 为每个管道命令创建一个新的进程组
- `tcsetpgrp()` 将进程组设为前台
- `kill(-pgid, sig)` 向整个进程组发信号

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [pgid_sid_demo.c](pgid_sid_demo.c) | 打印 PID/PPID/PGID/SID，演示 setpgid/setsid |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o pgid_sid_demo pgid_sid_demo.c
./pgid_sid_demo
```

---

## 关键要点

1. 进程组是信号分发的基本单位（`kill(-pgid, sig)` 发给整个组）
2. 会话对应一次用户登录，包含一个控制终端
3. 只有前台进程组能读写终端
4. `setsid()` 是创建守护进程的关键步骤
5. Shell 通过操控进程组实现作业控制
