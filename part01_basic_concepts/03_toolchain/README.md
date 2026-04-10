# 1.3 工具链：gcc、make、gdb、strace、man

## 概述

工欲善其事，必先利其器。Linux 系统编程的效率很大程度上取决于你对开发工具链的掌握程度。本节涵盖五个最基本也最重要的工具：

| 工具 | 用途 | 一句话说明 |
|------|------|-----------|
| **gcc** | 编译器 | 将 C 源代码编译成可执行文件 |
| **make** | 构建工具 | 自动化编译流程，管理文件依赖 |
| **gdb** | 调试器 | 设置断点、单步执行、检查变量和内存 |
| **strace** | 系统调用跟踪 | 观察程序运行时的所有系统调用 |
| **man** | 手册系统 | 查阅系统调用、库函数、配置文件的文档 |

掌握这些工具，你才能高效地编写、调试和分析 Linux 系统程序。

---

## 核心概念

### gcc —— GNU C 编译器

#### 编译流程

```
源代码 (.c)  →  预处理 (.i)  →  编译 (.s)  →  汇编 (.o)  →  链接 (可执行文件)
                gcc -E          gcc -S         gcc -c         gcc
```

```bash
# 分步编译（理解每一步）
$ gcc -E hello.c -o hello.i     # 预处理：展开宏、包含头文件
$ gcc -S hello.i -o hello.s     # 编译：生成汇编代码
$ gcc -c hello.s -o hello.o     # 汇编：生成目标文件
$ gcc hello.o -o hello          # 链接：生成可执行文件

# 一步完成（最常用）
$ gcc -Wall -Wextra -std=c11 -O0 -g -o hello hello.c
```

#### 重要编译选项

| 选项 | 说明 | 推荐场景 |
|------|------|----------|
| `-Wall` | 开启大部分警告 | **始终使用** |
| `-Wextra` | 开启额外警告 | **始终使用** |
| `-Werror` | 将警告视为错误 | CI/生产构建 |
| `-std=c11` | 使用 C11 标准 | 推荐默认 |
| `-g` | 包含调试信息（DWARF） | 开发/调试 |
| `-O0` | 不优化（调试友好） | 开发/调试 |
| `-O2` | 标准优化 | 生产构建 |
| `-O3` | 激进优化 | 性能敏感场景 |
| `-fsanitize=address` | AddressSanitizer | 内存错误检测 |
| `-fsanitize=undefined` | UBSan | 未定义行为检测 |
| `-D_GNU_SOURCE` | 启用 GNU 扩展 | 使用 Linux 特有 API 时 |
| `-lpthread` | 链接 pthread 库 | 多线程程序 |
| `-lm` | 链接数学库 | 使用 math.h 函数 |

#### 调试信息与优化的关系

```bash
# ✅ 调试时：-O0 -g（不优化，包含调试信息）
$ gcc -Wall -Wextra -O0 -g -o prog prog.c

# ❌ 调试时用 -O2：优化器会重排/合并代码，gdb 单步执行会"跳来跳去"
$ gcc -Wall -Wextra -O2 -g -o prog prog.c   # 调试体验差

# ✅ 发布时：-O2（优化性能，可选 -g 保留调试信息以便事后分析 core dump）
$ gcc -Wall -Wextra -O2 -g -o prog prog.c   # 发布版本
```

### make —— 构建自动化

#### Makefile 基本结构

```makefile
# 变量定义
CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O0 -g
LDFLAGS =

# 源文件和目标
SRCS = main.c utils.c
OBJS = $(SRCS:.c=.o)
TARGET = myprogram

# 默认目标
all: $(TARGET)

# 链接规则
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

# 编译规则（模式规则）
%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

# 伪目标
.PHONY: all clean

clean:
	rm -f $(OBJS) $(TARGET)
```

#### 常用自动变量

| 变量 | 含义 | 示例 |
|------|------|------|
| `$@` | 目标文件名 | `main.o` |
| `$<` | 第一个依赖文件 | `main.c` |
| `$^` | 所有依赖文件 | `main.o utils.o` |
| `$*` | 模式匹配的主干 | `main`（从 `main.o` 匹配） |

#### 常用技巧

```makefile
# 自动发现所有 .c 文件
SRCS = $(wildcard *.c)
BINS = $(SRCS:.c=)

# 每个 .c 文件独立编译成可执行文件（适合示例代码）
%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)
```

### gdb —— GNU 调试器

#### 启动方式

```bash
$ gdb ./program              # 加载程序
$ gdb -tui ./program         # TUI 模式（显示源代码窗口）
$ gdb --args ./prog arg1     # 传递命令行参数
$ gdb -p 12345               # 附加到运行中的进程
$ gdb ./program core         # 分析 core dump
```

#### 核心命令

| 命令 | 缩写 | 说明 |
|------|------|------|
| `run [args]` | `r` | 运行程序 |
| `break main` | `b main` | 在 main 函数设断点 |
| `break file.c:42` | `b file.c:42` | 在指定行设断点 |
| `next` | `n` | 单步执行（不进入函数） |
| `step` | `s` | 单步执行（进入函数） |
| `continue` | `c` | 继续运行到下一个断点 |
| `print var` | `p var` | 打印变量值 |
| `print/x var` | `p/x var` | 以十六进制打印 |
| `print *ptr` | `p *ptr` | 打印指针指向的值 |
| `backtrace` | `bt` | 显示调用栈 |
| `frame N` | `f N` | 切换到第 N 层栈帧 |
| `info locals` | | 显示局部变量 |
| `info registers` | `i r` | 显示寄存器 |
| `watch var` | | 设置观察点（变量被修改时停下） |
| `list` | `l` | 显示源代码 |
| `layout src` | | 打开源代码 TUI 窗口 |
| `quit` | `q` | 退出 |

#### gdb 实用技巧

```
(gdb) set print pretty on          # 美化结构体输出
(gdb) set pagination off            # 关闭分页
(gdb) display variable              # 每次停下时自动显示某个变量
(gdb) x/16xb ptr                    # 查看内存：16 个字节，十六进制
(gdb) x/4xw ptr                     # 查看内存：4 个字（word），十六进制
(gdb) info breakpoints              # 列出所有断点
(gdb) delete 2                      # 删除 2 号断点
(gdb) condition 1 i == 42           # 条件断点：只在 i==42 时触发
(gdb) bt full                       # 显示完整调用栈（含局部变量）
```

### strace —— 系统调用跟踪

#### 基本用法

```bash
# 跟踪程序的所有系统调用
$ strace ./program

# 只跟踪特定类别的系统调用
$ strace -e trace=file ./program        # 文件相关
$ strace -e trace=network ./program     # 网络相关
$ strace -e trace=process ./program     # 进程相关
$ strace -e trace=memory ./program      # 内存相关

# 只跟踪指定的系统调用
$ strace -e trace=open,read,write ./program

# 显示每个系统调用的耗时
$ strace -T ./program

# 显示时间戳
$ strace -t ./program      # 秒级
$ strace -tt ./program     # 微秒级

# 统计汇总
$ strace -c ./program

# 附加到运行中的进程
$ strace -p 12345

# 跟踪子进程
$ strace -f ./program

# 将输出重定向到文件
$ strace -o trace.log ./program
```

#### 输出解读

```
open("/etc/passwd", O_RDONLY)  = 3
│          │            │        │
│          │            │        └── 返回值（fd=3）
│          │            └── 参数（标志位）
│          └── 参数（路径）
└── 系统调用名

read(3, "root:x:0:0:root:...", 4096) = 1024
                                         │
                                         └── 实际读取的字节数

close(3)                        = 0    # 成功
open("/nonexistent", O_RDONLY)  = -1 ENOENT (No such file or directory)
                                  │     │
                                  │     └── 错误类型和描述
                                  └── 返回 -1 表示失败
```

### man —— 手册页系统

#### 手册章节

| 章节 | 内容 | 示例 |
|------|------|------|
| **1** | 用户命令 | `man 1 ls`, `man 1 gcc` |
| **2** | 系统调用 | `man 2 open`, `man 2 write`, `man 2 fork` |
| **3** | 库函数 | `man 3 printf`, `man 3 malloc`, `man 3 strerror` |
| **4** | 特殊文件 | `man 4 null`, `man 4 random` |
| **5** | 文件格式 | `man 5 passwd`, `man 5 fstab` |
| **6** | 游戏 | `man 6 fortune` |
| **7** | 杂项 | `man 7 signal`, `man 7 ip`, `man 7 tcp` |
| **8** | 系统管理 | `man 8 mount`, `man 8 iptables` |

#### 常用 man 命令

```bash
# 查看特定章节
$ man 2 open           # 系统调用 open()
$ man 3 fopen          # 库函数 fopen()

# 搜索关键词
$ man -k socket        # 搜索包含 "socket" 的 man 页
$ apropos socket       # 同上

# 查看所有同名手册
$ man -a open          # 依次显示所有章节的 open

# 查看 man 页路径
$ man -w 2 write       # 显示 man 页文件路径
```

#### 为什么章节号很重要？

```bash
# open - 有多个含义！
$ man open             # 可能显示 man 1 open（命令）
$ man 2 open           # 系统调用 open()（你要的）
$ man 3 fopen          # C 库函数 fopen()

# printf - 同样有多个含义
$ man printf           # 可能显示 shell 命令 printf
$ man 3 printf         # C 库函数 printf()（你要的）

# 经验法则：
# - 查系统调用：man 2 xxx
# - 查库函数：  man 3 xxx
# - 查命令：    man 1 xxx 或直接 man xxx
```

---

## 代码实战

### 示例 1：GDB 调试练习（debug_demo.c）

本程序专门设计用于 GDB 调试练习：
- 多个函数嵌套调用（练习 backtrace）
- 指针操作（练习 print *ptr）
- 循环中的变量变化（练习 watchpoint）
- 一个故意留下的 bug（练习定位问题）

#### 建议的 GDB 练习步骤

```bash
# 1. 编译（必须加 -g）
$ gcc -Wall -Wextra -std=c11 -O0 -g -o debug_demo debug_demo.c

# 2. 启动 GDB
$ gdb ./debug_demo

# 3. 设置断点
(gdb) break main
(gdb) break compute_sum
(gdb) break find_max

# 4. 运行
(gdb) run

# 5. 单步执行，观察变量
(gdb) next
(gdb) print arr
(gdb) print *arr@5

# 6. 继续到下一个断点
(gdb) continue

# 7. 查看调用栈
(gdb) backtrace

# 8. 设置观察点
(gdb) watch sum

# 9. 寻找 bug：程序在 process_data 中有越界访问
(gdb) run
# 观察输出中的异常值，用 gdb 定位原因
```

### 示例 2：strace 观察目标（strace_demo.c）

本程序有意使用多种系统调用，以便在 strace 中观察丰富的输出：

```bash
# 跟踪所有系统调用
$ strace ./strace_demo

# 只看文件操作
$ strace -e trace=file ./strace_demo

# 查看每个调用的耗时
$ strace -T ./strace_demo

# 统计汇总
$ strace -c ./strace_demo
```

---

## 实验观察

### 实验 1：GDB 调试会话

```bash
$ gdb -tui ./debug_demo
(gdb) break main
(gdb) run
(gdb) layout src          # 打开源代码窗口
(gdb) next                # 逐行执行
(gdb) step                # 进入函数
(gdb) backtrace           # 查看调用栈
(gdb) info locals         # 查看局部变量
(gdb) print arr[0]@10     # 查看数组前 10 个元素
(gdb) continue            # 继续到下一个断点
```

### 实验 2：strace 输出分析

```bash
$ strace -T -e trace=open,openat,read,write,close,mmap,stat,fstat ./strace_demo 2>&1 | head -40

# 典型输出：
# openat(AT_FDCWD, "/tmp/strace_demo.txt", O_WRONLY|O_CREAT|O_TRUNC, 0644) = 3 <0.000024>
# write(3, "Hello from strace demo!\nLine 2\n"..., 64) = 64 <0.000008>
# close(3)                                = 0 <0.000006>
# openat(AT_FDCWD, "/tmp/strace_demo.txt", O_RDONLY) = 3 <0.000010>
# fstat(3, {st_mode=S_IFREG|0644, st_size=64, ...}) = 0 <0.000005>
# read(3, "Hello from strace demo!\nLine 2\n"..., 256) = 64 <0.000006>
# close(3)                                = 0 <0.000005>
```

### 实验 3：使用 AddressSanitizer 检测内存错误

```bash
# 编译时启用 ASan
$ gcc -Wall -Wextra -O0 -g -fsanitize=address -o debug_demo debug_demo.c

# 运行——ASan 会检测到越界访问
$ ./debug_demo
# ASan 输出详细的错误报告，包括越界位置和调用栈
```

---

## 常见陷阱

### 1. 忘记 -g 编译选项

```bash
# ❌ 没有 -g，gdb 无法显示源代码和变量名
$ gcc -O0 -o prog prog.c
$ gdb ./prog
(gdb) list
No symbol table is loaded.  Use the "file" command.

# ✅ 加上 -g
$ gcc -O0 -g -o prog prog.c
$ gdb ./prog
(gdb) list
1   #include <stdio.h>
2   int main(void) {
...
```

### 2. 优化级别影响调试

```bash
# ❌ -O2 优化会导致 gdb 行为"诡异"
$ gcc -O2 -g -o prog prog.c
$ gdb ./prog
(gdb) next   # 跳转到意想不到的行
(gdb) print x
$1 = <optimized out>   # 变量被优化掉了！

# ✅ 调试时用 -O0
$ gcc -O0 -g -o prog prog.c
```

### 3. man 章节混淆

```bash
# ❌ 想查 read() 系统调用，结果看到的是 shell 内建命令
$ man read   # 可能显示 bash 的 read 命令

# ✅ 明确指定章节
$ man 2 read   # 系统调用 read()
```

### 4. strace 输出到 stderr

```bash
# strace 的输出是在 stderr，程序自身的输出在 stdout
# ❌ 直接重定向 stdout 不会捕获 strace 输出
$ strace ./prog > output.txt    # strace 输出仍在终端

# ✅ 使用 -o 选项
$ strace -o trace.log ./prog    # strace 输出到文件

# ✅ 或重定向 stderr
$ strace ./prog 2> trace.log    # strace 输出到文件
```

### 5. Makefile 使用空格代替 Tab

```makefile
# ❌ 规则命令行必须用 Tab 缩进，不能用空格
all: prog
    gcc -o prog prog.c     # ← 如果这是空格，make 会报错

# ✅ 必须用 Tab
all: prog
	gcc -o prog prog.c     # ← Tab 缩进
```

---

## 小节总结

| 工具 | 核心要点 |
|------|----------|
| **gcc** | `-Wall -Wextra` 始终使用；调试用 `-O0 -g`；发布用 `-O2` |
| **make** | 使用变量和模式规则保持 Makefile 简洁；Tab 缩进命令行 |
| **gdb** | 必须 `-g` 编译；掌握 break/next/step/print/backtrace；TUI 模式提升效率 |
| **strace** | `-c` 统计汇总；`-T` 显示耗时；`-e trace=` 过滤；输出在 stderr |
| **man** | 系统调用看第 2 节，库函数看第 3 节，始终指定章节号 |

---

## 练习题

1. **基础**：编写一个 Makefile，能够编译当前目录下所有 `.c` 文件为独立的可执行文件，支持 `make all` 和 `make clean`。

2. **GDB**：使用 GDB 调试 `debug_demo.c`，找到程序中故意留下的 bug。记录你使用了哪些 GDB 命令来定位问题。

3. **strace**：使用 `strace -c` 分析 `cat /etc/passwd` 的系统调用统计。`read` 被调用了几次？每次读了多少字节？（提示：用 `strace -e read cat /etc/passwd`）

4. **man**：使用 `man` 回答以下问题：
   - `open()` 系统调用的 `flags` 参数有哪些可选值？（`man 2 open`）
   - `malloc()` 返回 NULL 时 `errno` 会被设置吗？（`man 3 malloc`）
   - `/proc/self/maps` 文件的格式是什么？（`man 5 proc`）

5. **综合**：用 `gcc -S` 将 `debug_demo.c` 编译为汇编代码，找到 `main` 函数的起始位置。然后在 GDB 中使用 `disassemble main` 对比。哪些信息在汇编中可见但在 C 源码中不可见？
