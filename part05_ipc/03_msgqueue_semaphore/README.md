# 5.3 消息队列、信号量

---

## 概述

消息队列和信号量是两种重要的 IPC 原语：

- **消息队列**：允许进程以**离散消息**为单位交换数据，每条消息可以携带类型标签，接收方可以按类型选择性接收
- **信号量**：用于进程间**同步/互斥**，控制对共享资源的并发访问

Linux 同时支持 System V 和 POSIX 两套 API：

| 机制 | System V API | POSIX API |
|------|-------------|-----------|
| 消息队列 | `msgget/msgsnd/msgrcv/msgctl` | `mq_open/mq_send/mq_receive/mq_unlink` |
| 信号量 | `semget/semop/semctl` | `sem_init/sem_wait/sem_post`（命名/匿名） |

> **学习目标**：掌握 System V 消息队列和信号量的使用，理解 POSIX 信号量（命名和匿名）的区别，能够运用信号量实现生产者-消费者同步。

---

## 核心概念

### 1. System V 消息队列

消息队列是内核维护的消息链表，每条消息包含一个**类型字段**（long 类型，必须 > 0）和一个**数据体**。

```c
#include <sys/msg.h>

/* Create or access a message queue */
int msgget(key_t key, int msgflg);

/* Send a message */
int msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg);

/* Receive a message */
ssize_t msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg);

/* Control operations */
int msgctl(int msqid, int cmd, struct msqid_ds *buf);
```

**消息结构**（用户自定义，但必须以 `long mtype` 开头）：

```c
struct msgbuf {
    long mtype;       /* message type, must be > 0 */
    char mtext[256];  /* message data */
};
```

**msgrcv 的 msgtyp 参数**：
- `msgtyp == 0`：接收队列中第一条消息
- `msgtyp > 0`：接收类型等于 msgtyp 的第一条消息
- `msgtyp < 0`：接收类型 ≤ |msgtyp| 的最小类型消息

### 2. System V 信号量

System V 信号量是一个**信号量集合**（semaphore set），可以包含多个信号量，支持原子地对多个信号量同时操作。

```c
#include <sys/sem.h>

/* Create or access a semaphore set */
int semget(key_t key, int nsems, int semflg);

/* Perform operations on semaphore(s) */
int semop(int semid, struct sembuf *sops, size_t nsops);

/* Control operations */
int semctl(int semid, int semnum, int cmd, ...);
```

**sembuf 结构**：

```c
struct sembuf {
    unsigned short sem_num;  /* semaphore index in the set */
    short          sem_op;   /* operation: +N (V/signal), -N (P/wait), 0 (wait-for-zero) */
    short          sem_flg;  /* IPC_NOWAIT, SEM_UNDO */
};
```

- `sem_op > 0`：**V 操作（signal）**— 信号量值增加 sem_op
- `sem_op < 0`：**P 操作（wait）**— 信号量值减少 |sem_op|，如果会变为负数则阻塞
- `sem_op == 0`：等待信号量值变为 0
- `SEM_UNDO`：进程意外退出时自动撤销操作（防止死锁）

### 3. POSIX 信号量

POSIX 信号量比 System V 信号量更简单易用。分为两种：

**命名信号量**（Named Semaphore）：
- 存在于文件系统中（Linux 上在 `/dev/shm/sem.*`）
- 不同进程通过名称访问同一信号量

```c
#include <semaphore.h>

sem_t *sem_open(const char *name, int oflag, mode_t mode, unsigned int value);
int    sem_wait(sem_t *sem);     /* P operation (decrement, block if 0) */
int    sem_post(sem_t *sem);     /* V operation (increment) */
int    sem_close(sem_t *sem);
int    sem_unlink(const char *name);
```

**匿名信号量**（Unnamed Semaphore）：
- 放在共享内存或全局变量中
- 线程间或进程间（需放在共享内存）使用

```c
int sem_init(sem_t *sem, int pshared, unsigned int value);
int sem_destroy(sem_t *sem);
```

- `pshared = 0`：线程间共享
- `pshared != 0`：进程间共享（信号量必须放在共享内存中）

### 4. 何时使用哪种机制

| 场景 | 推荐 |
|------|------|
| 进程间传递结构化消息 | System V / POSIX 消息队列 |
| 进程间互斥（单一资源） | POSIX 命名信号量 |
| 生产者-消费者（多资源） | POSIX 信号量对 |
| 线程间同步 | POSIX 匿名信号量 或 pthread_mutex |
| 与共享内存配合 | POSIX 匿名信号量（放在共享内存中）|

---

## 内核视角

### 消息队列内核实现

- System V 消息队列在内核中由 `msg_queue` 结构管理
- 消息存储在内核内存中（链表形式）
- 每个消息队列有最大字节数限制（`msgctl` 可查询/修改，默认约 16KB）
- `msgsnd()` / `msgrcv()` 涉及用户空间到内核空间的数据拷贝

### 信号量内核实现

- System V 信号量在内核中由 `sem_array` 结构管理
- `semop()` 是一个原子操作，可以同时修改集合中的多个信号量
- 如果操作会导致阻塞，进程被放入等待队列
- `SEM_UNDO` 通过 `sem_undo` 链表记录操作历史，进程退出时自动撤销

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `sysv_msg.c` | System V 消息队列：发送/接收带类型的消息，按类型过滤 |
| `sysv_sem.c` | System V 信号量：生产者-消费者同步 |
| `posix_sem.c` | POSIX 命名信号量：进程间同步 |

编译方式：

```bash
make          # build all (links -lrt -lpthread)
./sysv_msg
./sysv_sem
./posix_sem
make clean    # cleanup
```

---

## 常见陷阱

### 1. System V 资源泄漏

System V 消息队列和信号量在进程退出后**不会自动删除**。必须显式调用 `msgctl(IPC_RMID)` / `semctl(IPC_RMID)`。

**排查**：`ipcs -q`（消息队列）、`ipcs -s`（信号量）、`ipcrm` 删除。

### 2. 信号量初始值

信号量的初始值决定了语义：
- **互斥锁**：初始值 = 1（一次只允许一个进程进入临界区）
- **计数信号量**：初始值 = N（允许 N 个进程同时访问）
- **同步信号量**：初始值 = 0（等待另一个进程 post）

初始值设错会导致死锁或无同步效果。

### 3. sem_wait 被信号中断

`sem_wait()` 是一个可中断的阻塞调用。如果被信号中断，返回 -1 且 `errno = EINTR`。应使用循环重试：

```c
while (sem_wait(sem) == -1) {
    if (errno == EINTR)
        continue;  /* interrupted by signal, retry */
    die("sem_wait");
}
```

### 4. msgrcv 的 msgsz 参数

`msgsz` 是消息**数据体**的最大长度，不包括 `mtype` 字段。如果实际消息更长且未指定 `MSG_NOERROR`，`msgrcv()` 会返回 -1 并设置 `errno = E2BIG`。

### 5. 忘记 SEM_UNDO

如果使用 System V 信号量而不设置 `SEM_UNDO`，当持有信号量的进程异常退出时，信号量值不会恢复，其他等待进程将永久阻塞。

---

## 面试高频题

1. **消息队列和管道的区别？** — 管道是字节流（无边界），消息队列是离散消息（有边界、有类型）。消息队列支持按类型选择性接收，管道不支持。

2. **什么是 P/V 操作？** — P（proberen，荷兰语"尝试"）= wait/down = 信号量减 1；V（verhogen，"增加"）= signal/up = 信号量加 1。由 Dijkstra 提出。

3. **信号量和互斥锁的区别？** — 互斥锁有"所有权"概念（只有加锁者可以解锁），信号量没有（任何进程都可以 post）。信号量可以实现计数语义，互斥锁不行。

4. **如何用信号量实现生产者-消费者？** — 两个信号量：`empty`（初始值 = 缓冲区大小）和 `full`（初始值 = 0）。生产者 P(empty) → 写入 → V(full)；消费者 P(full) → 读取 → V(empty)。

5. **POSIX 命名信号量和匿名信号量的区别？** — 命名信号量有文件系统名称，不同进程通过名称访问；匿名信号量放在共享内存中，通过指针访问。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| System V 消息队列 | msgget → msgsnd/msgrcv → msgctl(IPC_RMID) |
| 消息类型 | mtype > 0，支持按类型过滤接收 |
| System V 信号量 | 信号量集合，支持原子多操作，SEM_UNDO 防死锁 |
| POSIX 命名信号量 | sem_open/sem_wait/sem_post/sem_unlink |
| POSIX 匿名信号量 | sem_init（pshared 控制进程/线程间）|
| P/V 操作 | P = wait（减）, V = signal（加）|
| 资源清理 | System V 不自动删除，用 ipcs/ipcrm 检查 |

---

## 练习题

1. 使用 System V 消息队列实现一个简单的客户端-服务器通信：客户端发送请求（类型 = 1），服务器处理后发送响应（类型 = 客户端 PID），利用类型过滤实现多客户端互不干扰。

2. 使用 POSIX 命名信号量和共享内存实现一个有界缓冲区（bounded buffer）生产者-消费者模型。缓冲区大小为 N，多个生产者和消费者进程并发运行。

3. 比较不使用信号量和使用信号量时，多进程对共享计数器操作的结果差异。解释竞态条件的原因。

4. 编写程序使用 System V 信号量集合实现"哲学家就餐问题"：5 个哲学家，5 把叉子，避免死锁。
