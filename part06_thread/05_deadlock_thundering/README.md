# 6.5 死锁、惊群、虚假唤醒

## 死锁 (Deadlock)

### 四个必要条件 (Coffman Conditions)

死锁的发生需要**同时**满足以下四个条件：

| 条件 | 含义 | 破坏方法 |
|------|------|----------|
| **互斥** (Mutual Exclusion) | 资源不能共享 | 使用读写锁代替互斥锁 |
| **持有并等待** (Hold and Wait) | 持有一个锁的同时等待另一个 | 一次性获取所有锁 |
| **不可抢占** (No Preemption) | 不能强制释放他人的锁 | 使用 trylock |
| **循环等待** (Circular Wait) | A→B→...→A 形成环 | **锁排序** (最常用) |

### 锁排序 (Lock Ordering)

最常用的死锁预防方法：为所有锁定义一个全局顺序，所有线程按相同顺序获取锁。

```
错误:
  Thread A: lock(mutex1) → lock(mutex2)
  Thread B: lock(mutex2) → lock(mutex1)  ← 循环等待!

正确:
  Thread A: lock(mutex1) → lock(mutex2)
  Thread B: lock(mutex1) → lock(mutex2)  ← 相同顺序，不会死锁
```

### trylock 检测

```c
if (pthread_mutex_trylock(&mutex2) != 0) {
    /* 获取 mutex2 失败，释放 mutex1，避免死锁 */
    pthread_mutex_unlock(&mutex1);
    /* 退避后重试 */
}
```

### 死锁检测工具

- **Valgrind Helgrind**: `valgrind --tool=helgrind ./program`
- **ThreadSanitizer**: `gcc -fsanitize=thread ...`
- **gdb**: 查看线程栈，找出锁等待链

## 惊群效应 (Thundering Herd)

多个线程/进程在同一个条件上等待，当条件满足时全部被唤醒，
但只有一个能成功处理，其余白白被唤醒。

```
                 ┌─── Thread A ──→ 获取锁，处理请求 ✓
Event ──────────┼─── Thread B ──→ 竞争失败，重新等待 ✗
                 ├─── Thread C ──→ 竞争失败，重新等待 ✗
                 └─── Thread D ──→ 竞争失败，重新等待 ✗
```

### 常见场景
- `accept()` 在多个进程上等待
- `pthread_cond_broadcast()` 唤醒所有等待者
- `epoll_wait()` 在多线程上等待

### 解决方案
- 使用 `pthread_cond_signal()` (唤醒一个) 代替 `pthread_cond_broadcast()` (唤醒所有)
- Linux `accept()` 已在内核层面解决惊群
- `epoll` + `EPOLLEXCLUSIVE` (Linux 4.5+)
- `SO_REUSEPORT` (每个线程独立的 accept queue)

## 虚假唤醒 (Spurious Wakeup)

`pthread_cond_wait()` 可能在没有 `signal/broadcast` 的情况下返回。

### 原因
1. **系统信号中断**: 信号处理后可能导致 `futex()` 返回
2. **内核实现**: Linux futex 实现在某些竞态条件下可能提前唤醒
3. **性能优化**: 允许虚假唤醒使内核实现更高效

### 正确模式

```c
/* 错误: 使用 if */
pthread_mutex_lock(&mutex);
if (!condition) {                    /* BUG: 虚假唤醒后条件可能仍不满足! */
    pthread_cond_wait(&cond, &mutex);
}
/* 可能在条件不满足时到达这里 */
pthread_mutex_unlock(&mutex);

/* 正确: 使用 while */
pthread_mutex_lock(&mutex);
while (!condition) {                 /* 虚假唤醒后重新检查条件 */
    pthread_cond_wait(&cond, &mutex);
}
/* 条件一定满足 */
pthread_mutex_unlock(&mutex);
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [deadlock_demo.c](deadlock_demo.c) | 死锁演示 + 锁排序修复 + trylock 检测 |
| [spurious_wakeup.c](spurious_wakeup.c) | 虚假唤醒演示, while vs if 对比 |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o deadlock_demo deadlock_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o spurious_wakeup spurious_wakeup.c
```
