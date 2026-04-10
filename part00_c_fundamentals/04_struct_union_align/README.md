# 0.4 结构体、联合体、位域、内存对齐

---

## 概述

在 C 语言系统编程中，结构体（`struct`）是组织复杂数据的核心工具。网络协议头（TCP/IP header）、内核数据结构（`task_struct`、`inode`）、硬件寄存器映射——几乎所有底层编程都离不开结构体。

与高级语言不同，C 要求程序员精确理解数据在内存中的布局。编译器为了满足硬件对齐要求会插入 **填充字节（padding）**，这直接影响：

- `sizeof` 的结果
- 结构体在磁盘/网络上的序列化
- 缓存行（cache line）命中率和性能
- 与硬件寄存器的精确映射

联合体（`union`）允许多种类型共享同一块内存，常用于类型双关（type punning）和变体类型。位域（bitfield）则允许在结构体中以 bit 为粒度定义字段，用于硬件寄存器和协议标志位。

> **学习目标**：掌握 struct/union/bitfield 的内存布局规则，理解对齐与填充机制，能够在系统编程中正确、高效地使用它们。

---

## 核心概念

### 1. 结构体的内存布局

结构体成员在内存中**按声明顺序排列**，但每个成员必须放在满足其对齐要求的地址上。

**对齐规则**：
- 每个类型有**自然对齐（natural alignment）**要求：`char` 为 1，`short` 为 2，`int` 为 4，`double` 为 8（64位系统）
- 成员的起始地址必须是其对齐值的整数倍
- 编译器在成员之间插入 **padding** 来满足对齐
- 结构体整体大小必须是**最大成员对齐值**的整数倍（尾部也可能有 padding）

```c
/* Example: padding analysis */
struct example {
    char  a;    /* offset 0, size 1 */
                /* 3 bytes padding */
    int   b;    /* offset 4, size 4 */
    char  c;    /* offset 8, size 1 */
                /* 7 bytes padding */
    double d;   /* offset 16, size 8 */
};
/* sizeof = 24, not 14 */
```

### 2. 成员排列顺序的影响

仅仅调整成员顺序就能显著改变结构体大小：

```c
/* Bad ordering: 24 bytes */
struct bad {
    char  a;    /* 1 + 7 pad */
    double b;   /* 8 */
    char  c;    /* 1 + 3 pad */
    int   d;    /* 4 */
};

/* Good ordering: 16 bytes */
struct good {
    double b;   /* 8 */
    int    d;   /* 4 */
    char   a;   /* 1 */
    char   c;   /* 1 + 2 pad */
};
```

> **经验法则**：按成员大小从大到小排列，可以最小化 padding。

### 3. 联合体（Union）

联合体所有成员共享同一块内存，大小等于最大成员的大小：

```c
union data {
    int    i;     /* 4 bytes */
    float  f;     /* 4 bytes */
    char   s[8];  /* 8 bytes */
};
/* sizeof(union data) = 8 */
```

联合体的典型用途：
- **类型双关（type punning）**：以不同类型解释同一内存
- **节省空间**：互斥使用的字段共享内存
- **标签联合（tagged union）**：配合枚举实现变体类型
- **字节序检测**：通过 union 同时以 int 和 char 访问内存

### 4. 位域（Bitfield）

位域允许以 bit 为单位定义结构体成员：

```c
struct flags {
    unsigned int read    : 1;  /* 1 bit */
    unsigned int write   : 1;  /* 1 bit */
    unsigned int execute : 1;  /* 1 bit */
    unsigned int         : 5;  /* 5 bits padding */
};
/* sizeof = 4 (one int storage unit) */
```

位域特点：
- 不能取地址（`&field` 非法，因为地址最小粒度是字节）
- 位域分配方向（高位/低位优先）是**实现定义的**
- 跨存储单元的行为也是实现定义的
- 常用于映射硬件寄存器和协议标志

---

## 内核视角

### packed 结构体与网络协议头

内核中网络协议头必须与线上格式完全匹配，不能有任何 padding：

```c
/* From linux/ip.h (simplified) */
struct iphdr {
    __u8    ihl:4,
            version:4;
    __u8    tos;
    __be16  tot_len;
    __be16  id;
    __be16  frag_off;
    __u8    ttl;
    __u8    protocol;
    __sum16 check;
    __be32  saddr;
    __be32  daddr;
} __attribute__((packed));
```

`__attribute__((packed))` 告诉 GCC **不要插入任何 padding**，确保结构体布局与协议规范完全一致。

### DMA 对齐要求

DMA（Direct Memory Access）控制器通常要求缓冲区对齐到特定边界（如 4K 页对齐）：

```c
/* Ensure buffer is page-aligned for DMA */
struct dma_buffer {
    char data[4096];
} __attribute__((aligned(4096)));
```

### 内核中的 offsetof 应用

内核大量使用 `offsetof` 宏，最经典的是 `container_of`：

```c
/* From linux/kernel.h */
#define container_of(ptr, type, member) ({                  \
    const typeof(((type *)0)->member) *__mptr = (ptr);      \
    (type *)((char *)__mptr - offsetof(type, member));      \
})
```

`container_of` 从结构体成员指针反推出结构体首地址，是 Linux 内核链表和设备模型的基础。

---

## API 详解

### struct 定义与使用

```c
/* Basic definition */
struct point {
    int x;
    int y;
};

/* Typedef shorthand */
typedef struct {
    int x, y;
} Point;

/* Designated initializers (C99) */
struct point p = { .x = 10, .y = 20 };

/* Nested struct */
struct rect {
    struct point top_left;
    struct point bottom_right;
};

/* Flexible array member (C99) */
struct packet {
    uint32_t length;
    uint8_t  data[];  /* must be last member */
};
```

### union 定义与使用

```c
union value {
    int    as_int;
    float  as_float;
    char   as_bytes[4];
};

/* Tagged union pattern */
enum type_tag { TYPE_INT, TYPE_FLOAT, TYPE_STRING };

struct variant {
    enum type_tag tag;
    union {
        int    i;
        float  f;
        char  *s;
    } data;
};
```

### bitfield 语法

```c
struct register_bits {
    unsigned int enable   : 1;
    unsigned int mode     : 3;   /* 0-7 */
    unsigned int priority : 4;   /* 0-15 */
    unsigned int          : 8;   /* reserved bits */
    unsigned int status   : 16;
};
```

### GCC 属性

| 属性 | 用途 | 示例 |
|------|------|------|
| `__attribute__((packed))` | 禁止 padding | 网络协议头 |
| `__attribute__((aligned(n)))` | 指定最小对齐 | DMA 缓冲区 |
| `_Alignof(type)` (C11) | 查询类型对齐值 | 调试/验证 |
| `_Alignas(n)` (C11) | 指定变量对齐 | 缓存行对齐 |

### offsetof 宏

```c
#include <stddef.h>

struct example {
    char  a;
    int   b;
    short c;
};

/* offsetof(struct example, b) == 4 */
/* offsetof(struct example, c) == 8 */
```

`offsetof` 在 `<stddef.h>` 中定义，返回成员在结构体中的字节偏移。

### #pragma pack

```c
/* MSVC-compatible, also supported by GCC */
#pragma pack(push, 1)
struct packed_header {
    char  type;
    int   length;
    short flags;
};
#pragma pack(pop)
/* sizeof = 7, no padding */
```

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `struct_basics.c` | 结构体声明、初始化、嵌套、指针访问、函数传参 |
| `union_demo.c` | 联合体共享存储、类型双关、标签联合、字节序检测 |
| `bitfield_demo.c` | 位域定义、标志位、内存节省、硬件寄存器映射 |
| `memory_alignment.c` | 对齐分析、offsetof、packed 效果、_Alignof/_Alignas |

编译方式：

```bash
make          # build all
./struct_basics
./union_demo
./bitfield_demo
./memory_alignment
make clean    # cleanup
```

---

## 常见陷阱

### 1. Padding 导致的意外

```c
struct msg {
    char  type;    /* 1 byte */
    int   value;   /* 4 bytes */
};
/* sizeof = 8, not 5! */

/* WRONG: sending struct directly over network */
send(fd, &msg, sizeof(msg), 0);  /* includes padding bytes! */
```

**解决**：网络传输使用 `packed` 结构体或手动序列化。

### 2. 序列化/反序列化问题

不同编译器、不同平台的 padding 规则可能不同。将结构体直接 `write()` 到文件，在另一台机器上 `read()` 可能得到错误结果。

**解决**：使用明确的序列化格式（protobuf、JSON），或使用 packed 结构体配合固定字节序。

### 3. 位域的可移植性

- 位域在存储单元中的排列顺序（MSB first 还是 LSB first）是**实现定义的**
- 位域能否跨存储单元边界也是实现定义的
- 有符号位域的行为也可能因编译器而异

**解决**：跨平台代码中避免位域，改用掩码（mask）和移位操作。

### 4. 严格别名（Strict Aliasing）违规

```c
/* DANGEROUS: violates strict aliasing rule */
float f = 3.14f;
int *ip = (int *)&f;
printf("%d\n", *ip);  /* undefined behavior */

/* SAFE alternative using union (C99 allows this) */
union { float f; int i; } u;
u.f = 3.14f;
printf("%d\n", u.i);  /* well-defined in C99 */
```

### 5. packed 结构体的对齐陷阱

`packed` 结构体的成员可能**不满足**自然对齐要求。在某些架构（如 ARM、SPARC）上，未对齐访问会触发硬件异常：

```c
struct __attribute__((packed)) bad {
    char  a;
    int   b;  /* offset 1, not aligned to 4! */
};

int *p = &bad.b;  /* DANGEROUS: unaligned pointer */
*p = 42;          /* may crash on ARM */
```

---

## 面试高频题

1. **`sizeof` 陷阱题**：给出一个结构体，要求计算 `sizeof` 值，解释 padding 规则。

2. **如何减小结构体大小？** — 调整成员顺序、使用 packed、使用位域、拆分热/冷数据。

3. **联合体和结构体的区别？** — 结构体所有成员有各自存储空间，联合体所有成员共享同一存储空间。sizeof 计算方式不同。

4. **什么是 `container_of` 宏？它是如何实现的？** — 从成员指针反推结构体首地址，利用 `offsetof`。

5. **packed 结构体有什么风险？** — 未对齐访问在某些架构上会崩溃；取成员地址后传给期望对齐指针的函数可能出错。

6. **如何判断系统字节序？** — 用 union 将 int 和 char 数组重叠，检查低地址存的是高字节还是低字节。

7. **位域为什么不可移植？** — 位的排列顺序、是否跨存储单元、有符号位域的处理都是实现定义的。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| struct 布局 | 成员按声明顺序排列，编译器插入 padding 满足对齐 |
| 对齐规则 | 成员地址必须是其自然对齐值的整数倍 |
| sizeof 结构体 | 包含所有 padding，且总大小是最大成员对齐值的整数倍 |
| 优化大小 | 按成员大小降序排列可最小化 padding |
| union | 所有成员共享同一内存，大小等于最大成员 |
| 位域 | 以 bit 粒度定义字段，不可取地址，可移植性差 |
| packed | 消除 padding，但可能导致未对齐访问 |
| offsetof | 获取成员偏移，是 container_of 的基础 |
| 序列化 | 不要直接传输带 padding 的结构体 |

---

## 练习题

1. 定义一个结构体，包含 `char`、`int`、`double`、`short` 各一个成员。分别以两种不同的成员顺序定义，使其中一个 `sizeof` 最大，另一个 `sizeof` 最小。用 `offsetof` 验证你的分析。

2. 实现一个函数 `void print_bytes(void *ptr, size_t size)`，以十六进制打印内存中每个字节的值。用它来观察不同结构体的 padding 字节内容。

3. 使用 tagged union 实现一个简单的"变体类型"（variant），支持 `int`、`double`、`string` 三种类型，并写一个 `print_variant()` 函数根据 tag 打印不同类型的值。

4. 模拟一个 8 位硬件控制寄存器：bit 0 为使能位，bit 1-2 为模式（0-3），bit 3-7 为保留位。用位域和掩码+移位两种方式分别实现读写操作，并比较两种方式的可读性和可移植性。

5. 在一个 `packed` 结构体中，取一个 `int` 成员的地址并通过该指针进行读写。在 x86 上运行是否正常？查阅资料了解在 ARM 上会发生什么。解释为什么 GCC 会对此发出 `-Waddress-of-packed-member` 警告。
