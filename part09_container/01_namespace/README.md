# 9.1 Namespace 详解

## 概述

Namespace 是 Linux 容器隔离的基础。每种 namespace 隔离一类全局系统资源，
使得 namespace 内的进程看到的是一个独立的资源视图。

## 8 种 Namespace

| Namespace | Clone Flag | 隔离的资源 | 内核版本 |
|-----------|-----------|-----------|---------|
| **Mount** (mnt) | `CLONE_NEWNS` | 挂载点 | 2.4.19 |
| **PID** | `CLONE_NEWPID` | 进程 ID | 3.8 |
| **Network** (net) | `CLONE_NEWNET` | 网络栈（接口、路由、iptables） | 2.6.29 |
| **UTS** | `CLONE_NEWUTS` | 主机名、域名 | 2.6.19 |
| **IPC** | `CLONE_NEWIPC` | System V IPC、POSIX 消息队列 | 2.6.19 |
| **User** | `CLONE_NEWUSER` | UID/GID 映射 | 3.8 |
| **Cgroup** | `CLONE_NEWCGROUP` | Cgroup 根目录 | 4.6 |
| **Time** | `CLONE_NEWTIME` | CLOCK_MONOTONIC、CLOCK_BOOTTIME | 5.6 |

## 核心系统调用

### clone() — 创建进程时指定新 namespace

```c
int clone(int (*fn)(void *), void *stack, int flags, void *arg, ...);
```

`flags` 中设置 `CLONE_NEW*` 标志即可创建对应的新 namespace。

### unshare() — 当前进程脱离共享 namespace

```c
int unshare(int flags);
```

当前进程脱离指定的 namespace，进入新创建的 namespace。
不需要创建子进程。

### setns() — 加入已存在的 namespace

```c
int setns(int fd, int nstype);
```

通过打开 `/proc/PID/ns/xxx` 获取 fd，然后加入该 namespace。

## /proc/PID/ns 目录

```bash
$ ls -la /proc/self/ns/
lrwxrwxrwx 1 root root 0  ... cgroup -> 'cgroup:[4026531835]'
lrwxrwxrwx 1 root root 0  ... ipc -> 'ipc:[4026531839]'
lrwxrwxrwx 1 root root 0  ... mnt -> 'mnt:[4026531840]'
lrwxrwxrwx 1 root root 0  ... net -> 'net:[4026531992]'
lrwxrwxrwx 1 root root 0  ... pid -> 'pid:[4026531836]'
lrwxrwxrwx 1 root root 0  ... pid_for_children -> 'pid:[4026531836]'
lrwxrwxrwx 1 root root 0  ... time -> 'time:[4026531834]'
lrwxrwxrwx 1 root root 0  ... time_for_children -> 'time:[4026531834]'
lrwxrwxrwx 1 root root 0  ... user -> 'user:[4026531837]'
lrwxrwxrwx 1 root root 0  ... uts -> 'uts:[4026531838]'
```

方括号中的数字是 namespace 的 inode 号，相同的 inode 号表示同一个 namespace。

## 常用工具

```bash
# 查看进程的 namespace
ls -la /proc/<PID>/ns/

# unshare 命令行工具
unshare --pid --fork --mount-proc /bin/bash

# nsenter - 进入已有容器的 namespace
nsenter -t <PID> -m -p -n -u /bin/bash

# lsns - 列出系统上所有 namespace
lsns
```

## 示例程序

- [ns_uts_demo.c](ns_uts_demo.c) — UTS namespace: 隔离主机名
- [ns_pid_demo.c](ns_pid_demo.c) — PID namespace: 隔离进程 ID

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o ns_uts_demo ns_uts_demo.c
gcc -Wall -Wextra -O0 -g -std=c11 -o ns_pid_demo ns_pid_demo.c
```

运行需要 root 权限：
```bash
sudo ./ns_uts_demo
sudo ./ns_pid_demo
```
