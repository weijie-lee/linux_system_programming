# 0.7 编译链接过程

## 概述

当你执行 `gcc main.c -o main` 时，看似简单的一条命令背后，实际上经历了 **四个阶段** 的复杂处理：预处理、编译、汇编、链接。理解这个过程对于 Linux 系统编程至关重要，因为：

1. **调试能力**：遇到 "undefined reference"、"multiple definition" 等链接错误时，你能准确定位问题。
2. **性能优化**：理解静态链接与动态链接的区别，选择合适的库链接方式。
3. **系统理解**：明白内核如何加载和执行一个 ELF 可执行文件，为后续学习进程管理打基础。
4. **工程实践**：大型项目的构建系统（Makefile、CMake）本质上就是在控制这四个阶段。

```
┌──────────┐    ┌──────────┐    ┌──────────┐    ┌──────────┐    ┌────────────┐
│  .c 源码  │───→│ 预处理 -E │───→│ 编译 -S  │───→│ 汇编 -c  │───→│  链接 ld   │
│          │    │  → .i    │    │  → .s    │    │  → .o    │    │  → a.out   │
└──────────┘    └──────────┘    └──────────┘    └──────────┘    └────────────┘
                 文本替换         语法/语义分析     机器码生成       符号解析
                 宏展开           优化              重定位信息       地址绑定
                 文件包含         生成汇编                          库合并
```

---

## 核心概念

### 1. 四阶段详解

#### 阶段一：预处理（Preprocessing）

```bash
gcc -E main.c -o main.i
```

**输入**：`.c` 源文件  
**输出**：`.i` 预处理后的文件（仍然是 C 代码）

预处理器执行的操作：
- 展开所有 `#define` 宏
- 处理所有 `#include`（递归插入头文件内容）
- 处理条件编译 `#ifdef`/`#if`
- 删除所有注释
- 插入 `#line` 标记（供编译器追踪原始行号）

```bash
# 查看预处理结果（通常有几千行，因为系统头文件被展开）
gcc -E main.c | wc -l      # 查看行数
gcc -E -P main.c            # -P 去掉 #line 标记，更易读
```

#### 阶段二：编译（Compilation）

```bash
gcc -S main.c -o main.s
```

**输入**：`.i` 预处理后的文件  
**输出**：`.s` 汇编文件

这是最核心的阶段，编译器执行：
1. **词法分析**：将字符流转换为记号（token）流
2. **语法分析**：构建抽象语法树（AST）
3. **语义分析**：类型检查、作用域解析
4. **中间代码生成**：生成与平台无关的中间表示（IR）
5. **优化**：常量折叠、死代码消除、循环优化等（由 `-O` 级别控制）
6. **目标代码生成**：将 IR 转换为目标平台的汇编代码

```bash
# 查看生成的汇编（AT&T 语法，默认）
gcc -S -O0 main.c -o main.s
# 使用 Intel 语法（更易读）
gcc -S -O0 -masm=intel main.c -o main_intel.s
```

#### 阶段三：汇编（Assembly）

```bash
gcc -c main.c -o main.o
```

**输入**：`.s` 汇编文件  
**输出**：`.o` 目标文件（ELF 格式的可重定位目标文件）

汇编器将汇编指令翻译为机器码，生成的 `.o` 文件包含：
- `.text` 段：机器指令
- `.data` 段：已初始化的全局/静态变量
- `.bss` 段：未初始化的全局/静态变量（只记录大小，不占文件空间）
- `.rodata` 段：只读数据（字符串常量等）
- 符号表（symbol table）：记录定义和引用的符号
- 重定位表（relocation table）：记录需要在链接时修正的地址

#### 阶段四：链接（Linking）

```bash
gcc main.o math_utils.o -o main
```

**输入**：一个或多个 `.o` 目标文件 + 库文件  
**输出**：可执行文件（ELF 格式）

链接器（`ld`）的工作：
1. **符号解析（Symbol Resolution）**：将每个符号引用与一个符号定义关联
2. **段合并**：将所有 `.o` 文件的同名段合并
3. **重定位（Relocation）**：修正代码中的地址引用，绑定到最终的虚拟地址
4. **生成可执行文件**：写入 ELF 头、程序头表等

### 2. ELF 文件格式

ELF（Executable and Linkable Format）是 Linux 下最重要的二进制格式，有三种类型：

| ELF 类型 | 说明 | 典型文件 |
|----------|------|----------|
| 可重定位文件（Relocatable） | 编译但未链接的目标文件 | `.o` 文件 |
| 可执行文件（Executable） | 完全链接的可运行程序 | `a.out`、`/bin/ls` |
| 共享目标文件（Shared Object） | 动态链接库 | `.so` 文件 |

ELF 文件结构：

```
┌─────────────────────┐
│     ELF Header      │ ← 魔数、类型、入口地址、段表偏移
├─────────────────────┤
│  Program Header     │ ← 告诉内核如何加载段到内存（运行时视图）
│  Table              │
├─────────────────────┤
│  .text              │ ← 代码段
│  .rodata            │ ← 只读数据
│  .data              │ ← 已初始化数据
│  .bss               │ ← 未初始化数据
│  .symtab            │ ← 符号表
│  .strtab            │ ← 字符串表
│  .rel.text          │ ← 重定位信息
│  ...                │
├─────────────────────┤
│  Section Header     │ ← 描述各段的属性（链接时视图）
│  Table              │
└─────────────────────┘
```

### 3. 符号表（Symbol Table）

符号表记录了目标文件中定义和引用的所有符号（函数名、全局变量名）。每个符号有：

- **名称**：符号的字符串名
- **值**：在段中的偏移或绝对地址
- **大小**：符号占用的字节数
- **绑定**：`LOCAL`（`static` 的）、`GLOBAL`（全局可见）、`WEAK`
- **类型**：`FUNC`（函数）、`OBJECT`（变量）、`NOTYPE`
- **段**：符号属于哪个段（`.text`、`.data` 等）

```bash
# 查看符号表
nm main.o
# 输出格式: 地址 类型 名称
# T = text (代码), D = data, B = bss, U = undefined (需要链接时解析)
```

### 4. 静态链接 vs 动态链接

#### 静态链接

```bash
# 创建静态库
ar rcs libmath.a math_utils.o
# 使用静态库
gcc main.o -L. -lmath -o main_static
# 或显式静态链接
gcc -static main.o math_utils.o -o main_static
```

特点：
- 所有库代码被复制到可执行文件中
- 可执行文件体积大，但独立运行，不依赖外部 `.so`
- 更新库需要重新编译链接

#### 动态链接

```bash
# 创建共享库
gcc -shared -fPIC -o libmath.so math_utils.c
# 使用共享库
gcc main.o -L. -lmath -o main_dynamic
```

特点：
- 可执行文件只记录对共享库的引用
- 运行时由动态链接器（`ld-linux.so`）加载 `.so` 文件
- 多个程序共享同一份库的内存映射
- 更新库（保持 ABI 兼容）无需重新编译程序

| 对比维度 | 静态链接 | 动态链接 |
|----------|---------|---------|
| 可执行文件大小 | 大 | 小 |
| 运行时依赖 | 无 | 需要 `.so` 文件 |
| 内存使用 | 每个进程一份 | 多进程共享 |
| 更新库 | 需重新编译 | 替换 `.so` 即可 |
| 加载速度 | 快（无需解析） | 稍慢（动态解析） |
| 适用场景 | 嵌入式、容器 | 桌面/服务器应用 |

---

## 内核视角

### ELF 程序的加载过程

当你在 shell 中执行 `./main` 时，从内核角度看：

```
用户: ./main
    │
    ▼
shell: fork() + execve("./main", argv, envp)
    │
    ▼
内核: sys_execve()
    │
    ├──→ 读取文件头前 128 字节
    │    检查魔数: 0x7f 'E' 'L' 'F'
    │
    ├──→ search_binary_handler()
    │    匹配 ELF 格式 → load_elf_binary()
    │
    ├──→ load_elf_binary():
    │    1. 解析 ELF Header 和 Program Header Table
    │    2. 遍历 PT_LOAD 段，用 mmap() 映射到进程地址空间
    │    3. 设置 .bss 段（清零）
    │    4. 如果是动态链接程序：
    │       - 查找 PT_INTERP 段获取动态链接器路径
    │       - 通常是 /lib64/ld-linux-x86-64.so.2
    │       - mmap() 加载动态链接器
    │       - 将控制权交给动态链接器的入口点
    │    5. 如果是静态链接程序：
    │       - 直接跳转到 ELF 入口点（e_entry）
    │
    ▼
动态链接器 (ld-linux.so):
    1. 加载所有依赖的共享库 (.so)
    2. 进行符号解析和重定位
    3. 调用各 .so 的初始化函数 (.init_array)
    4. 跳转到程序的 _start
    │
    ▼
_start (crt1.o):
    - 设置栈
    - 调用 __libc_start_main()
    - __libc_start_main() 调用 main()
```

### 关键内核数据结构

- `struct linux_binprm`：保存可执行文件的加载信息
- `struct elf_phdr`：ELF Program Header，描述段到内存的映射
- `vm_area_struct`：内核为每个内存映射创建的 VMA 结构

### 查看实际加载情况

```bash
# 查看进程的内存映射
cat /proc/self/maps

# 查看程序的 INTERP 段（动态链接器路径）
readelf -l main | grep INTERP

# 用 strace 观察 execve 和 mmap 调用
strace -f -e trace=execve,mmap,open ./main
```

---

## API 详解

### GCC 编译选项

| 选项 | 阶段 | 说明 |
|------|------|------|
| `-E` | 预处理 | 只进行预处理，输出到 stdout |
| `-S` | 编译 | 预处理 + 编译，生成 `.s` 汇编文件 |
| `-c` | 汇编 | 预处理 + 编译 + 汇编，生成 `.o` 目标文件 |
| （无） | 链接 | 四个阶段全部执行，生成可执行文件 |
| `-o file` | 所有 | 指定输出文件名 |
| `-Wall` | 编译 | 开启常见警告 |
| `-Wextra` | 编译 | 开启额外警告 |
| `-Werror` | 编译 | 将警告视为错误 |
| `-g` | 编译/链接 | 生成调试信息（DWARF） |
| `-O0`/`-O1`/`-O2`/`-O3`/`-Os` | 编译 | 优化级别 |
| `-I dir` | 预处理 | 添加头文件搜索路径 |
| `-L dir` | 链接 | 添加库搜索路径 |
| `-l name` | 链接 | 链接库 `libname.so` 或 `libname.a` |
| `-static` | 链接 | 强制静态链接 |
| `-shared` | 链接 | 生成共享库 |
| `-fPIC` | 编译 | 生成位置无关代码（共享库必需） |
| `-v` | 所有 | 显示详细编译过程 |
| `-save-temps` | 所有 | 保留中间文件（`.i`、`.s`、`.o`） |

### 二进制分析工具

#### `nm` — 查看符号表

```bash
nm main.o                  # 查看目标文件符号
nm -C main                 # C++ 符号反修饰（demangle）
nm -g main.o               # 只显示全局（外部）符号
nm -u main.o               # 只显示未定义的符号
nm --size-sort main        # 按大小排序

# 常见符号类型
# T/t = text (代码段), 大写=全局, 小写=局部
# D/d = data (已初始化数据段)
# B/b = bss (未初始化数据段)
# U   = undefined (未定义，需要链接解析)
# R/r = rodata (只读数据段)
# W/w = weak symbol (弱符号)
```

#### `objdump` — 反汇编和段信息

```bash
objdump -d main.o          # 反汇编代码段
objdump -D main.o          # 反汇编所有段
objdump -S main            # 混合源码和汇编（需要 -g 编译）
objdump -t main.o          # 符号表（类似 nm）
objdump -h main.o          # 段头信息
objdump -r main.o          # 重定位信息
objdump -x main            # 全部头信息
```

#### `readelf` — 详细 ELF 信息

```bash
readelf -h main             # ELF 文件头
readelf -l main             # Program Header Table（段到内存的映射）
readelf -S main             # Section Header Table（所有段列表）
readelf -s main             # 符号表
readelf -r main.o           # 重定位表
readelf -d main             # 动态段（.dynamic）
readelf -a main             # 所有信息
```

#### `ldd` — 查看动态库依赖

```bash
ldd main                    # 列出依赖的共享库
ldd -v main                 # 详细版本信息

# 注意：ldd 实际上会执行目标程序！对不信任的程序使用：
objdump -p main | grep NEEDED
# 或
readelf -d main | grep NEEDED
```

#### `ldconfig` — 管理动态库缓存

```bash
ldconfig -p                  # 列出缓存中的所有共享库
ldconfig -p | grep libm      # 搜索特定库
sudo ldconfig                # 更新缓存（安装新库后执行）
```

---

## 代码实战

### 实战 1：多文件编译

本目录提供了一个典型的多文件 C 项目：

```
math_utils.h    ← 头文件：函数声明 + include guard
math_utils.c    ← 实现：add() 和 multiply() 的定义
main.c          ← 主程序：调用 math_utils 的函数
```

#### 逐步编译

```bash
# 第一步：分别编译为目标文件
gcc -Wall -Wextra -std=c11 -O0 -g -c math_utils.c -o math_utils.o
gcc -Wall -Wextra -std=c11 -O0 -g -c main.c -o main.o

# 第二步：链接为可执行文件
gcc math_utils.o main.o -o main

# 或一步完成
gcc -Wall -Wextra -std=c11 -O0 -g -o main main.c math_utils.c
```

#### 使用 Makefile

```bash
make        # 编译所有目标
make clean  # 清理
```

### 实战 2：符号可见性（`symbol_visibility.c`）

演示 `extern`、`static` 如何影响符号在目标文件中的可见性，以及如何用 `nm` 查看。

### 实战 3：静态变量与链接（`static_lib_demo.c`）

演示文件作用域的 `static` 变量如何影响链接行为，以及全局变量和静态变量的符号类型差异。

---

## 实验观察

### 实验 1：查看四个阶段的中间文件

```bash
# 保留所有中间文件
gcc -save-temps -Wall -Wextra -std=c11 -O0 -g -o main main.c math_utils.c

# 查看预处理结果
wc -l main.i               # 通常几百到几千行
head -20 main.i             # 查看 #line 标记

# 查看汇编
cat main.s                  # 查看 AT&T 语法汇编

# 查看目标文件信息
file main.o                 # "ELF 64-bit LSB relocatable..."
file main                   # "ELF 64-bit LSB executable..."
```

### 实验 2：用 `nm` 分析符号

```bash
# 编译目标文件
gcc -c -Wall -std=c11 main.c math_utils.c

# 查看 main.o 的符号
nm main.o
# U add          ← main.o 引用了 add，但没有定义（Undefined）
# U multiply     ← 同上
# T main         ← main.o 定义了 main 函数（Text 段）
# U printf       ← 引用了 printf

# 查看 math_utils.o 的符号
nm math_utils.o
# T add          ← math_utils.o 定义了 add
# T multiply     ← math_utils.o 定义了 multiply

# 链接后查看完整可执行文件
nm main | grep -E 'add|multiply|main'
# 所有 U 都已解析，有了具体地址
```

### 实验 3：用 `objdump` 查看反汇编

```bash
# 查看 math_utils.o 的反汇编
objdump -d math_utils.o

# 混合源码和汇编（需要 -g 编译）
objdump -S math_utils.o

# 查看重定位信息
objdump -r main.o
# 可以看到 call add 处有一个 R_X86_64_PLT32 重定位条目
```

### 实验 4：用 `readelf` 分析 ELF

```bash
# ELF 文件头
readelf -h main
# 重点关注: Entry point address, Type (EXEC/DYN)

# Program Header Table（运行时视图）
readelf -l main
# 重点关注: LOAD 段（映射到内存的段）

# Section Header Table（链接时视图）
readelf -S main
# 可以看到 .text, .data, .bss, .rodata 等段的地址和大小
```

### 实验 5：用 `ldd` 查看动态库依赖

```bash
ldd main
# 典型输出:
#   linux-vdso.so.1 => (0x00007fff...)
#   libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6 (0x00007f...)
#   /lib64/ld-linux-x86-64.so.2 (0x00007f...)

# 对比静态链接
gcc -static -o main_static main.c math_utils.c
ldd main_static
# "not a dynamic executable"

# 文件大小对比
ls -la main main_static
```

---

## 常见陷阱

### 陷阱 1：Undefined reference（未定义引用）

```
main.o: In function `main':
main.c:(.text+0x15): undefined reference to `add'
```

**原因**：链接时找不到符号的定义。

**常见场景**：
- 忘记链接提供该函数的 `.o` 或库文件
- 头文件声明了函数但没有实现
- C++ 与 C 混编时缺少 `extern "C"`
- 拼写错误

**解决**：
```bash
# 检查哪个文件定义了该符号
nm -g *.o | grep add
# 确保链接命令包含该文件
gcc main.o math_utils.o -o main
```

### 陷阱 2：Multiple definition（重复定义）

```
math_utils.o: multiple definition of `add'
other_utils.o: first defined here
```

**原因**：同一个全局符号在多个 `.o` 文件中有定义。

**常见场景**：
- 在头文件中定义了函数（而非声明）
- 头文件中定义了全局变量而不是 `extern` 声明
- 忘记给内部函数加 `static`

**解决**：
- 头文件中只放声明，定义放在 `.c` 文件
- 头文件中的变量用 `extern`；在一个 `.c` 文件中定义
- 内部函数用 `static` 限制作用域

### 陷阱 3：库的链接顺序

```bash
# 错误：libm 在 main.o 之前，链接器还不知道需要 sin()
gcc -lm main.o -o main

# 正确：目标文件在前，库在后
gcc main.o -lm -o main
```

**规则**：链接器从左到右扫描。当处理一个 `.o` 文件时，记录未解析的符号；当处理一个库时，只提取能解析当前未定义符号的成员。因此，**需要被引用的库必须放在引用者之后**。

### 陷阱 4：静态链接 vs 动态链接的文件大小

```bash
# 动态链接
gcc -o main_dynamic main.c math_utils.c
# 静态链接（包含了完整的 libc）
gcc -static -o main_static main.c math_utils.c

ls -lh main_dynamic main_static
# main_dynamic:  ~16K
# main_static:   ~800K+ (因为包含了 libc 的所有用到的代码)
```

### 陷阱 5：头文件没有 Include Guard

如果头文件被间接包含多次，没有 include guard 会导致重复定义错误：

```c
/* BAD: no include guard */
struct point { int x, y; };  /* 包含两次 → "redefinition of 'struct point'" */

/* GOOD: traditional include guard */
#ifndef POINT_H
#define POINT_H
struct point { int x, y; };
#endif
```

### 陷阱 6：忘记 `-fPIC` 编译共享库

```bash
# 错误：没有 -fPIC
gcc -shared -o libfoo.so foo.c
# 可能报错: "relocation R_X86_64_32 against `.rodata' can not be used when making a shared object"

# 正确
gcc -shared -fPIC -o libfoo.so foo.c
```

`-fPIC`（Position-Independent Code）确保代码使用相对寻址，使得共享库可以被加载到任意虚拟地址。

---

## 面试高频题

### Q1: 从 `.c` 到可执行文件经历哪些阶段？

四个阶段：
1. **预处理**（`-E`）：宏展开、文件包含、条件编译 → `.i`
2. **编译**（`-S`）：词法/语法/语义分析、优化、生成汇编 → `.s`
3. **汇编**（`-c`）：汇编指令 → 机器码，生成目标文件 → `.o`（ELF 可重定位文件）
4. **链接**：符号解析、重定位、段合并 → 可执行文件（ELF 可执行文件）

### Q2: 静态链接和动态链接的区别？

- **静态链接**：将库代码复制到可执行文件中。文件大，独立运行，更新需重新编译。
- **动态链接**：运行时由 `ld-linux.so` 加载 `.so` 文件。文件小，多进程共享，更新只需替换 `.so`。

### Q3: 解释 "undefined reference" 错误

链接器在所有提供的 `.o` 文件和库中找不到某个符号的定义。需要检查：
1. 该函数是否有实现（不仅是声明）
2. 提供实现的文件是否被包含在编译命令中
3. 库的链接顺序是否正确
4. 函数签名是否匹配（尤其是 C/C++ 混编时）

### Q4: ELF 文件中的 `.text`、`.data`、`.bss` 段分别存什么？

- `.text`：可执行的机器指令（代码）
- `.data`：已初始化的全局变量和静态变量
- `.bss`：未初始化（或零初始化）的全局变量和静态变量。文件中不占空间，加载时分配并清零
- `.rodata`：只读数据（字符串常量、`const` 全局变量等）

### Q5: `nm` 输出中 `T`、`U`、`D`、`B` 分别表示什么？

- `T`（Text）：该符号在代码段中定义（全局函数）
- `t`：同上但是局部的（`static` 函数）
- `U`（Undefined）：该符号被引用但未在此文件定义
- `D`（Data）：在已初始化数据段中定义的全局变量
- `B`（BSS）：在未初始化数据段中定义的全局变量

### Q6: 为什么共享库需要 `-fPIC`？

PIC（Position-Independent Code）使用相对寻址而非绝对寻址。共享库被 `mmap()` 到不同进程的不同虚拟地址，如果使用绝对地址，每次加载都需要修改代码段（破坏共享），PIC 则避免了这个问题。

### Q7: 程序执行时 `_start` 和 `main` 的关系？

`_start` 是 ELF 可执行文件的真正入口点（由 `crt1.o` 提供）。它设置好运行环境后调用 `__libc_start_main()`，后者完成 libc 初始化、调用全局构造函数、最终调用 `main()`。`main()` 返回后，`__libc_start_main()` 调用 `exit()` 来执行清理和终止进程。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 四阶段流水线 | 预处理 → 编译 → 汇编 → 链接 |
| 每阶段的 gcc 选项 | `-E`、`-S`、`-c`、（无选项=全部） |
| ELF 三种类型 | 可重定位（`.o`）、可执行、共享对象（`.so`） |
| 符号表 | 用 `nm` 查看，`T/D/B/U` 等类型 |
| 静态链接 | `ar` 创建 `.a`，代码复制到可执行文件 |
| 动态链接 | `-shared -fPIC` 创建 `.so`，运行时加载 |
| 链接顺序 | 引用者在前，提供者在后 |
| 分析工具 | `nm`、`objdump`、`readelf`、`ldd`、`strace` |
| 内核加载 | `execve()` → `load_elf_binary()` → `ld-linux.so` → `_start` → `main()` |

> **一句话总结**：理解从源码到可执行文件的完整旅程，是掌握 C 语言系统编程的底层基石——它将 "写代码" 和 "代码如何在机器上运行" 连接起来。

---

## 练习题

### 练习 1：四阶段实验
对 `main.c` 执行以下命令，记录每个阶段产生的文件大小，并回答：为什么 `.i` 文件比 `.c` 大得多？
```bash
gcc -E main.c -o main.i
gcc -S main.c -o main.s
gcc -c main.c -o main.o
gcc main.o math_utils.o -o main
ls -la main.i main.s main.o main
```

### 练习 2：符号分析
编译 `math_utils.c` 和 `main.c` 为目标文件，用 `nm` 分析：
- `math_utils.o` 中有哪些符号？类型是什么？
- `main.o` 中有哪些未定义符号？
- 链接后的 `main` 中这些符号的地址是什么？

### 练习 3：创建和使用静态库
将 `math_utils.o` 打包为静态库 `libmath.a`，然后只用 `-L` 和 `-l` 选项链接。验证生成的可执行文件与直接链接 `.o` 文件的行为一致。

```bash
ar rcs libmath.a math_utils.o
gcc main.o -L. -lmath -o main_from_lib
./main_from_lib
```

### 练习 4：动态库实验
将 `math_utils.c` 编译为共享库 `libmath.so`，动态链接生成可执行文件。使用 `ldd` 查看依赖，并尝试不设置 `LD_LIBRARY_PATH` 直接运行，观察报错信息。

### 练习 5：重定位观察
编译 `main.c` 为 `.o` 文件，使用 `objdump -r main.o` 查看重定位条目。解释每个条目的含义：
- 哪些符号需要重定位？
- 重定位类型是什么？
- 链接后这些位置会填入什么值？
