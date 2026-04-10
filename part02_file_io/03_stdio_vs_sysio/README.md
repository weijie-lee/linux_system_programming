# 2.3 标准 I/O 缓冲 vs 系统调用

---

## 概述

C 标准库（stdio）提供了 `fopen`/`fread`/`fwrite`/`fprintf`/`fclose` 等函数，它们在用户空间维护了一个**缓冲区**。而 `open`/`read`/`write`/`close` 是 POSIX 系统调用，直接进入内核。

两套 API 的本质区别在于**缓冲层**：

```
应用程序
  │
  ├─ stdio (fwrite/fprintf/fputs)
  │     │
  │     ├─ 用户态缓冲区 (4KB~8KB)
  │     │     │
  │     │     └─ 缓冲满/刷新时 → write() 系统调用
  │     │
  │     └─ 减少系统调用次数，提高性能
  │
  └─ 系统调用 (write)
        │
        └─ 直接进入内核 → 页缓存 → 磁盘
```

stdio 缓冲可以大幅减少系统调用次数（一次 `write(fd, buf, 4096)` 代替 4096 次 `write(fd, &ch, 1)`），但也带来了经典的陷阱：**fork 后 printf 输出重复**。

> **学习目标**：理解 stdio 三种缓冲模式，掌握 fork+printf 重复输出的原因，能在实际开发中正确选择 stdio 或 system call。

---

## 核心概念

### 1. 三种缓冲模式

| 缓冲模式 | 英文 | 何时刷新 | 默认应用场景 |
|----------|------|---------|-------------|
| 全缓冲 | Fully buffered | 缓冲区满时刷新 | 写入普通文件 |
| 行缓冲 | Line buffered | 遇到换行符 `\n` 时刷新 | 连接到终端的 stdout |
| 无缓冲 | Unbuffered | 每次操作立即刷新 | stderr |

```
┌─────────────────────────────────────────────────────────────┐
│                    stdio 缓冲区行为                          │
├─────────────────────────────────────────────────────────────┤
│                                                              │
│  全缓冲 (文件):                                              │
│  fwrite("A") fwrite("B") fwrite("C") ... fwrite("Z")       │
│  [ABCDEFGHIJKLMNOPQRSTUVWXYZ____________]  ← 缓冲区未满     │
│  ... 继续写入 ...                                            │
│  [XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX]  ← 缓冲区满      │
│       │                                                      │
│       └─► write(fd, buf, 4096)  ← 一次系统调用               │
│                                                              │
│  行缓冲 (终端):                                              │
│  printf("Hello ");  → [Hello ] ← 暂不刷新                   │
│  printf("World\n"); → [Hello World\n] ← 遇到 \n, 刷新!      │
│       │                                                      │
│       └─► write(1, "Hello World\n", 12)                      │
│                                                              │
│  无缓冲 (stderr):                                            │
│  fprintf(stderr, "E");  → write(2, "E", 1)  ← 立即          │
│  fprintf(stderr, "rr"); → write(2, "rr", 2) ← 立即          │
│                                                              │
└─────────────────────────────────────────────────────────────┘
```

### 2. 默认缓冲规则

```c
/* stdin: line buffered (if terminal), fully buffered (if file/pipe) */
/* stdout: line buffered (if terminal), fully buffered (if file/pipe) */
/* stderr: always unbuffered */
```

**关键区别**：当 stdout 被重定向到文件或管道时，它从行缓冲变为全缓冲！

```bash
# 终端输出：行缓冲，每行立即显示
./my_program

# 重定向到文件：全缓冲，程序结束时才刷新
./my_program > output.txt

# 管道：全缓冲
./my_program | grep "pattern"
```

### 3. setbuf / setvbuf — 设置缓冲模式

```c
#include <stdio.h>

/* 设置缓冲区（简化版） */
void setbuf(FILE *stream, char *buf);
/* buf != NULL: 使用 buf 作为缓冲区 (BUFSIZ 大小)
 * buf == NULL: 关闭缓冲 */

/* 设置缓冲模式（完整版） */
int setvbuf(FILE *stream, char *buf, int mode, size_t size);
/*
 * mode:
 *   _IOFBF  全缓冲 (fully buffered)
 *   _IOLBF  行缓冲 (line buffered)
 *   _IONBF  无缓冲 (unbuffered)
 *
 * buf: 提供缓冲区，NULL 则由 stdio 自动分配
 * size: 缓冲区大小
 *
 * 返回 0 成功，非 0 失败
 * 必须在任何 I/O 操作之前调用！
 */
```

### 4. fflush — 手动刷新缓冲区

```c
#include <stdio.h>

int fflush(FILE *stream);
/* stream != NULL: 刷新指定流
 * stream == NULL: 刷新所有打开的输出流
 * 返回 0 成功，EOF 失败
 */
```

### 5. fork + printf 经典问题

```c
printf("Hello ");   /* 数据在 stdio 缓冲区中，尚未 write */
fork();             /* 子进程继承了父进程的用户空间，包括缓冲区 */
                    /* 现在父子进程的缓冲区中都有 "Hello " */
/* 父子进程各自退出时 fflush → 各输出一次 "Hello " */
/* 结果: "Hello " 出现两次 */

/* 而 write 没有这个问题: */
write(STDOUT_FILENO, "Hello ", 6);  /* 直接进入内核，无用户态缓冲 */
fork();
/* "Hello " 只出现一次 */
```

```
┌──────────────────────────────────────────────────┐
│  printf("before fork\n");                        │
│                                                   │
│  终端 (行缓冲):     重定向到文件 (全缓冲):        │
│  ┌───────────────┐  ┌───────────────────────┐    │
│  │ 遇到 \n 立即  │  │ 数据留在缓冲区         │    │
│  │ write，缓冲   │  │ fork 后两份缓冲区      │    │
│  │ 区清空        │  │ 各自 exit 时 fflush    │    │
│  │               │  │                        │    │
│  │ fork 后缓冲区 │  │ 结果: 输出两次         │    │
│  │ 为空          │  │ "before fork"          │    │
│  │               │  │                        │    │
│  │ 结果: 输出一次│  │                        │    │
│  └───────────────┘  └───────────────────────┘    │
└──────────────────────────────────────────────────┘
```

---

## stdio 与系统调用的关系

### FILE 结构体（简化）

```c
/* glibc 中 FILE (即 struct _IO_FILE) 的关键字段 */
struct _IO_FILE {
    int _fileno;            /* underlying fd */
    char *_IO_buf_base;     /* start of buffer */
    char *_IO_buf_end;      /* end of buffer */
    char *_IO_read_ptr;     /* current read position */
    char *_IO_write_ptr;    /* current write position */
    int _flags;             /* state flags */
    /* ... many more fields ... */
};
```

### 获取底层 fd

```c
#include <stdio.h>

int fileno(FILE *stream);  /* FILE * → fd */
FILE *fdopen(int fd, const char *mode);  /* fd → FILE * */
```

### stdio 函数调用链

```
fprintf(fp, "Hello %d\n", 42)
    │
    ├─ 格式化字符串 → "Hello 42\n"
    │
    ├─ 写入 FILE 缓冲区 (_IO_write_ptr 前进)
    │
    ├─ 检查缓冲条件:
    │   ├─ _IONBF: 立即 write(fileno(fp), ...)
    │   ├─ _IOLBF: 遇到 \n 则 write()
    │   └─ _IOFBF: 缓冲满则 write()
    │
    └─ 条件满足时: write(_fileno, _IO_buf_base, 缓冲数据长度)
```

---

## 性能对比

stdio 缓冲的核心价值是减少系统调用次数：

```
场景: 写入 1MB 数据 (1,048,576 字节)

方式 1: write(fd, &ch, 1) × 1,048,576 次
  → 1,048,576 次系统调用 (用户态/内核态切换)
  → 非常慢

方式 2: fputc(ch, fp) × 1,048,576 次 (默认 4KB 缓冲)
  → 1,048,576 / 4096 = 256 次系统调用
  → 快约 4000 倍

方式 3: write(fd, big_buf, 1048576) × 1 次
  → 1 次系统调用
  → 最快
```

**经验法则**：
- 逐字符/逐行处理 → 用 stdio（自动缓冲）
- 大块数据传输 → 直接用 read/write（自己管理缓冲区大小）
- 需要精确控制 I/O 时机（如锁文件、IPC）→ 用系统调用

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `buffering_demo.c` | 演示三种缓冲模式、fork+printf 重复问题、setvbuf 改变缓冲 |
| `mixed_io.c` | 混合使用 stdio 和系统调用 I/O 的问题演示 |

编译方式：

```bash
make              # build all
./buffering_demo
./mixed_io
make clean        # cleanup
```

---

## 常见陷阱

### 1. fork 前忘记 fflush

```c
printf("data");
fork();
/* BUG: "data" may appear twice */

/* CORRECT: */
printf("data");
fflush(stdout);   /* or fflush(NULL) to flush all streams */
fork();
```

### 2. 重定向改变了缓冲模式

```c
/* 程序中: */
printf("step 1\n");  /* 终端上立即显示（行缓冲） */
do_something_slow();
printf("step 2\n");  /* 但重定向到文件时，可能程序结束后才全部输出 */

/* 解决: 强制行缓冲 */
setvbuf(stdout, NULL, _IOLBF, 0);
```

### 3. 混合使用 stdio 和 write

```c
printf("Hello ");     /* 在 stdio 缓冲区中 */
write(1, "World\n", 6);  /* 直接写入 fd 1 */
/* 可能先看到 "World" 再看到 "Hello " */
/* 因为 write 立即到达终端，printf 的数据还在缓冲区 */
```

### 4. setbuf/setvbuf 调用太晚

```c
FILE *fp = fopen("file.txt", "w");
fprintf(fp, "data");  /* stdio 已经开始使用默认缓冲 */
setvbuf(fp, NULL, _IONBF, 0);  /* BUG: 行为未定义! */
/* setvbuf 必须在第一次 I/O 操作之前调用 */
```

---

## 练习题

1. **缓冲模式检测**：写一个程序，分别将 stdout 连接到终端、文件和管道，观察 `printf("no newline")` 后数据是否立即出现。用 `strace` 跟踪 write 调用来验证。

2. **性能对比**：写入 10MB 数据，分别用 `fputc` 逐字符（全缓冲）、`write(fd, &ch, 1)` 逐字节、`write(fd, buf, 4096)` 每次 4KB。测量三种方式的耗时，验证系统调用次数对性能的影响。

3. **fork 前 fflush**：写一个程序演示 fork 前不 fflush 导致 printf 输出重复的问题。然后加上 `fflush(NULL)` 解决它。分别在终端和重定向模式下运行。

4. **自定义缓冲区**：用 `setvbuf` 将 stdout 设为全缓冲，缓冲区大小为 16 字节。然后多次 printf 短字符串，观察何时真正触发 write（用 strace 验证）。

5. **混合 I/O 排序问题**：在同一个 fd 上混合使用 `fprintf` 和 `write`，验证输出顺序不可预测。然后通过在每次 fprintf 后调用 `fflush` 来修复。
