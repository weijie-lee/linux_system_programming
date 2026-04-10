# 10.4 /proc 文件系统

## 概述

`/proc` 是一个伪文件系统（pseudo filesystem），由内核动态生成，
提供了进程信息、系统信息和内核参数的接口。它是所有 Linux 监控和调试工具的信息来源。

## 进程相关 (/proc/PID/)

| 文件 | 内容 |
|------|------|
| `/proc/PID/status` | 进程状态摘要（Name, State, PID, PPID, UIDs, memory, Caps） |
| `/proc/PID/stat` | 进程状态（机器可读，`ps` 的数据源） |
| `/proc/PID/statm` | 内存使用统计（页为单位） |
| `/proc/PID/maps` | 内存映射（虚拟地址空间布局） |
| `/proc/PID/smaps` | 详细内存映射（含 RSS, PSS, Shared/Private） |
| `/proc/PID/fd/` | 打开的文件描述符（符号链接到实际文件） |
| `/proc/PID/fdinfo/` | 文件描述符详细信息（offset, flags） |
| `/proc/PID/cmdline` | 命令行参数（NUL 分隔） |
| `/proc/PID/environ` | 环境变量（NUL 分隔） |
| `/proc/PID/cwd` | 当前工作目录（符号链接） |
| `/proc/PID/exe` | 可执行文件路径（符号链接） |
| `/proc/PID/root` | 根目录（符号链接，chroot 后会改变） |
| `/proc/PID/task/` | 进程的每个线程（子目录） |
| `/proc/PID/io` | I/O 统计（读写字节数） |
| `/proc/PID/limits` | 资源限制（ulimit 值） |
| `/proc/PID/ns/` | Namespace 信息 |
| `/proc/PID/cgroup` | Cgroup 信息 |
| `/proc/PID/oom_score` | OOM 杀手得分 |
| `/proc/PID/oom_score_adj` | OOM 得分调整值（可写） |
| `/proc/PID/stack` | 内核态调用栈 |
| `/proc/PID/syscall` | 当前正在执行的系统调用 |
| `/proc/PID/wchan` | 内核等待通道 |

## /proc/PID/maps 解读

```
地址范围                 权限 偏移    设备  inode  路径
55a1b0c00000-55a1b0c01000 r--p 00000000 103:02 131073 /usr/bin/cat
55a1b0c01000-55a1b0c05000 r-xp 00001000 103:02 131073 /usr/bin/cat
55a1b0c05000-55a1b0c07000 r--p 00005000 103:02 131073 /usr/bin/cat
7f5c8e000000-7f5c8e200000 rw-p 00000000 00:00 0
7f5c8e3a0000-7f5c8e3c2000 r--p 00000000 103:02 265121 /lib/x86_64-linux-gnu/libc.so.6
7ffc2b7d0000-7ffc2b7f1000 rw-p 00000000 00:00 0      [stack]
7ffc2b7f4000-7ffc2b7f8000 r--p 00000000 00:00 0      [vvar]
7ffc2b7f8000-7ffc2b7fa000 r-xp 00000000 00:00 0      [vdso]

权限: r=读, w=写, x=执行, p=私有(COW), s=共享
```

## 系统级文件

| 文件 | 内容 |
|------|------|
| `/proc/meminfo` | 系统内存信息（总量、可用、缓存、swap） |
| `/proc/cpuinfo` | CPU 信息（型号、频率、缓存、核数） |
| `/proc/loadavg` | 系统负载平均值 |
| `/proc/uptime` | 系统运行时间 |
| `/proc/stat` | 系统 CPU 统计 |
| `/proc/vmstat` | 虚拟内存统计 |
| `/proc/diskstats` | 磁盘 I/O 统计 |
| `/proc/net/dev` | 网络接口统计 |
| `/proc/net/tcp` | TCP 连接信息 |
| `/proc/net/udp` | UDP 连接信息 |
| `/proc/net/unix` | Unix domain socket 信息 |
| `/proc/net/sockstat` | Socket 统计 |
| `/proc/interrupts` | 中断统计 |
| `/proc/softirqs` | 软中断统计 |
| `/proc/filesystems` | 支持的文件系统 |
| `/proc/mounts` | 挂载点（等同于 /etc/mtab） |
| `/proc/version` | 内核版本 |
| `/proc/cmdline` | 内核启动参数 |

## 可调参数 (/proc/sys/)

```bash
# 内核参数
/proc/sys/kernel/hostname      # 主机名
/proc/sys/kernel/pid_max       # 最大 PID
/proc/sys/kernel/threads-max   # 最大线程数

# 网络参数
/proc/sys/net/ipv4/ip_forward              # IP 转发
/proc/sys/net/ipv4/tcp_max_syn_backlog     # SYN 队列大小
/proc/sys/net/core/somaxconn               # listen backlog 最大值

# 虚拟内存参数
/proc/sys/vm/swappiness                    # swap 倾向
/proc/sys/vm/overcommit_memory             # 内存超售策略
/proc/sys/vm/dirty_ratio                   # 脏页比例

# 文件系统参数
/proc/sys/fs/file-max                      # 系统文件描述符上限
/proc/sys/fs/nr_open                       # 单进程 fd 上限
```

## 示例程序

- [proc_reader.c](proc_reader.c) — 读取和解析 /proc 中的各类信息

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o proc_reader proc_reader.c
```
