# 9.3 Cgroup v1 vs v2

## 概述

Cgroup (Control Group) 是 Linux 内核提供的资源限制、优先级控制、审计和隔离机制。
它是容器资源管理的核心基础设施。

## Cgroup v1 vs v2 对比

| 特性 | Cgroup v1 | Cgroup v2 |
|------|-----------|-----------|
| 层级结构 | 每个控制器有独立的层级树 | **统一层级**(unified hierarchy) |
| 挂载点 | 多个: /sys/fs/cgroup/cpu, /memory, ... | 单一: /sys/fs/cgroup |
| 控制器绑定 | 一个控制器可以附加到任一层级 | 所有控制器共享同一层级 |
| 子 cgroup 委托 | 复杂且不安全 | 安全的委托机制 |
| 线程粒度 | 不支持 | 支持 threaded cgroup |
| 内核版本 | 2.6.24+ | 4.5+（推荐 5.0+） |
| 内存统计 | 不够精确 | 更精确的内存统计 |

## Cgroup v1 层级结构

```
/sys/fs/cgroup/
├── cpu/                        # CPU 控制器独立层级
│   ├── docker/
│   │   ├── container_1/
│   │   │   ├── cpu.cfs_quota_us
│   │   │   ├── cpu.cfs_period_us
│   │   │   └── tasks
│   │   └── container_2/
│   └── tasks
├── memory/                     # Memory 控制器独立层级
│   ├── docker/
│   │   ├── container_1/
│   │   │   ├── memory.limit_in_bytes
│   │   │   └── tasks
│   │   └── container_2/
│   └── tasks
├── cpuset/
├── blkio/
├── devices/
├── freezer/
├── net_cls/
├── pids/
└── ...
```

## Cgroup v2 统一层级

```
/sys/fs/cgroup/                     # 单一挂载点
├── cgroup.controllers              # 可用控制器列表
├── cgroup.subtree_control          # 子树启用的控制器
├── system.slice/
│   ├── cgroup.controllers
│   ├── ssh.service/
│   │   ├── cpu.max
│   │   ├── memory.max
│   │   └── cgroup.procs
│   └── ...
├── user.slice/
│   └── user-1000.slice/
│       ├── cpu.max
│       ├── memory.max
│       └── cgroup.procs
└── docker/
    ├── container_1/
    │   ├── cpu.max                # 替代 cpu.cfs_quota_us
    │   ├── memory.max             # 替代 memory.limit_in_bytes
    │   ├── io.max                 # 替代 blkio
    │   └── cgroup.procs
    └── container_2/
```

## 常见控制器

| 控制器 | v1 文件 | v2 文件 | 功能 |
|--------|---------|---------|------|
| cpu | cpu.cfs_quota_us | cpu.max | CPU 时间限制 |
| memory | memory.limit_in_bytes | memory.max | 内存限制 |
| io | blkio.throttle.* | io.max | 块 I/O 限制 |
| pids | pids.max | pids.max | 进程数限制 |
| cpuset | cpuset.cpus | cpuset.cpus | CPU 核心绑定 |

## cgroupfs 接口

所有 cgroup 操作通过文件系统接口完成（读写文件）：

```bash
# 查看当前进程的 cgroup
cat /proc/self/cgroup

# v2: 查看可用控制器
cat /sys/fs/cgroup/cgroup.controllers

# v2: 创建子 cgroup
mkdir /sys/fs/cgroup/my_group

# v2: 启用控制器
echo "+cpu +memory" > /sys/fs/cgroup/my_group/cgroup.subtree_control

# v2: 设置内存限制 (100MB)
echo 104857600 > /sys/fs/cgroup/my_group/memory.max

# v2: 将进程加入 cgroup
echo $PID > /sys/fs/cgroup/my_group/cgroup.procs
```

## 检测 v1 vs v2

```bash
# 查看挂载的 cgroup 文件系统
mount | grep cgroup

# v1 显示:  cgroup on /sys/fs/cgroup/cpu type cgroup (...)
# v2 显示:  cgroup2 on /sys/fs/cgroup type cgroup2 (...)

# 或检查 /proc/self/cgroup
cat /proc/self/cgroup
# v1: 多行，每行一个控制器
# v2: 单行 "0::/<path>"
```

## 示例程序

- [cgroup_demo.c](cgroup_demo.c) — 读取 cgroup 信息，列出可用控制器

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o cgroup_demo cgroup_demo.c
```
