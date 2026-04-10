# 10.5 性能排查案例

## 概述

本节提供真实场景的性能排查方法论和可复现的案例程序，
帮助建立系统性的性能分析思维。

## 方法论

### USE 方法 (Utilization, Saturation, Errors)

由 Brendan Gregg 提出，针对每一种资源检查三个指标：

| 指标 | 含义 | 检查命令 |
|------|------|---------|
| **U**tilization | 资源使用率 | `mpstat`, `iostat`, `free`, `sar` |
| **S**aturation | 资源饱和度（排队） | `vmstat`(r列), `iostat`(avgqu-sz) |
| **E**rrors | 错误计数 | `dmesg`, `/var/log`, `ifconfig`(errors) |

### USE 资源清单

```
CPU:
  U: mpstat -P ALL (usr% + sys%)
  S: vmstat (r 列 > CPU 数)
  E: dmesg | grep -i "mce"

Memory:
  U: free -h (used/total)
  S: vmstat (si/so, 表示 swap in/out)
  E: dmesg | grep -i "oom"

Disk I/O:
  U: iostat -x (%util)
  S: iostat -x (avgqu-sz)
  E: /sys/devices/.../ioerr_cnt

Network:
  U: sar -n DEV (%ifutil)
  S: ifconfig (overruns, dropped)
  E: ifconfig (errors)
```

### RED 方法 (Rate, Errors, Duration)

面向服务（微服务）的监控方法：

| 指标 | 含义 |
|------|------|
| **R**ate | 请求速率（QPS/RPS） |
| **E**rrors | 错误请求比例 |
| **D**uration | 请求延迟分布（P50, P95, P99） |

## 排查流程

```
1. 确认症状
   └── "慢" → CPU？I/O？内存？网络？锁？
       └── top / htop / vmstat / iostat 初步判断

2. 定位资源瓶颈 (USE 方法)
   ├── CPU 高 → perf top / perf record → 火焰图
   ├── I/O 高 → iostat -x → iotop → strace -e trace=file
   ├── 内存高 → free → /proc/meminfo → pmap / smaps
   └── 网络慢 → ss -s → tcpdump → strace -e trace=network

3. 深入分析
   ├── strace → 哪个 syscall 慢
   ├── perf → 哪个函数热
   ├── gdb → 死锁 / 竞态
   └── valgrind → 内存泄漏

4. 验证修复
   └── 前后对比 perf stat / benchmark
```

## 案例 1: CPU 瓶颈

**症状**: 程序 CPU 使用率 100%，响应慢

**排查**:
```bash
# 1. 确认 CPU 高
top -H -p <PID>

# 2. perf 采样找热点
perf record -g -p <PID> -- sleep 10
perf report

# 3. 生成火焰图
perf script | stackcollapse-perf.pl | flamegraph.pl > flame.svg
```

## 案例 2: 内存泄漏

**症状**: 程序内存持续增长，最终 OOM

**排查**:
```bash
# 1. 监控内存增长
watch -n 1 'cat /proc/<PID>/status | grep VmRSS'

# 2. Valgrind 检测
valgrind --leak-check=full --show-leak-kinds=all ./program

# 3. AddressSanitizer
gcc -fsanitize=address -g -o program program.c
./program
```

## 示例程序

- [cpu_bottleneck.c](cpu_bottleneck.c) — CPU 瓶颈案例（低效算法 + 忙等待）
- [mem_leak_case.c](mem_leak_case.c) — 内存泄漏案例（慢速泄漏，适合 valgrind 练习）

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o cpu_bottleneck cpu_bottleneck.c -lm
gcc -Wall -Wextra -O0 -g -std=c11 -o mem_leak_case mem_leak_case.c

# With AddressSanitizer
gcc -Wall -Wextra -O0 -g -fsanitize=address -o mem_leak_asan mem_leak_case.c
```

## 实验

```bash
# CPU bottleneck
perf stat ./cpu_bottleneck
perf record -g ./cpu_bottleneck && perf report

# Memory leak
valgrind --leak-check=full ./mem_leak_case
# or
./mem_leak_asan
```
