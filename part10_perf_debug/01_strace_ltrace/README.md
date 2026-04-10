# 10.1 strace、ltrace

## 概述

`strace` 和 `ltrace` 是 Linux 下最基础也最实用的追踪调试工具。

- **strace**: 追踪进程的 **系统调用** 和信号
- **ltrace**: 追踪进程的 **库函数调用**（动态链接库）

## strace 常用选项

| 选项 | 说明 | 示例 |
|------|------|------|
| `-e trace=<set>` | 过滤指定的系统调用类别 | `-e trace=file`, `-e trace=network` |
| `-e trace=<syscall>` | 只追踪指定的系统调用 | `-e trace=open,read,write` |
| `-p <pid>` | 附加到正在运行的进程 | `strace -p 1234` |
| `-c` | 统计模式：汇总各 syscall 的时间/次数 | `strace -c ls` |
| `-T` | 显示每个 syscall 的耗时 | `strace -T cat /etc/hosts` |
| `-t` / `-tt` | 显示时间戳 | `-t` 秒级, `-tt` 微秒级 |
| `-f` | 追踪 fork 出的子进程 | `strace -f bash -c "ls"` |
| `-o <file>` | 输出到文件 | `strace -o trace.log ls` |
| `-s <size>` | 显示字符串的最大长度 | `-s 1024`（默认 32） |
| `-y` | 显示 fd 对应的文件路径 | `strace -y cat /etc/hosts` |

### 系统调用类别（-e trace=）

| 类别 | 包含 |
|------|------|
| `file` | open, stat, chmod, unlink, ... |
| `process` | fork, clone, execve, wait4, ... |
| `network` | socket, connect, bind, accept, sendto, recvfrom, ... |
| `signal` | kill, sigaction, sigprocmask, ... |
| `memory` | mmap, munmap, mprotect, brk, ... |
| `ipc` | shmget, msgget, semget, ... |

### 实用模式

```bash
# 查看程序打开了哪些文件
strace -e trace=openat,open ./program

# 查看网络操作
strace -e trace=network ./program

# 统计系统调用耗时分布
strace -c ./program

# 追踪正在运行的进程
strace -p $(pgrep nginx) -e trace=network

# 查看文件描述符关联
strace -y -e trace=read,write ./program
```

## ltrace 常用选项

| 选项 | 说明 |
|------|------|
| `-e <function>` | 只追踪指定函数 |
| `-c` | 统计模式 |
| `-p <pid>` | 附加到进程 |
| `-S` | 同时显示系统调用 |
| `-l <library>` | 只追踪指定库的调用 |

```bash
# 追踪 malloc/free
ltrace -e malloc,free ./program

# 追踪所有 libc 调用并统计
ltrace -c ./program

# 同时显示系统调用
ltrace -S ./program
```

## 示例程序

- [trace_target.c](trace_target.c) — 设计用于被 strace/ltrace 追踪的目标程序

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o trace_target trace_target.c
```

## 实验

```bash
# 用 strace 追踪
strace ./trace_target
strace -c ./trace_target
strace -T -e trace=file ./trace_target

# 用 ltrace 追踪
ltrace ./trace_target
ltrace -c ./trace_target
ltrace -e malloc,free,fopen,fclose ./trace_target
```
