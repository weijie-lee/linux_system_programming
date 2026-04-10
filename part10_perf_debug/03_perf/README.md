# 10.3 perf

## 概述

`perf` 是 Linux 内核自带的性能分析工具，基于硬件性能计数器（PMU）和内核跟踪点。
它可以统计 CPU 周期、缓存命中/缺失、分支预测、函数热点等。

## 常用子命令

### perf stat — 统计硬件性能计数器

```bash
# 基本统计
perf stat ./program

# 详细统计
perf stat -d ./program

# 指定事件
perf stat -e cache-misses,cache-references,instructions,cycles ./program

# 重复运行取平均
perf stat -r 5 ./program

# 统计特定 PID
perf stat -p <PID>
```

**输出解读**:
```
 Performance counter stats for './program':

     1,234,567,890  cycles               # 3.2 GHz
       987,654,321  instructions         # 0.80 IPC (instructions per cycle)
        12,345,678  cache-misses         # 5.12% of cache references
       241,234,567  cache-references
         1,234,567  branch-misses        # 0.45% of branches
```

### perf record — 采样记录

```bash
# 采样整个程序运行
perf record ./program

# 指定采样频率（每秒 999 次）
perf record -F 999 ./program

# 记录调用栈（推荐 -g 或 --call-graph dwarf）
perf record -g ./program
perf record --call-graph dwarf ./program

# 记录特定事件
perf record -e cache-misses ./program

# 记录正在运行的进程
perf record -p <PID> -g -- sleep 30
```

### perf report — 分析记录

```bash
# 交互式查看
perf report

# 按调用链展开
perf report --call-graph

# 文本输出
perf report --stdio

# 按 DSO（动态库）排序
perf report --sort dso
```

### perf top — 实时热点

```bash
# 实时查看系统热点函数
perf top

# 指定进程
perf top -p <PID>

# 指定事件
perf top -e cache-misses
```

## 火焰图 (Flame Graphs)

火焰图是性能分析的可视化利器，由 Brendan Gregg 发明。

```bash
# 1. 采样
perf record -F 999 -g ./program

# 2. 生成折叠栈
perf script | stackcollapse-perf.pl > out.folded

# 3. 生成火焰图
flamegraph.pl out.folded > flamegraph.svg

# 安装 FlameGraph 工具
git clone https://github.com/brendangregg/FlameGraph
```

### 火焰图解读

```
              ┌──────────────────────────────────────┐
              │          function_c (30%)             │
         ┌────┴──────────────────┬───────────────────┤
         │    function_b (45%)   │  function_d (25%) │
    ┌────┴───────────────────────┴───────────────────┤
    │              function_a (70%)                   │
    ├────────────────────────────────────────────────┤
    │                main (100%)                      │
    └────────────────────────────────────────────────┘

- 宽度 = CPU 占用比例
- 垂直 = 调用深度（底部是入口，顶部是叶子函数）
- 寻找"平台"（宽而平的顶部）= 热点函数
```

## 硬件计数器

| 事件 | 说明 |
|------|------|
| `cycles` | CPU 周期 |
| `instructions` | 执行的指令数 |
| `cache-references` | 缓存引用次数 |
| `cache-misses` | 缓存缺失次数 |
| `branch-instructions` | 分支指令数 |
| `branch-misses` | 分支预测失败次数 |
| `L1-dcache-loads` | L1 数据缓存加载 |
| `L1-dcache-load-misses` | L1 数据缓存缺失 |
| `LLC-loads` | 最后一级缓存加载 |
| `LLC-load-misses` | 最后一级缓存缺失 |
| `dTLB-load-misses` | 数据 TLB 缺失 |
| `iTLB-load-misses` | 指令 TLB 缺失 |

```bash
# 列出所有可用事件
perf list
```

## 示例程序

- [perf_target.c](perf_target.c) — CPU 密集型程序（矩阵乘法 + 缓存不友好访问），适合 perf 分析

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o perf_target perf_target.c -lm
```

## 实验

```bash
# 基本统计
perf stat ./perf_target

# 缓存性能对比
perf stat -e cache-misses,cache-references,L1-dcache-load-misses ./perf_target

# 采样并分析
perf record -g ./perf_target
perf report

# 生成火焰图
perf script | stackcollapse-perf.pl | flamegraph.pl > flame.svg
```
