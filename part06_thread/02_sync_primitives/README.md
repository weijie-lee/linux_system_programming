# 6.2 mutex、条件变量、读写锁、自旋锁、信号量

## 竞态条件 (Race Condition)

当多个线程并发访问共享数据且至少一个是写操作时，如果没有适当的同步，
结果取决于线程的执行顺序——这就是竞态条件。

```
Thread A:  read counter (0) → add 1 → write counter (1)
Thread B:       read counter (0) → add 1 → write counter (1)  ← 丢失一次递增！
```

## 同步原语对比

| 原语 | 适用场景 | 开销 | 支持跨进程 | 备注 |
|------|----------|------|-----------|------|
| Mutex | 互斥访问临界区 | 中等 (futex) | 可选 | 最常用 |
| Condition Variable | 等待/通知模式 | 中等 | 可选 | 必须配合 mutex |
| Read-Write Lock | 读多写少场景 | 中等 | 否 | 允许并发读 |
| Spinlock | 极短临界区 | CPU 开销高 | 否 | 不让出 CPU |
| Semaphore | 资源计数/限流 | 中等 | named 可跨进程 | 更通用的计数器 |

## Mutex (互斥锁)

### 基本 API

```c
/* 静态初始化 */
pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

/* 动态初始化 */
pthread_mutex_t mutex;
pthread_mutex_init(&mutex, NULL);

pthread_mutex_lock(&mutex);      /* 加锁 (阻塞) */
pthread_mutex_trylock(&mutex);   /* 尝试加锁 (非阻塞, 返回 EBUSY) */
pthread_mutex_timedlock(&mutex, &ts);  /* 限时加锁 */
pthread_mutex_unlock(&mutex);    /* 解锁 */
pthread_mutex_destroy(&mutex);   /* 销毁 */
```

### Mutex 类型

```c
pthread_mutexattr_t attr;
pthread_mutexattr_init(&attr);
pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK); /* 调试用 */
```

| 类型 | 宏 | 行为 |
|------|-----|------|
| 普通 | `PTHREAD_MUTEX_NORMAL` | 重复加锁→死锁 |
| 错误检查 | `PTHREAD_MUTEX_ERRORCHECK` | 重复加锁→返回 EDEADLK |
| 递归 | `PTHREAD_MUTEX_RECURSIVE` | 同一线程可重复加锁 |

## 条件变量 (Condition Variable)

条件变量用于线程间的"等待-通知"模式，必须与 mutex 配合使用。

```c
pthread_cond_t cond = PTHREAD_COND_INITIALIZER;

/* 等待 (自动释放 mutex，被唤醒后重新获取 mutex) */
pthread_cond_wait(&cond, &mutex);

/* 限时等待 */
pthread_cond_timedwait(&cond, &mutex, &abstime);

/* 唤醒一个等待线程 */
pthread_cond_signal(&cond);

/* 唤醒所有等待线程 */
pthread_cond_broadcast(&cond);
```

### 虚假唤醒 (Spurious Wakeup)

`pthread_cond_wait()` 可能在没有 signal/broadcast 时返回。
**必须在 while 循环中检查条件**：

```c
pthread_mutex_lock(&mutex);
while (!condition) {                /* while, NOT if! */
    pthread_cond_wait(&cond, &mutex);
}
/* ... 条件满足，安全操作 ... */
pthread_mutex_unlock(&mutex);
```

## 读写锁 (Read-Write Lock)

允许多个读者并发访问，但写者独占。

```c
pthread_rwlock_t rwlock = PTHREAD_RWLOCK_INITIALIZER;

pthread_rwlock_rdlock(&rwlock);    /* 读锁 (多个读者可并发) */
pthread_rwlock_wrlock(&rwlock);    /* 写锁 (独占) */
pthread_rwlock_unlock(&rwlock);    /* 解锁 */
pthread_rwlock_destroy(&rwlock);
```

适用于读多写少的场景 (如配置缓存、路由表等)。

## 自旋锁 (Spinlock)

忙等待（busy-wait），不让出 CPU：

```c
pthread_spinlock_t spinlock;
pthread_spin_init(&spinlock, PTHREAD_PROCESS_PRIVATE);

pthread_spin_lock(&spinlock);
/* 极短临界区 */
pthread_spin_unlock(&spinlock);

pthread_spin_destroy(&spinlock);
```

**何时使用自旋锁**：
- 临界区非常短（几十个时钟周期）
- 多核 CPU（单核上自旋没有意义）
- 不能睡眠的上下文（如内核中断处理）

**何时避免**：
- 临界区较长
- 单核系统
- 持有锁期间可能 sleep/IO

## POSIX 信号量 (Semaphore)

```c
#include <semaphore.h>

sem_t sem;
sem_init(&sem, 0, initial_value);  /* 0=线程间, 非0=进程间 */
sem_wait(&sem);                     /* P 操作: value--, 如果 <0 则阻塞 */
sem_trywait(&sem);                  /* 非阻塞 */
sem_post(&sem);                     /* V 操作: value++ */
sem_getvalue(&sem, &val);           /* 获取当前值 */
sem_destroy(&sem);
```

信号量初始值为 1 时等效于 mutex，初始值为 N 时可用于限流。

## 示例文件

| 文件 | 说明 |
|------|------|
| [mutex_demo.c](mutex_demo.c) | 竞态条件演示 + mutex 修复 |
| [cond_var_demo.c](cond_var_demo.c) | 生产者-消费者 (有界缓冲区) |
| [rwlock_demo.c](rwlock_demo.c) | 多读者单写者并发访问 |
| [spinlock_demo.c](spinlock_demo.c) | 自旋锁 vs mutex 短临界区对比 |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o mutex_demo mutex_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o cond_var_demo cond_var_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o rwlock_demo rwlock_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o spinlock_demo spinlock_demo.c
```
