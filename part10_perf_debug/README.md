# Part 10: 性能分析与调试 (Performance Analysis and Debugging)

本篇覆盖 Linux 系统编程中最重要的调试与性能分析工具链——从 strace/ltrace 跟踪系统调用，
到 gdb 多线程调试，perf 性能剖析，/proc 文件系统信息挖掘，以及真实场景的性能排查方法论。

## 目录

| 章节 | 主题 | 关键内容 |
|------|------|----------|
| [10.1 strace、ltrace](01_strace_ltrace/) | System/Library Call Tracing | strace -e/-p/-c/-T, ltrace |
| [10.2 gdb 调试多进程/多线程](02_gdb_multithread/) | GDB Multi-thread Debugging | follow-fork-mode, info threads, watchpoints |
| [10.3 perf](03_perf/) | Performance Profiling | perf stat/record/report, flame graphs |
| [10.4 /proc 文件系统](04_proc_filesystem/) | /proc Filesystem | /proc/PID/*, /proc/meminfo, /proc/net/* |
| [10.5 性能排查案例](05_perf_cases/) | Performance Troubleshooting | USE/RED 方法论, CPU/内存瓶颈案例 |

## 编译

```bash
make          # 编译所有示例
make clean    # 清理
```

## 工具安装

```bash
# Debian/Ubuntu
sudo apt install strace ltrace gdb linux-tools-common linux-tools-generic valgrind

# Fedora/RHEL
sudo dnf install strace ltrace gdb perf valgrind
```

## 注意事项

- perf 需要内核 perf 事件支持（大多数发行版默认启用）
- 部分操作需要 root 权限或调整 `kernel.perf_event_paranoid`
- 调试目标程序建议使用 `-O0 -g` 编译
