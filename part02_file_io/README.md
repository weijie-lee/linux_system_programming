# 第二部分：文件 I/O

> Linux 文件 I/O 是系统编程的基石。本部分从文件描述符的内核数据结构讲起，覆盖基础读写、缓冲机制、重定向、文件元数据、文件锁到内存映射，逐步深入 Linux I/O 子系统的核心。

---

## 章节目录

| 节 | 主题 | 关键内容 | 代码示例 |
|-----|------|---------|---------|
| [2.1](01_file_descriptor/) | 文件描述符的本质 | fd → struct file → inode 三级结构、fd 分配规则、/proc/self/fd | `fd_table_demo.c` |
| [2.2](02_basic_io/) | open/read/write/close/lseek | flags/mode 参数、O_APPEND 原子性、VFS 内核路径、文件空洞 | `open_read_write.c` `lseek_demo.c` |
| [2.3](03_stdio_vs_sysio/) | 标准 I/O 缓冲 vs 系统调用 | 全缓冲/行缓冲/无缓冲、fork+printf 问题、setvbuf | `buffering_demo.c` `mixed_io.c` |
| [2.4](04_dup_redirect/) | dup/dup2 与重定向 | fd 复制、shell 重定向原理、保存/恢复 stdout | `dup_demo.c` `redirect_demo.c` |
| [2.5](05_file_metadata/) | 文件元数据与目录操作 | stat/lstat、struct stat、硬链接 vs 符号链接、递归遍历 | `stat_demo.c` `dir_traverse.c` |
| [2.6](06_file_lock/) | 文件锁 | flock vs fcntl、咨询锁、字节范围锁、锁与 fork/close | `flock_demo.c` `fcntl_lock.c` |
| [2.7](07_mmap/) | mmap 内存映射 | MAP_SHARED vs MAP_PRIVATE、零拷贝、匿名映射 IPC | `mmap_file.c` `mmap_shared.c` |

---

## 学习路线建议

```
2.1 文件描述符 ──► 2.2 基本 I/O ──► 2.3 缓冲机制
                                        │
                    2.4 dup/重定向 ◄─────┘
                        │
                    2.5 元数据/目录
                        │
                    2.6 文件锁
                        │
                    2.7 mmap
```

- **2.1 → 2.2** 是基础，必须先掌握
- **2.3** 解释了 stdio 和 syscall 的本质区别
- **2.4** 基于 2.1 的 struct file 共享概念
- **2.5 → 2.7** 可按需学习

---

## 快速构建

```bash
# 构建本部分所有代码
make

# 构建某一节
cd 01_file_descriptor && make

# 清理
make clean
```

---

## 核心知识图

```
                    ┌──────────────────────────┐
                    │     进程 (task_struct)     │
                    │                          │
                    │   files_struct            │
                    │   ┌───────────────┐      │
                    │   │ fd 0 (stdin)  │──┐   │
                    │   │ fd 1 (stdout) │──┤   │
                    │   │ fd 2 (stderr) │──┤   │    2.1 文件描述符
                    │   │ fd 3          │──┤   │
                    │   │ ...           │  │   │
                    │   └───────────────┘  │   │
                    └──────────────────────│───┘
                                           │
                    ┌──────────────────────┐│
                    │   struct file        ││
                    │   ├ f_pos  ◄─────────┘│    2.2 read/write/lseek
                    │   ├ f_flags           │    2.3 stdio 缓冲
                    │   ├ f_count           │    2.4 dup 共享此层
                    │   └ f_op ─► VFS ops   │    2.6 文件锁(flock)
                    └──────────│────────────┘
                               │
                    ┌──────────▼────────────┐
                    │   inode               │
                    │   ├ i_mode            │    2.5 stat 读取此层
                    │   ├ i_size            │    2.6 文件锁(fcntl)
                    │   ├ i_nlink           │
                    │   └ i_mapping ──► 页缓存 → 2.7 mmap
                    └───────────────────────┘
```

---

## 推荐参考

- APUE Chapter 3 (File I/O), Chapter 4 (Files and Directories), Chapter 5 (Standard I/O Library)
- TLPI Chapter 4-5 (File I/O), Chapter 13 (File I/O Buffering), Chapter 15 (File Attributes), Chapter 49 (Memory Mappings), Chapter 55 (File Locking)
- `man 2 open`, `man 2 read`, `man 2 write`, `man 2 mmap`, `man 2 flock`, `man 2 fcntl`, `man 2 stat`
