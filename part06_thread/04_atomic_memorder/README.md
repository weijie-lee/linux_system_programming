# 6.4 原子操作与内存序

## 为什么需要原子操作

即使是简单的 `counter++` 在机器码层面也是三步操作 (load → add → store)，
在多核系统上会遇到两个问题：

1. **CPU 缓存一致性**：每个核有自己的 L1/L2 缓存，写入可能不会立即对其他核可见
2. **指令重排序**：编译器和 CPU 都可能为了优化而重排指令执行顺序

```
Thread A                    Thread B
─────────                   ─────────
data = 42;      ←─ 可能被重排到 flag 之后!
flag = 1;

                            while (flag == 0) ;  ←─ 看到 flag=1
                            print(data);          ←─ 可能看到旧的 data!
```

原子操作和内存序保证提供了解决方案。

## C11 原子类型

```c
#include <stdatomic.h>

atomic_int counter = 0;              /* 原子整数 */
atomic_bool flag = false;            /* 原子布尔 */
_Atomic long big_counter = 0;       /* 通用原子类型 */
```

### 基本操作

```c
/* 原子读 */
int val = atomic_load(&counter);
int val = atomic_load_explicit(&counter, memory_order_relaxed);

/* 原子写 */
atomic_store(&counter, 42);
atomic_store_explicit(&counter, 42, memory_order_relaxed);

/* 原子加减 (返回旧值) */
int old = atomic_fetch_add(&counter, 1);    /* counter++ */
int old = atomic_fetch_sub(&counter, 1);    /* counter-- */

/* 原子位操作 */
atomic_fetch_or(&flags, 0x01);
atomic_fetch_and(&flags, ~0x01);
atomic_fetch_xor(&flags, 0xFF);
```

### Compare-And-Swap (CAS)

CAS 是无锁编程的核心原语：

```c
/* 如果 *obj == *expected，则设置 *obj = desired，返回 true
 * 否则设置 *expected = *obj，返回 false */
_Bool atomic_compare_exchange_strong(&obj, &expected, desired);
_Bool atomic_compare_exchange_weak(&obj, &expected, desired);
```

- **strong**: 不会虚假失败 (spurious failure)
- **weak**: 可能虚假失败，但在循环中使用时可能更高效

```c
/* CAS 循环模式 */
int old_val = atomic_load(&counter);
while (!atomic_compare_exchange_weak(&counter, &old_val, old_val + 1)) {
    /* old_val was updated to current value, try again */
}
```

## 内存序 (Memory Ordering)

### 六种内存序

| 内存序 | 含义 | 开销 |
|--------|------|------|
| `memory_order_relaxed` | 仅保证原子性，不保证顺序 | 最低 |
| `memory_order_consume` | 依赖链排序 (不推荐使用) | 低 |
| `memory_order_acquire` | 后续读写不能重排到此操作之前 | 中 |
| `memory_order_release` | 之前的读写不能重排到此操作之后 | 中 |
| `memory_order_acq_rel` | acquire + release | 中高 |
| `memory_order_seq_cst` | 全局顺序一致 (默认) | 最高 |

### Acquire-Release 语义

最常用的模式，用于生产者-消费者：

```c
/* 生产者 (Thread A) */
data = 42;                                               /* 普通写 */
atomic_store_explicit(&flag, 1, memory_order_release);   /* release 写 */
/* ↑ data=42 保证在 flag=1 之前完成 */

/* 消费者 (Thread B) */
while (atomic_load_explicit(&flag, memory_order_acquire) == 0)  /* acquire 读 */
    ;
/* ↓ 此处保证能看到 data=42 */
printf("data = %d\n", data);  /* 一定输出 42 */
```

### Relaxed 语义

仅用于不需要顺序保证的场景（如统计计数器）：

```c
/* 各线程独立地递增，不关心与其他变量的顺序 */
atomic_fetch_add_explicit(&stats_counter, 1, memory_order_relaxed);
```

### Sequential Consistency (seq_cst)

默认语义，最强但开销最大。所有线程看到完全一致的操作顺序：

```c
/* 所有 atomic 操作默认使用 seq_cst */
atomic_store(&x, 1);    /* 等价于 atomic_store_explicit(&x, 1, memory_order_seq_cst) */
```

## GCC 内置原子操作

### `__atomic_*` (GCC 4.7+, 推荐)

```c
int val;
__atomic_load(&counter, &val, __ATOMIC_SEQ_CST);
__atomic_store(&counter, &val, __ATOMIC_SEQ_CST);
int old = __atomic_fetch_add(&counter, 1, __ATOMIC_SEQ_CST);
_Bool ok = __atomic_compare_exchange_n(&counter, &expected, desired,
                                        0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
```

### `__sync_*` (旧版, GCC 4.1+)

```c
/* 全屏障版本 (legacy) */
int old = __sync_fetch_and_add(&counter, 1);
_Bool ok = __sync_bool_compare_and_swap(&counter, old_val, new_val);
__sync_synchronize();  /* 全屏障 */
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [atomic_demo.c](atomic_demo.c) | 原子操作 vs 非原子操作竞态 |
| [memorder_demo.c](memorder_demo.c) | 内存序: acquire/release vs relaxed |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o atomic_demo atomic_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o memorder_demo memorder_demo.c
```

部分平台可能需要 `-latomic`：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -latomic -o atomic_demo atomic_demo.c
```
