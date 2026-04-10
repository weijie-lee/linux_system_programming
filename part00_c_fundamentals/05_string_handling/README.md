# 0.5 字符串处理与陷阱

---

## 概述

C 语言中没有原生的"字符串类型"。字符串只是**以 `'\0'`（空字符）结尾的 `char` 数组**。这个看似简单的设计决策是大量安全漏洞和 bug 的根源：

- **缓冲区溢出（buffer overflow）**：最经典的安全漏洞类别，从 Morris 蠕虫（1988）到 Heartbleed（2014）
- **Off-by-one 错误**：忘记为 `'\0'` 留空间
- **悬垂指针**：返回局部字符串的地址
- **格式化字符串漏洞**：`printf(user_input)` 可被利用读写内存

在系统编程中，字符串操作无处不在：文件路径、环境变量、配置文件解析、网络协议、日志输出。掌握安全的字符串处理是每个系统程序员的必修课。

> **学习目标**：理解 C 字符串的内存布局，熟练使用标准库字符串函数及其安全替代方案，识别和避免常见的字符串陷阱。

---

## 核心概念

### 1. 字符串的存储

```c
/* String literal: stored in read-only data section (.rodata) */
const char *s1 = "hello";  /* s1 points to read-only memory */

/* String in stack array: mutable copy */
char s2[] = "hello";  /* compiler creates char[6] on stack, copies "hello\0" */

/* String in heap: mutable, manually managed */
char *s3 = strdup("hello");  /* malloc + strcpy */
free(s3);                    /* must free when done */
```

关键区别：

| 方式 | 存储位置 | 可修改 | 生命周期 |
|------|----------|--------|----------|
| `const char *p = "str"` | .rodata | ❌ 修改导致段错误 | 程序整个生命周期 |
| `char arr[] = "str"` | 栈 | ✅ | 函数返回即失效 |
| `strdup("str")` | 堆 | ✅ | 直到 `free()` |

### 2. 空字符 '\0' 的重要性

```c
char buf[10] = { 'H', 'i' };  /* remaining bytes are zero-filled */
printf("%s\n", buf);            /* prints "Hi" because buf[2] == '\0' */

char bad[2] = { 'H', 'i' };   /* NO null terminator */
printf("%s\n", bad);           /* UNDEFINED BEHAVIOR: reads past buffer */
```

`strlen()` 从起始地址向前扫描直到遇到 `'\0'`，如果没有 `'\0'`，它会一直读下去。

### 3. 常见字符串函数及其安全性

| 函数 | 功能 | 安全性 | 安全替代 |
|------|------|--------|----------|
| `strlen` | 计算长度 | ⚠️ 无边界检查 | `strnlen` |
| `strcpy` | 复制 | ❌ 不检查目标大小 | `strncpy`/`snprintf` |
| `strncpy` | 限长复制 | ⚠️ 可能不以 `\0` 结尾 | `snprintf` |
| `strcat` | 拼接 | ❌ 不检查目标大小 | `strncat`/`snprintf` |
| `sprintf` | 格式化 | ❌ 不检查目标大小 | `snprintf` |
| `gets` | 读取行 | ❌ 已从 C11 删除 | `fgets` |
| `strtok` | 分割 | ⚠️ 修改源字符串，不可重入 | `strtok_r` |
| `strstr` | 查找子串 | ✅ 安全 | — |
| `strcmp` | 比较 | ✅ 安全 | `strncmp`（部分比较） |

### 4. 缓冲区溢出的原理

```c
char buf[8];
strcpy(buf, "This is a very long string");
/*
 * Memory layout on stack:
 * [buf: 8 bytes][saved_ebp][return_addr][...]
 *
 * "This is a very long string" is 26 chars + '\0' = 27 bytes
 * strcpy writes 27 bytes into 8-byte buffer:
 *   - Overwrites saved frame pointer
 *   - Overwrites return address
 *   - Attacker can redirect execution!
 */
```

---

## API 详解

### strlen - 计算字符串长度

```c
#include <string.h>
size_t strlen(const char *s);

/* Does NOT include the '\0' terminator */
strlen("hello") == 5

/* DANGER: if s is not null-terminated, reads out of bounds */
```

### strcpy / strncpy - 复制字符串

```c
/* UNSAFE: no bounds checking */
char *strcpy(char *dest, const char *src);

/* SAFER but tricky: may NOT null-terminate! */
char *strncpy(char *dest, const char *src, size_t n);

/* strncpy gotcha: */
char buf[5];
strncpy(buf, "hello", 5);  /* buf = {'h','e','l','l','o'} -- NO '\0'! */
/* Fix: always manually terminate */
strncpy(buf, "hello", sizeof(buf) - 1);
buf[sizeof(buf) - 1] = '\0';
```

### strcat / strncat - 拼接字符串

```c
/* UNSAFE: no bounds checking */
char *strcat(char *dest, const char *src);

/* SAFER: appends at most n characters + '\0' */
char *strncat(char *dest, const char *src, size_t n);

/* strncat's n is the max chars to append, NOT the buffer size */
char buf[16] = "Hello";
strncat(buf, " World", sizeof(buf) - strlen(buf) - 1);
```

### strcmp / strncmp - 比较字符串

```c
int strcmp(const char *s1, const char *s2);
int strncmp(const char *s1, const char *s2, size_t n);

/* Returns:
 *   < 0 if s1 < s2
 *   = 0 if s1 == s2
 *   > 0 if s1 > s2
 */

/* WARNING: Never compare strings with == */
if (str == "hello")  /* compares ADDRESSES, not content! */
if (strcmp(str, "hello") == 0)  /* correct */
```

### strstr - 查找子串

```c
char *strstr(const char *haystack, const char *needle);

/* Returns pointer to first occurrence, or NULL */
char *pos = strstr("hello world", "world");  /* points to "world" */
```

### strtok / strtok_r - 分割字符串

```c
char *strtok(char *str, const char *delim);
char *strtok_r(char *str, const char *delim, char **saveptr);  /* reentrant */

/* WARNING: strtok modifies the source string (replaces delimiters with '\0') */
/* WARNING: strtok uses static internal state - NOT thread-safe */
```

### snprintf - 安全的格式化输出

```c
int snprintf(char *str, size_t size, const char *format, ...);

/* ALWAYS writes at most size-1 characters + '\0' */
/* Returns: number of characters that WOULD have been written (excluding '\0') */
/* If return >= size, output was truncated */

char buf[16];
int n = snprintf(buf, sizeof(buf), "Value: %d", 12345);
if (n >= (int)sizeof(buf)) {
    /* truncated! */
}
```

### strdup - 复制到新分配的内存

```c
char *strdup(const char *s);  /* POSIX, not strictly C standard */

/* Equivalent to: */
/* char *dup = malloc(strlen(s) + 1); */
/* strcpy(dup, s); */

/* REMEMBER: must free() the returned pointer */
char *copy = strdup("hello");
/* ... use copy ... */
free(copy);
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `string_basics.c` | 字符串声明、初始化、长度、复制、拼接、比较、查找 |
| `string_pitfalls.c` | 常见字符串 bug 演示：溢出、截断、修改字面量、格式化漏洞 |
| `safe_string_ops.c` | 安全替代方案：snprintf、strncat、strdup、安全字符串构建器 |

编译方式：

```bash
make          # build all
./string_basics
./string_pitfalls
./safe_string_ops
make clean    # cleanup
```

---

## 常见陷阱

### 1. 缓冲区溢出（Buffer Overflow）

```c
char name[8];
strcpy(name, "Alexander");  /* writes 10 bytes into 8-byte buffer */
/* Stack corruption, potential code execution vulnerability */
```

**解决**：使用 `snprintf(name, sizeof(name), "%s", input)` 或 `strncpy` + 手动终止。

### 2. strncpy 不保证空终止

```c
char buf[5];
strncpy(buf, "hello", 5);   /* buf = "hello" with NO '\0' */
printf("%s\n", buf);         /* reads past buffer - undefined behavior */

/* MUST manually terminate: */
strncpy(buf, "hello", sizeof(buf) - 1);
buf[sizeof(buf) - 1] = '\0';
```

这是 strncpy 最臭名昭著的陷阱。当 `src` 长度 >= `n` 时，不会写入 `'\0'`。

### 3. strtok 修改源字符串

```c
char path[] = "/usr/local/bin";
char *token = strtok(path, "/");
while (token) {
    printf("%s\n", token);
    token = strtok(NULL, "/");
}
/* path is now "/usr\0local\0bin" - the original string is destroyed */
```

**解决**：先用 `strdup()` 复制一份再分割。

### 4. 修改字符串字面量（Segfault）

```c
char *s = "hello";  /* points to read-only memory */
s[0] = 'H';         /* SEGFAULT on most systems! */

/* Fix: use array instead of pointer */
char s[] = "hello";  /* creates mutable copy on stack */
s[0] = 'H';          /* OK */
```

### 5. 格式化字符串漏洞

```c
char *user_input = "%x %x %x %x";

/* DANGEROUS: user controls format string */
printf(user_input);        /* reads values from stack! */

/* SAFE: always use a fixed format string */
printf("%s", user_input);  /* treats input as data, not format */
```

攻击者可利用 `%n` 格式说明符向内存中写入数据。

### 6. 返回局部字符串的地址

```c
char *bad_function(void) {
    char buf[64];
    snprintf(buf, sizeof(buf), "hello");
    return buf;  /* DANGLING POINTER: buf is gone after return */
}

/* Fix: return strdup() or accept caller-provided buffer */
char *good_function(void) {
    return strdup("hello");  /* caller must free() */
}
```

### 7. Off-by-one：忘记为 '\0' 分配空间

```c
char *copy = malloc(strlen(src));       /* WRONG: need +1 for '\0' */
char *copy = malloc(strlen(src) + 1);   /* CORRECT */
```

---

## 面试高频题

1. **`strlen` 和 `sizeof` 的区别？**
   - `strlen` 运行时计算到 `'\0'` 的距离，不含 `'\0'`
   - `sizeof` 编译时确定，对数组返回总字节数（含 `'\0'`），对指针返回指针大小

2. **`char *s = "hello"` 和 `char s[] = "hello"` 的区别？**
   - 前者 s 是指针，指向只读内存中的字符串字面量
   - 后者 s 是数组，在栈上创建可修改的副本

3. **如何安全地拼接两个字符串？**
   - 使用 `snprintf(buf, size, "%s%s", s1, s2)` 或计算总长后 `malloc` + `memcpy`

4. **`strncpy` 的陷阱是什么？**
   - 当源字符串长度 >= n 时不写入 `'\0'`
   - 当源字符串短于 n 时用 `'\0'` 填充剩余空间（浪费时间）

5. **为什么 `gets()` 被从 C11 标准中删除了？**
   - 无法限制输入长度，必定导致缓冲区溢出风险。用 `fgets()` 替代。

6. **什么是格式化字符串漏洞？如何防御？**
   - 用户输入直接作为 `printf` 的格式字符串，可读写内存。始终使用固定格式字符串。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| C 字符串本质 | 以 `'\0'` 结尾的 `char` 数组，没有长度信息 |
| 字符串字面量 | 存储在只读数据段，不可修改 |
| 栈上字符串 | `char s[] = "..."` 创建可修改副本 |
| 堆上字符串 | `strdup()` / `malloc()` + `strcpy()`，需手动 `free()` |
| 安全复制 | 优先使用 `snprintf`，避免 `strcpy` |
| 安全拼接 | `snprintf` 或 `strncat` + 正确计算剩余空间 |
| strncpy 陷阱 | 可能不写入 `'\0'`，必须手动终止 |
| strtok 陷阱 | 修改源字符串，不可重入 |
| 格式化安全 | 永远不要 `printf(user_input)`，用 `printf("%s", user_input)` |
| 缓冲区溢出 | 系统编程最常见的安全漏洞来源 |

---

## 练习题

1. 实现函数 `size_t my_strlen(const char *s)`，不使用标准库函数，计算字符串长度。然后用指针算术实现另一个版本 `my_strlen_v2`，比较两种实现方式。

2. 实现函数 `char *my_strcat(char *dest, size_t dest_size, const char *src)`，它将 `src` 拼接到 `dest` 后面，但保证不会超出 `dest_size` 字节（含 `'\0'`），并始终以 `'\0'` 结尾。返回 `dest`。

3. 编写程序，使用 `strtok_r`（可重入版本）将一个 CSV 行 `"Alice,30,1.65,Engineer"` 按逗号分割，并打印每个字段。同时演示为什么不能在嵌套循环中使用 `strtok`（但可以用 `strtok_r`）。

4. 编写一个函数 `int safe_concat(char *buf, size_t buf_size, const char **strings, size_t count)`，将 `count` 个字符串拼接到 `buf` 中，用空格分隔。如果 `buf` 空间不足则截断（但保证以 `'\0'` 结尾）。返回 0 表示完整拼接，-1 表示被截断。

5. 分析以下代码的所有 bug，并给出修复方案：
   ```c
   char *read_name(void) {
       char buf[32];
       printf("Enter name: ");
       gets(buf);
       char *result = malloc(strlen(buf));
       strcpy(result, buf);
       return result;
   }
   ```
