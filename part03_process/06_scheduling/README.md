# 3.6 进程调度基础

## 概述

Linux 内核调度器决定哪个进程在哪个 CPU 上运行、运行多长时间。理解调度策略和优先级
有助于优化程序性能和响应性。

---

## CFS (Completely Fair Scheduler)

CFS 是 Linux 默认的调度器（用于 `SCHED_OTHER` 策略），自内核 2.6.23 引入。

### 核心思想

- **公平性**：每个进程获得与其权重成比例的 CPU 时间
- **虚拟运行时间 (vruntime)**：CFS 跟踪每个进程的 vruntime，总是选择 vruntime 最小的进程运行
- **红黑树**：就绪进程按 vruntime 组织在红黑树中，O(log n) 调度

### CFS 工作方式

```
                   红黑树 (按 vruntime 排序)
                        ┌───┐
                        │ 5 │  ← vruntime 最大
                       / \
                    ┌───┐ ┌───┐
                    │ 3 │ │ 7 │
                   / \
                ┌───┐ ┌───┐
                │ 1 │ │ 4 │
                ↑
           最左节点 = 下一个运行的进程 (vruntime 最小)
```

### Nice 值与权重

| Nice 值 | 范围 | 说明 |
|---------|------|------|
| -20 | 最高优先级 | 获得更多 CPU 时间（vruntime 增长更慢） |
| 0 | 默认 | 标准优先级 |
| +19 | 最低优先级 | 获得更少 CPU 时间（vruntime 增长更快） |

Nice 值差 1 ≈ CPU 时间差约 10%。

---

## 调度策略

### 三大策略

| 策略 | 类型 | 说明 |
|------|------|------|
| `SCHED_OTHER` | 普通 | CFS 调度，默认策略，使用 nice 值 |
| `SCHED_FIFO` | 实时 | 先进先出，不会被同优先级抢占 |
| `SCHED_RR` | 实时 | 时间片轮转，同优先级轮流运行 |

### 其他策略

| 策略 | 说明 |
|------|------|
| `SCHED_BATCH` | 批处理任务，CPU 密集型，减少抢占 |
| `SCHED_IDLE` | 极低优先级，只在 CPU 完全空闲时运行 |
| `SCHED_DEADLINE` | 基于截止时间的调度（内核 3.14+） |

### 优先级范围

```
实时优先级:  1 ~ 99     (SCHED_FIFO, SCHED_RR)
             ↑ 数值越大优先级越高
普通优先级: nice -20 ~ +19  (SCHED_OTHER)
             ↑ 数值越小优先级越高

内核内部优先级: 0 ~ 139
  0-99:   实时进程 (99 - rt_priority)
  100-139: 普通进程 (120 + nice)
```

### 实时 vs 普通

```
高优先级
┌─────────────────────────────┐
│  SCHED_FIFO / SCHED_RR      │  ← 实时进程 (优先级 1-99)
│  总是抢占普通进程             │  ← 需要 root 或 CAP_SYS_NICE
├─────────────────────────────┤
│  SCHED_OTHER (nice -20..+19)│  ← 普通进程 (CFS)
│  SCHED_BATCH                 │  ← 批处理
│  SCHED_IDLE                  │  ← 最低优先级
└─────────────────────────────┘
低优先级
```

---

## 相关 API

### Nice 值

```c
#include <unistd.h>
#include <sys/resource.h>

/* 获取当前 nice 值 */
int nice(int inc);                              /* 增加 nice 值 (降低优先级) */
int getpriority(int which, id_t who);           /* 获取 nice 值 */
int setpriority(int which, id_t who, int prio); /* 设置 nice 值 */

/* which: PRIO_PROCESS, PRIO_PGRP, PRIO_USER */
```

### 调度策略

```c
#include <sched.h>

/* 获取/设置调度策略和参数 */
int sched_getscheduler(pid_t pid);
int sched_setscheduler(pid_t pid, int policy, const struct sched_param *param);

/* 获取/设置调度参数 */
int sched_getparam(pid_t pid, struct sched_param *param);
int sched_setparam(pid_t pid, const struct sched_param *param);

/* 获取优先级范围 */
int sched_get_priority_max(int policy);
int sched_get_priority_min(int policy);

/* 让出 CPU */
int sched_yield(void);

struct sched_param {
    int sched_priority;  /* 实时优先级 (1-99) 或 0 (SCHED_OTHER) */
};
```

### CPU 亲和性 (Affinity)

```c
#include <sched.h>

int sched_setaffinity(pid_t pid, size_t cpusetsize, const cpu_set_t *mask);
int sched_getaffinity(pid_t pid, size_t cpusetsize, cpu_set_t *mask);

/* 宏操作 cpu_set_t */
CPU_ZERO(&set);          /* 清空 */
CPU_SET(cpu, &set);      /* 添加 CPU */
CPU_CLR(cpu, &set);      /* 移除 CPU */
CPU_ISSET(cpu, &set);    /* 检查 CPU */
```

---

## 命令行工具

```bash
# 查看进程调度信息
chrt -p <PID>

# 设置实时调度策略
sudo chrt -f -p 50 <PID>          # SCHED_FIFO, priority 50
sudo chrt -r -p 30 <PID>          # SCHED_RR, priority 30

# 查看/修改 nice 值
nice -n 10 ./my_program            # 以 nice=10 启动
renice -n 5 -p <PID>              # 修改运行中进程的 nice 值

# 绑定 CPU
taskset -c 0,1 ./my_program       # 只在 CPU 0 和 1 上运行
taskset -p -c 0-3 <PID>           # 修改运行中进程的 CPU 亲和性
```

---

## 查看调度信息

```bash
# /proc/PID/sched - 详细调度统计
cat /proc/<PID>/sched

# /proc/PID/stat - 第 41 字段是 policy
cat /proc/<PID>/stat

# /proc/schedstat - 全局调度统计
cat /proc/schedstat
```

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [sched_demo.c](sched_demo.c) | 获取/设置调度策略和优先级、nice 值、调度行为测量 |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o sched_demo sched_demo.c

./sched_demo                # 普通用户（部分功能受限）
sudo ./sched_demo           # root 权限（完整功能）
```

---

## 关键要点

1. CFS 基于虚拟运行时间实现公平调度
2. Nice 值 (-20~+19) 影响普通进程的 CPU 时间分配
3. 实时策略 (FIFO/RR) 优先级高于所有普通进程
4. 设置实时调度策略需要 root 或 `CAP_SYS_NICE` 能力
5. 错误使用实时调度可能导致系统无响应（实时进程可以饿死其他所有进程）
6. 现代多核系统还需考虑 CPU 亲和性
