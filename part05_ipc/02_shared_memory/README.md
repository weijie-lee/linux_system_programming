# 5.2 共享内存（System V / POSIX）

---

## 概述

共享内存是**最快的 IPC 机制**。与管道、消息队列等需要数据在用户空间和内核空间之间拷贝的方式不同，共享内存允许多个进程直接映射同一块物理内存到各自的虚拟地址空间，从而实现零拷贝数据交换。

Linux 提供两套共享内存 API：

- **System V 共享内存**：`shmget()` / `shmat()` / `shmdt()` / `shmctl()`，传统 Unix API
- **POSIX 共享内存**：`shm_open()` / `ftruncate()` / `mmap()` / `shm_unlink()`，现代推荐方式

> **核心权衡**：共享内存速度最快，但需要程序员自行处理**同步**问题（竞态条件）。通常需要配合信号量、互斥锁或原子操作使用。

> **学习目标**：掌握 System V 和 POSIX 两套共享内存 API 的使用，理解共享内存的内核实现原理，认识同步的必要性。

---

## 核心概念

### 1. 共享内存原理

```
Process A                              Process B
┌──────────────────┐                  ┌──────────────────┐
│ Virtual Address   │                  │ Virtual Address   │
│ Space             │                  │ Space             │
│                   │                  │                   │
│  ┌─────────────┐  │                  │  ┌─────────────┐  │
│  │ Shared Mem  │──┼──────┐     ┌─────┼──│ Shared Mem  │  │
│  │ (mapped)    │  │      │     │     │  │ (mapped)    │  │
│  └─────────────┘  │      │     │     │  └─────────────┘  │
│                   │      ▼     ▼     │                   │
└──────────────────┘  ┌──────────┐     └──────────────────┘
                      │ Physical │
                      │ Memory   │
                      │ (same    │
                      │  pages)  │
                      └──────────┘
```

- 两个进程的页表都映射到相同的物理页帧
- 读写操作直接在内存中完成，无需系统调用
- 无内核中转 → **零拷贝**，性能最佳

### 2. System V 共享内存 API

```c
#include <sys/ipc.h>
#include <sys/shm.h>

/* Create or access shared memory segment */
int shmget(key_t key, size_t size, int shmflg);

/* Attach segment to process address space */
void *shmat(int shmid, const void *shmaddr, int shmflg);

/* Detach segment from process address space */
int shmdt(const void *shmaddr);

/* Control operations (query info, mark for removal, etc.) */
int shmctl(int shmid, int cmd, struct shmid_ds *buf);
```

**使用流程**：
1. `ftok()` 或直接指定 key 值
2. `shmget(key, size, IPC_CREAT | 0666)` 创建/获取共享内存
3. `shmat(shmid, NULL, 0)` 映射到本进程地址空间
4. 读写共享内存（需要同步机制）
5. `shmdt(ptr)` 解除映射
6. `shmctl(shmid, IPC_RMID, NULL)` 标记删除（最后一个进程 detach 后真正释放）

### 3. POSIX 共享内存 API

```c
#include <sys/mman.h>
#include <fcntl.h>

/* Create/open shared memory object (appears in /dev/shm/) */
int shm_open(const char *name, int oflag, mode_t mode);

/* Set size of shared memory object */
int ftruncate(int fd, off_t length);

/* Map into process address space */
void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset);

/* Unmap from process address space */
int munmap(void *addr, size_t length);

/* Remove the shared memory object */
int shm_unlink(const char *name);
```

**使用流程**：
1. `shm_open("/my_shm", O_CREAT | O_RDWR, 0666)` 创建共享内存对象
2. `ftruncate(fd, size)` 设置大小
3. `mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)` 映射
4. `close(fd)` — 映射建立后可以关闭 fd
5. 读写共享内存
6. `munmap(ptr, size)` 解除映射
7. `shm_unlink("/my_shm")` 删除共享内存对象

### 4. System V vs POSIX 比较

| 特性 | System V | POSIX |
|------|----------|-------|
| 创建 API | `shmget(key, ...)` | `shm_open(name, ...)` |
| 标识方式 | 整数 key | 字符串名称 `/name` |
| 映射 | `shmat()` | `mmap()` |
| 文件系统可见 | 否（`ipcs -m` 查看） | 是（`/dev/shm/`） |
| 大小调整 | 创建时固定 | 可用 `ftruncate()` 调整 |
| 清理 | `shmctl(IPC_RMID)` | `shm_unlink()` |
| 推荐程度 | 遗留代码 | **现代推荐** |

### 5. 同步需求

共享内存本身不提供任何同步机制。多个进程同时读写会产生竞态条件。常用同步方式：

- **POSIX 信号量**（`sem_init()` / `sem_wait()` / `sem_post()`）— 可放在共享内存中
- **POSIX 互斥锁**（`pthread_mutex_t`）— 需要设置 `PTHREAD_PROCESS_SHARED` 属性
- **文件锁**（`flock()` / `fcntl()`）
- **原子操作**（C11 `<stdatomic.h>`）

---

## 内核视角

### 共享内存的内核实现

- System V 共享内存在内核中由 `shmid_kernel` 结构管理
- 底层使用 `tmpfs`（`shmem` 文件系统）分配页面
- `shmat()` 实际上调用 `do_mmap()` 将这些页面映射到进程地址空间
- POSIX 共享内存在 `/dev/shm` 目录下创建文件（挂载了 `tmpfs`）

### 页面共享机制

```
Process A page table         Physical Memory         Process B page table
┌──────────┐                ┌──────────────┐        ┌──────────┐
│ VA 0x7f..│───────────────→│ PFN 12345    │←───────│ VA 0x7f..│
│          │                │ (shared page)│        │          │
└──────────┘                └──────────────┘        └──────────┘
```

- 两个进程的页表项（PTE）指向相同的物理页帧号（PFN）
- 页面引用计数 > 1，内核知道这是共享页面
- 如果用 `MAP_PRIVATE` 映射，写入时触发 COW（写时复制）

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `sysv_shm.c` | System V 共享内存：创建、附加、写入、分离、子进程读取、清理 |
| `posix_shm.c` | POSIX 共享内存：shm_open、ftruncate、mmap、父子进程通信 |

编译方式：

```bash
make          # build all (links -lrt -lpthread)
./sysv_shm
./posix_shm
make clean    # cleanup
```

---

## 常见陷阱

### 1. 忘记同步

```c
/* WRONG: two processes writing to shared memory without synchronization */
shared->counter++;  /* NOT atomic - race condition! */
```

**解决**：使用信号量、互斥锁或原子操作。

### 2. System V 共享内存泄漏

System V 共享内存在所有进程 detach 后不会自动删除，必须显式调用 `shmctl(shmid, IPC_RMID, NULL)`。如果程序异常退出而未清理，共享内存段会一直存在。

**排查**：用 `ipcs -m` 查看，`ipcrm -m <shmid>` 手动删除。

### 3. POSIX 共享内存名称规则

- 名称必须以 `/` 开头
- 名称中不能包含其他 `/`（即 `/my_shm` 合法，`/dir/shm` 不合法）
- 某些系统对名称长度有限制

### 4. mmap 后忘记 munmap

虽然进程退出时内核会自动清理映射，但长时间运行的程序（如守护进程）如果不断 mmap 而不 munmap，会耗尽虚拟地址空间。

### 5. 共享内存大小对齐

`mmap()` 的映射大小会向上对齐到页面大小（通常 4096 字节）。`ftruncate()` 设置的大小可以是任意值，但实际分配的内存是页面对齐的。

---

## 面试高频题

1. **为什么共享内存是最快的 IPC？** — 数据不需要在用户空间和内核空间之间拷贝。管道/消息队列需要两次拷贝（写端→内核→读端），共享内存是零拷贝。

2. **共享内存如何保证数据一致性？** — 共享内存本身不提供同步机制，需要配合信号量、互斥锁或原子操作来防止竞态条件。

3. **System V 和 POSIX 共享内存的区别？** — 标识方式（key vs 名称）、API 风格、清理方式。POSIX API 更现代、更符合 Unix 文件语义。

4. **共享内存段在所有进程退出后还存在吗？** — System V：如果没有 IPC_RMID，会一直存在。POSIX：如果没有 shm_unlink，也会保留在 /dev/shm。

5. **mmap 的 MAP_SHARED 和 MAP_PRIVATE 有什么区别？** — MAP_SHARED：修改对所有映射进程可见，写入会更新底层文件/对象。MAP_PRIVATE：修改是进程私有的（COW），不影响其他进程。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| 零拷贝 | 共享内存是最快的 IPC，数据无需经过内核 |
| System V | shmget → shmat → 读写 → shmdt → shmctl(IPC_RMID) |
| POSIX | shm_open → ftruncate → mmap → 读写 → munmap → shm_unlink |
| /dev/shm | POSIX 共享内存对象在此目录可见 |
| 同步 | 必须配合信号量/互斥锁/原子操作 |
| 清理 | System V 用 ipcrm，POSIX 用 shm_unlink |

---

## 练习题

1. 使用 POSIX 共享内存和 POSIX 信号量实现一个生产者-消费者模型：一个进程写入数据，另一个进程读取，使用信号量同步。

2. 在 System V 共享内存中放置一个计数器，启动 N 个子进程各自增加计数器 M 次，不使用任何同步。观察最终结果是否等于 N×M，解释原因。然后加上信号量或原子操作，验证结果正确。

3. 编写程序比较管道和共享内存传输大块数据（如 100MB）的速度差异。

4. 使用 `/proc/<pid>/maps` 查看共享内存映射在进程虚拟地址空间中的位置。
