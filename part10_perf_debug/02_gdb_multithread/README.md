# 10.2 gdb 调试多进程/多线程

## 概述

gdb 对多进程和多线程程序的调试提供了强大支持。
本节介绍关键的调试技巧和命令。

## 多进程调试

### follow-fork-mode

```gdb
# 设置 fork 后跟踪哪个进程
set follow-fork-mode child    # 跟踪子进程
set follow-fork-mode parent   # 跟踪父进程（默认）

# 是否在 fork 后 detach 另一个进程
set detach-on-fork off        # 同时保持两个进程
set detach-on-fork on         # detach 不跟踪的进程（默认）

# 查看所有 inferior（被调试的进程）
info inferiors

# 切换到指定 inferior
inferior 2

# 在指定 inferior 上执行命令
inferior-command 2 bt
```

## 多线程调试

### 基本线程操作

```gdb
# 列出所有线程
info threads

# 切换到指定线程
thread 3

# 在所有线程上执行命令
thread apply all bt           # 所有线程的 backtrace
thread apply all bt full      # 所有线程的完整 backtrace（含局部变量）

# 只查看特定线程
thread apply 1 3 5 bt         # 线程 1, 3, 5 的 backtrace
```

### 线程调度控制

```gdb
# 控制其他线程是否在单步时运行
set scheduler-locking off     # 所有线程都运行（默认）
set scheduler-locking on      # 只运行当前线程
set scheduler-locking step    # 单步时锁定，continue 时解锁
```

## 高级断点

### 条件断点

```gdb
# 只在条件满足时停下
break file.c:42 if count > 100
break thread_func if thread_id == 3

# 修改已有断点的条件
condition 1 x == 42
```

### 线程特定断点

```gdb
# 只在指定线程上触发
break file.c:42 thread 3
```

### 观察点 (Watchpoint)

```gdb
# 当变量被修改时停下（硬件断点，非常高效）
watch shared_counter
watch *0x7fffffffe010        # 监控内存地址

# 当变量被读取时停下
rwatch shared_counter

# 读写都停下
awatch shared_counter

# 带条件的观察点
watch shared_counter if shared_counter > 1000
```

## 常用调试场景

### 竞态条件（Race Condition）

```gdb
# 1. 设置 scheduler-locking 来控制线程交错
set scheduler-locking on

# 2. 在关键区域设置断点
break critical_section.c:50

# 3. 手动切换线程来复现竞态
thread 1
next
thread 2
next

# 4. 查看共享变量
print shared_data
```

### 死锁（Deadlock）

```gdb
# 当程序挂起时：
# 1. Ctrl+C 中断
# 2. 查看所有线程状态
thread apply all bt

# 3. 查看 mutex 状态
print mutex_a
print mutex_b
# __lock 字段非0表示被锁定，__owner 是持有者 TID
```

## 示例程序

- [gdb_target.c](gdb_target.c) — 含竞态条件的多线程程序，用于 gdb 调试练习

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o gdb_target gdb_target.c -lpthread
```

## gdb 调试步骤

```bash
gdb ./gdb_target

# 在 gdb 中：
(gdb) set print thread-events on
(gdb) break thread_worker
(gdb) run
(gdb) info threads
(gdb) thread apply all bt
(gdb) watch g_shared_counter
(gdb) continue
```
