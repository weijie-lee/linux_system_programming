# 9.4 用 cgroup 限制资源

## 概述

本节演示如何使用 cgroup 对进程施加资源限制，重点展示 **内存限制**。
当进程内存使用超过限制时，内核的 OOM Killer 会终止该进程。

## 内存限制步骤（cgroup v2）

```bash
# 1. 创建子 cgroup
mkdir /sys/fs/cgroup/my_test_group

# 2. 设置内存限制（例如 32MB）
echo 33554432 > /sys/fs/cgroup/my_test_group/memory.max

# 3. 可选：禁用 swap 使用
echo 0 > /sys/fs/cgroup/my_test_group/memory.swap.max

# 4. 将进程放入 cgroup
echo $PID > /sys/fs/cgroup/my_test_group/cgroup.procs

# 5. 观察内存使用
cat /sys/fs/cgroup/my_test_group/memory.current
cat /sys/fs/cgroup/my_test_group/memory.events  # oom 计数
```

## Cgroup v1 对应操作

```bash
# v1 路径不同
mkdir /sys/fs/cgroup/memory/my_test_group
echo 33554432 > /sys/fs/cgroup/memory/my_test_group/memory.limit_in_bytes
echo $PID > /sys/fs/cgroup/memory/my_test_group/tasks
```

## OOM Killer 行为

当进程内存使用超过 cgroup 限制：

1. 内核首先尝试回收页面（page reclaim）
2. 如果回收不够，触发 cgroup 内的 OOM
3. 选择 cgroup 内得分最高的进程杀死（SIGKILL）
4. `memory.events` 中的 `oom_kill` 计数器递增

## 其他资源限制

```bash
# CPU 限制（50% of one core）
echo "50000 100000" > /sys/fs/cgroup/my_group/cpu.max

# PID 限制（最多 100 个进程）
echo 100 > /sys/fs/cgroup/my_group/pids.max

# IO 限制（设备号 8:0，读写限速 1MB/s）
echo "8:0 rbps=1048576 wbps=1048576" > /sys/fs/cgroup/my_group/io.max
```

## 示例程序

- [mem_limit_demo.c](mem_limit_demo.c) — 创建 cgroup 设置内存限制，子进程被 OOM kill

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o mem_limit_demo mem_limit_demo.c
```

## 运行

```bash
sudo ./mem_limit_demo
```

需要 root 权限来创建 cgroup 和写入 cgroup 控制文件。
