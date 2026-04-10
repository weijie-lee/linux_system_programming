# 0.6 宏与预处理

## 概述

在 C 语言的编译流程中，**预处理器（Preprocessor）** 是编译器真正开始工作之前的第一道工序。它本质上是一个 **文本替换引擎**：在编译器看到你的代码之前，预处理器先对源文件进行一轮纯文本层面的变换——包括宏展开、文件包含、条件编译等。

为什么需要宏和预处理？

1. **代码复用与抽象**：通过 `#define` 定义常量和宏函数，避免魔法数字（magic number），提高可读性。
2. **条件编译**：同一份源代码可以根据编译选项生成不同的目标——调试版本、发布版本、跨平台适配等。
3. **文件组织**：`#include` 机制让我们可以将声明和实现分离到不同文件，实现模块化。
4. **元编程能力**：通过字符串化（`#`）、记号粘贴（`##`）、可变参数宏（variadic macros）和 X-macro 等高级技巧，可以在编译前生成大量重复代码。

> **核心认知**：预处理发生在编译之前。宏不是函数，不遵守作用域规则，不做类型检查。理解这一点是正确使用宏的前提。

---

## 核心概念

### 1. 预处理的阶段

C 标准定义的翻译阶段（translation phases）中，与预处理直接相关的是阶段 1-4：

| 阶段 | 动作 |
|------|------|
| 1 | 将源文件字符映射到源字符集，处理三字符组（trigraph） |
| 2 | 拼接物理行（反斜杠 `\` 续行） |
| 3 | 将源文件分解为预处理记号（token）和空白 |
| 4 | **执行预处理指令**：宏展开、`#include`、条件编译等 |

阶段 4 结束后，所有的 `#define`、`#include`、`#ifdef` 等指令都已消失，编译器看到的是一个纯净的、展开后的翻译单元（translation unit）。

### 2. `#define`：对象式宏与函数式宏

#### 对象式宏（Object-like Macro）

```c
#define BUFFER_SIZE 1024
#define PI          3.14159265358979323846
#define VERSION     "2.1.0"
```

- 简单的文本替换：出现 `BUFFER_SIZE` 的地方，预处理后变成 `1024`。
- 约定俗成使用全大写加下划线命名。

#### 函数式宏（Function-like Macro）

```c
#define MAX(a, b)       ((a) > (b) ? (a) : (b))
#define SQUARE(x)       ((x) * (x))
#define SWAP(a, b, T)   do { T _tmp = (a); (a) = (b); (b) = _tmp; } while (0)
```

**关键要点**：
- 宏名与左括号之间 **不能有空格**，否则变成对象式宏。
- 每个参数都要加括号 `(x)`，整个表达式也要加括号 `((x) * (x))`——防止运算符优先级陷阱。
- 多语句宏用 `do { ... } while (0)` 包裹，确保在 `if-else` 中安全使用。

### 3. `#include`

```c
#include <stdio.h>      /* 在系统头文件目录搜索 */
#include "my_header.h"  /* 先在当前目录搜索，再搜索系统目录 */
```

`#include` 的本质是将目标文件的内容原封不动地插入到当前位置。因此需要 **include guard** 防止重复包含。

### 4. 条件编译

```c
#ifdef DEBUG
    printf("debug: x = %d\n", x);
#endif

#ifndef MY_HEADER_H
#define MY_HEADER_H
/* header content */
#endif

#if defined(__linux__)
    /* Linux-specific code */
#elif defined(_WIN32)
    /* Windows-specific code */
#else
    #error "Unsupported platform"
#endif

#if __STDC_VERSION__ >= 201112L
    /* C11 features available */
#endif
```

- `#ifdef X` 等价于 `#if defined(X)`
- `#ifndef X` 等价于 `#if !defined(X)`
- `#if` 支持整数常量表达式和 `defined()` 运算符
- `#error` 可以在编译时输出错误信息并终止编译

### 5. `#pragma`

```c
#pragma once              /* 非标准但广泛支持的 include guard 替代方案 */
#pragma pack(push, 1)     /* 设置结构体对齐为 1 字节 */
#pragma pack(pop)         /* 恢复之前的对齐设置 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
/* ... */
#pragma GCC diagnostic pop
```

`#pragma` 是编译器特定的指令，不同编译器支持不同的 pragma。`_Pragma("...")` 是 C99 引入的运算符形式，可以在宏中使用。

### 6. 字符串化（Stringification）`#`

`#` 运算符将宏参数转换为字符串字面量：

```c
#define STRINGIFY(x) #x
#define TOSTRING(x)  STRINGIFY(x)

STRINGIFY(hello)       /* -> "hello" */
STRINGIFY(1 + 2)       /* -> "1 + 2" */

#define VERSION_NUM 42
TOSTRING(VERSION_NUM)  /* -> "42"（先展开宏，再字符串化） */
STRINGIFY(VERSION_NUM) /* -> "VERSION_NUM"（不展开，直接字符串化） */
```

> **两级宏技巧**：要字符串化一个宏的值（而非名字），需要两级宏。`TOSTRING` 先让参数展开，再由 `STRINGIFY` 转换。

### 7. 记号粘贴（Token Pasting）`##`

`##` 运算符将两个记号拼接成一个新记号：

```c
#define CONCAT(a, b) a##b
#define MAKE_FUNC(name) void func_##name(void)

CONCAT(foo, bar)     /* -> foobar */
MAKE_FUNC(init)      /* -> void func_init(void) */
```

常用于自动生成函数名、变量名等，是 X-macro 的基础。

### 8. 可变参数宏（Variadic Macros）

C99 引入了 `__VA_ARGS__`：

```c
#define LOG(fmt, ...) fprintf(stderr, "[LOG] " fmt "\n", ##__VA_ARGS__)
```

- `...` 表示可变参数，在替换列表中用 `__VA_ARGS__` 引用。
- GCC 扩展 `##__VA_ARGS__`：当可变参数为空时，自动去掉前面的逗号。
- C23 引入了 `__VA_OPT__(,)` 作为标准替代方案。

### 9. X-Macros

X-macro 是一种利用宏重复生成代码的模式：

```c
/* 定义数据表 */
#define COLOR_TABLE(X) \
    X(RED,   0xFF0000) \
    X(GREEN, 0x00FF00) \
    X(BLUE,  0x0000FF)

/* 生成枚举 */
#define ENUM_ENTRY(name, val) COLOR_##name = val,
enum Color {
    COLOR_TABLE(ENUM_ENTRY)
};
#undef ENUM_ENTRY

/* 生成字符串数组 */
#define STR_ENTRY(name, val) [COLOR_##name] = #name,
const char *color_names[] = {
    COLOR_TABLE(STR_ENTRY)
};
#undef STR_ENTRY
```

X-macro 可以保证枚举值和字符串名称始终同步，减少手动维护的错误。

---

## API 详解

### 预处理指令一览

| 指令 | 语法 | 说明 |
|------|------|------|
| `#define` | `#define NAME value` | 对象式宏定义 |
| `#define` | `#define NAME(args) body` | 函数式宏定义 |
| `#undef` | `#undef NAME` | 取消宏定义 |
| `#include` | `#include <file>` / `#include "file"` | 文件包含 |
| `#if` | `#if expr` | 条件编译（整数常量表达式） |
| `#ifdef` | `#ifdef NAME` | 等价于 `#if defined(NAME)` |
| `#ifndef` | `#ifndef NAME` | 等价于 `#if !defined(NAME)` |
| `#elif` | `#elif expr` | 条件编译 else if |
| `#else` | `#else` | 条件编译 else |
| `#endif` | `#endif` | 结束条件编译块 |
| `#error` | `#error message` | 产生编译错误 |
| `#warning` | `#warning message` | 产生编译警告（GCC 扩展） |
| `#pragma` | `#pragma directive` | 编译器特定指令 |
| `#line` | `#line num "file"` | 修改 `__LINE__` 和 `__FILE__` |

### 预定义宏

| 宏 | 类型 | 说明 | 示例值 |
|----|------|------|--------|
| `__FILE__` | `const char*` | 当前源文件名 | `"main.c"` |
| `__LINE__` | `int` | 当前行号 | `42` |
| `__func__` | `const char*` | 当前函数名（C99，技术上不是宏） | `"main"` |
| `__DATE__` | `const char*` | 编译日期 | `"Apr 10 2026"` |
| `__TIME__` | `const char*` | 编译时间 | `"14:30:00"` |
| `__STDC__` | `int` | 符合标准时为 1 | `1` |
| `__STDC_VERSION__` | `long` | C 标准版本 | `201112L`（C11） |
| `__STDC_HOSTED__` | `int` | 宿主环境为 1 | `1` |
| `__COUNTER__` | `int` | 每次使用递增（GCC 扩展） | `0, 1, 2, ...` |

> **注意**：`__func__` 严格来说是函数局部的 `static const char[]` 变量，而非预处理宏。但使用方式与预定义宏类似。

---

## 代码实战

### 实战 1：基本宏用法（`macro_basics.c`）

演示对象式宏、函数式宏、字符串化、记号粘贴和预定义宏的综合使用。展示两级宏技巧将宏值（而非宏名）转化为字符串。

### 实战 2：宏陷阱演示（`macro_pitfalls.c`）

通过反面教材展示宏最常见的三大陷阱：
- `MAX(i++, j++)` 导致副作用参数被多次求值
- 缺少括号导致运算优先级错误
- 多语句宏在 `if-else` 中断裂

同时对比宏与 `inline` 函数的区别。

### 实战 3：条件编译（`conditional_compile.c`）

演示 `#ifdef DEBUG` 调试开关、平台检测、特性开关和 `_Static_assert` 编译期断言。

### 实战 4：可变参数宏（`variadic_macro.c`）

构建一个带文件名/行号/日志级别的 `LOG` 宏系统，演示 `__VA_ARGS__` 和 `##__VA_ARGS__` 的用法，以及安全清理宏。

---

## 实验观察

### 实验 1：使用 `gcc -E` 查看预处理输出

```bash
# 查看 macro_basics.c 预处理后的结果
gcc -E macro_basics.c -o macro_basics.i
# 过滤掉系统头文件内容，只看用户代码
gcc -E -P macro_basics.c | tail -50

# 带 DEBUG 宏的预处理
gcc -E -DDEBUG conditional_compile.c | grep -A5 'debug_print'
```

**观察要点**：
- 所有 `#define` 都消失了，宏调用处被替换为展开后的文本。
- `#include` 处被替换为头文件的完整内容（通常几千行）。
- `#ifdef` 块中不满足条件的代码被完全删除。

### 实验 2：宏展开调试

```bash
# GCC 专属：显示宏展开的详细过程
gcc -E -dM macro_basics.c | head -20     # 列出所有宏定义
gcc -E -dD macro_basics.c | head -50     # 显示宏定义和展开
```

### 实验 3：对比宏与内联函数

```bash
# 编译宏版本和 inline 版本，对比生成的汇编
gcc -S -O2 macro_pitfalls.c -o macro_pitfalls.s
# 查看汇编中 MAX 宏和 inline_max 函数的区别
```

---

## 常见陷阱

### 陷阱 1：宏参数的副作用（双重求值）

```c
#define MAX(a, b) ((a) > (b) ? (a) : (b))

int i = 3, j = 5;
int result = MAX(i++, j++);
/* 展开为: ((i++) > (j++) ? (i++) : (j++))
 * j 被递增了两次！结果: result=6, i=4, j=7 */
```

**解决方案**：
- 使用 `inline` 函数替代
- GCC 扩展：`typeof` + 语句表达式
  ```c
  #define MAX(a, b) ({ typeof(a) _a = (a); typeof(b) _b = (b); _a > _b ? _a : _b; })
  ```

### 陷阱 2：缺少括号

```c
#define SQUARE(x) x * x
int result = SQUARE(2 + 3);  /* 展开为 2 + 3 * 2 + 3 = 11，而非 25 */
```

**规则**：每个参数加括号，整个表达式也加括号 → `((x) * (x))`。

### 陷阱 3：多语句宏

```c
#define SWAP(a, b) { int tmp = a; a = b; b = tmp; }

if (condition)
    SWAP(x, y);   /* 展开后的 ; 导致 if-else 断裂 */
else
    /* ... */
```

**解决方案**：用 `do { ... } while (0)` 包裹。

### 陷阱 4：命名空间污染

宏没有作用域限制，一个 `#define MAX ...` 会影响整个翻译单元中所有出现 `MAX` 的地方。

**建议**：
- 为宏名添加项目前缀：`MY_PROJECT_MAX`
- 使用完毕后 `#undef`
- 尽量用 `static inline` 函数替代

### 陷阱 5：宏 vs `inline` 函数

| 特性 | 宏 | `inline` 函数 |
|------|-----|---------------|
| 类型安全 | 无 | 有 |
| 参数求值 | 可能多次 | 仅一次 |
| 调试支持 | 差（展开后丢失信息） | 好 |
| 作用域 | 全局 | 遵守 C 作用域 |
| 递归 | 不支持 | 支持 |

**最佳实践**：优先使用 `static inline` 函数。仅在需要操作记号（`#`、`##`）或条件编译时使用宏。

---

## 面试高频题

### Q1: `#define` 和 `const` 的区别？

| 对比维度 | `#define` | `const` |
|----------|-----------|---------|
| 处理阶段 | 预处理期 | 编译期 |
| 类型检查 | 无 | 有 |
| 内存分配 | 无（文本替换） | 有（常量变量） |
| 调试可见 | 无（符号不存在） | 有 |
| 作用域 | 从定义到文件末尾或 `#undef` | 遵守 C 作用域规则 |

### Q2: 写一个安全的 `MIN` 宏

```c
/* 标准 C 版本 - 有双重求值问题 */
#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* GCC 扩展版本 - 无双重求值 */
#define MIN(a, b) ({           \
    typeof(a) _a = (a);        \
    typeof(b) _b = (b);        \
    _a < _b ? _a : _b;         \
})
```

### Q3: `#include <file>` 和 `#include "file"` 的区别？

- `<file>`：仅在系统头文件目录中搜索（`/usr/include` 等）
- `"file"`：先在当前文件所在目录搜索，找不到再按 `<file>` 的方式搜索
- 可以通过 `-I` 选项添加搜索路径

### Q4: 解释 `do { ... } while (0)` 在宏中的作用

将多条语句包裹成单一语句，使宏在 `if-else` 等控制流中安全使用。`while(0)` 保证循环体只执行一次，编译器会优化掉循环判断。

### Q5: 什么是 X-macro？应用场景？

X-macro 是一种将数据定义和代码生成分离的宏模式。定义一个宏表（通常用高阶宏 `X` 作为参数），然后通过不同的 `X` 实例化来生成枚举、字符串表、switch-case 等。应用场景包括：错误码定义、状态机、序列化/反序列化。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 预处理器的本质 | 编译前的纯文本替换引擎，不理解 C 语法 |
| 对象式宏 | 常量定义，全大写命名 |
| 函数式宏 | 注意括号、副作用、`do-while(0)` |
| 条件编译 | `#ifdef`/`#if` 实现调试开关、平台适配 |
| 字符串化和记号粘贴 | `#` 和 `##`，两级宏技巧 |
| 可变参数宏 | `__VA_ARGS__`，适合日志系统 |
| X-macro | 数据驱动的代码生成模式 |
| 最佳实践 | 优先用 `inline`/`const`/`enum`，宏用于必要场景 |

> **一句话总结**：预处理器是把双刃剑——它赋予 C 语言强大的元编程能力，但也引入了类型不安全、调试困难等问题。理解其文本替换的本质，才能用好它、不被它所伤。

---

## 练习题

### 练习 1：安全交换宏
编写一个类型通用的 `SWAP(a, b)` 宏，要求：
- 不需要额外传入类型参数
- 在 `if-else` 中安全使用
- 提示：使用 GCC 的 `typeof` 扩展

### 练习 2：编译期数组长度
编写一个 `ARRAY_SIZE(arr)` 宏，计算静态数组的元素个数。要求：
- 当传入指针时能在编译期报错（提示：利用 `sizeof` 对数组和指针的不同行为）

### 练习 3：用 X-macro 实现错误码系统
定义一个 `ERROR_TABLE(X)` 宏，包含至少 5 个错误码。用它同时生成：
- `enum error_code { ... };`
- `const char *error_to_string(enum error_code code);` 函数

### 练习 4：带颜色的日志宏
基于 `variadic_macro.c` 中的 `LOG` 宏，扩展为支持 ANSI 颜色输出的版本：
- `LOG_INFO` 绿色、`LOG_WARN` 黄色、`LOG_ERROR` 红色
- 输出格式：`[级别] 文件:行号 - 消息`

### 练习 5：预处理输出分析
对 `conditional_compile.c` 分别执行以下命令，比较输出差异并解释原因：
```bash
gcc -E conditional_compile.c > no_debug.i
gcc -E -DDEBUG conditional_compile.c > with_debug.i
diff no_debug.i with_debug.i
```
