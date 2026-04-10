# Part 3: 进程 (Process)

本部分深入讲解 Linux 进程的核心概念，从进程在内存中的布局到进程的创建、执行、终止，
再到进程组、会话、守护进程和调度机制。

---

## 目录

| 章节 | 主题 | 目录 |
|------|------|------|
| [3.1 进程内存布局](01_memory_layout/) | 虚拟地址空间、/proc/PID/maps、栈大小限制、ASLR | `01_memory_layout/` |
| [3.2 fork 与写时复制](02_fork_cow/) | fork() 语义、COW 机制、页表共享、缺页中断 | `02_fork_cow/` |
| [3.3 exec、wait、僵尸/孤儿进程](03_exec_wait_zombie/) | exec 家族、wait/waitpid、僵尸进程、孤儿进程 | `03_exec_wait_zombie/` |
| [3.4 进程组、会话、终端](04_process_group_session/) | PGID、SID、控制终端、作业控制 | `04_process_group_session/` |
| [3.5 守护进程](05_daemon/) | 守护进程创建步骤、systemd 管理 | `05_daemon/` |
| [3.6 进程调度基础](06_scheduling/) | CFS、调度策略、nice 值、优先级 | `06_scheduling/` |

---

## 编译约定

本部分所有 C 代码均采用以下编译选项：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o <output> <source.c>
```

- **C11 标准**：使用 `-std=c11`
- **全部警告**：`-Wall -Wextra`
- **无优化**：`-O0` 便于调试和观察内存布局
- **调试信息**：`-g` 支持 GDB 调试

## 学习路线

```
进程内存布局 (3.1)
    │
    ▼
fork 与写时复制 (3.2)
    │
    ▼
exec / wait / 僵尸与孤儿 (3.3)
    │
    ├──────────────────┐
    ▼                  ▼
进程组与会话 (3.4)   进程调度 (3.6)
    │
    ▼
守护进程 (3.5)
```

建议按顺序学习 3.1 → 3.2 → 3.3，之后 3.4/3.5 与 3.6 可并行阅读。
