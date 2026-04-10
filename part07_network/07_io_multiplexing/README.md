# 7.7 I/O 多路复用：select → poll → epoll（深入内核实现）

## 为什么需要 I/O 多路复用

单线程处理多个连接的需求：
- **阻塞 I/O**: 一个线程只能等一个 fd → 需要多线程（开销大）
- **非阻塞轮询**: CPU 空转浪费 → 不实用
- **I/O 多路复用**: 一个线程同时监控多个 fd，有事件时才处理 → **高效**

## select

### API

```c
#include <sys/select.h>

int select(int nfds, fd_set *readfds, fd_set *writefds,
           fd_set *exceptfds, struct timeval *timeout);

/* fd_set 操作宏 */
FD_ZERO(fd_set *set);            /* 清空集合 */
FD_SET(int fd, fd_set *set);     /* 添加 fd */
FD_CLR(int fd, fd_set *set);     /* 移除 fd */
FD_ISSET(int fd, fd_set *set);   /* 测试 fd 是否就绪 */
```

### 工作流程

```
1. FD_ZERO + FD_SET 设置关注的 fd 集合
2. select() 阻塞等待
3. 返回后，遍历所有 fd，用 FD_ISSET 检查哪些就绪
4. 处理就绪的 fd
5. 回到步骤 1（因为 select 会修改 fd_set）
```

### 限制

| 问题 | 说明 |
|------|------|
| **fd 数量限制** | `FD_SETSIZE` = 1024（编译时常量，难以修改） |
| **O(n) 扫描** | 每次返回后需遍历所有 fd 检查 FD_ISSET |
| **内存拷贝** | 每次调用需将 fd_set 从用户态拷贝到内核态 |
| **fd_set 被修改** | 每次调用前需重新设置 |

### 内核实现

```
用户态                        内核态
fd_set [0,1,0,1,0,0,1,0...]  ──拷贝→  临时 fd_set
                                        │
                                        ▼
                              遍历所有 fd (0 ~ nfds-1)
                              对每个 fd 调用 file->f_op->poll()
                              检查是否就绪
                                        │
                              无就绪 fd → 加入等待队列, 睡眠
                              有就绪 fd → 标记结果
                                        │
                              结果 fd_set ──拷贝→  用户态
```

## poll

### API

```c
#include <poll.h>

int poll(struct pollfd *fds, nfds_t nfds, int timeout);

struct pollfd {
    int   fd;       /* file descriptor */
    short events;   /* requested events (input) */
    short revents;  /* returned events (output) */
};
```

### 相比 select 的改进

| 特性 | select | poll |
|------|--------|------|
| fd 数量 | FD_SETSIZE (1024) | 无硬限制（受 RLIMIT_NOFILE 限制） |
| 接口 | 位图 (fd_set) | struct pollfd 数组 |
| 事件分离 | 输入输出共用 fd_set | events (输入) vs revents (输出) 分离 |
| 每次调用 | 需重新设置 fd_set | 不需要重新设置 events |

### 仍然存在的问题

- **O(n) 扫描**: 每次调用内核仍需遍历所有 fd
- **内存拷贝**: pollfd 数组每次拷贝到内核态
- 连接数增大时性能线性下降

### 常用事件

| 事件 | 说明 |
|------|------|
| `POLLIN` | 有数据可读 |
| `POLLOUT` | 可以写数据 |
| `POLLERR` | 错误（仅 revents） |
| `POLLHUP` | 对端关闭（仅 revents） |
| `POLLNVAL` | fd 无效（仅 revents） |

## epoll

### API

```c
#include <sys/epoll.h>

/* 创建 epoll 实例，返回 epoll fd */
int epoll_create1(int flags);  /* flags: 0 或 EPOLL_CLOEXEC */

/* 控制：添加/修改/删除监控的 fd */
int epoll_ctl(int epfd, int op, int fd, struct epoll_event *event);
/* op: EPOLL_CTL_ADD, EPOLL_CTL_MOD, EPOLL_CTL_DEL */

/* 等待事件 */
int epoll_wait(int epfd, struct epoll_event *events,
               int maxevents, int timeout);

struct epoll_event {
    uint32_t     events;  /* EPOLLIN, EPOLLOUT, EPOLLET, ... */
    epoll_data_t data;    /* user data */
};

typedef union epoll_data {
    void    *ptr;
    int      fd;
    uint32_t u32;
    uint64_t u64;
} epoll_data_t;
```

### 为什么 epoll 是 O(1)

**内核实现**：

```
epoll 实例 (struct eventpoll)
  │
  ├── 红黑树 (rbr) ─── 存储所有被监控的 fd
  │     ├── fd=3
  │     ├── fd=5
  │     ├── fd=7
  │     └── ...
  │
  └── 就绪链表 (rdllist) ─── 已就绪的 fd
        ├── fd=5 (有数据可读)
        └── fd=7 (可以写入)
```

工作原理：
1. **`epoll_ctl(ADD)`**: 在红黑树中插入 fd，并为该 fd 注册回调函数
2. **数据到达时**: 内核通过回调函数将 fd 加入就绪链表（不需要遍历）
3. **`epoll_wait`**: 检查就绪链表是否为空
   - 非空 → 直接返回就绪 fd 列表
   - 为空 → 睡眠等待，被回调唤醒

```
select/poll:  每次调用遍历所有 fd → O(n)
epoll:        只返回就绪 fd → O(就绪fd数量) ≈ O(1)
```

### LT 模式 vs ET 模式

| 特性 | LT (Level-Triggered) | ET (Edge-Triggered) |
|------|---------------------|---------------------|
| 默认 | ✅ 是 | 需要显式设置 EPOLLET |
| 通知条件 | fd 处于就绪**状态**就通知 | fd **变为**就绪时通知一次 |
| 未读完 | 下次 epoll_wait 仍然通知 | 不会再次通知，直到新数据到来 |
| 编程难度 | 简单 | 复杂（必须一次读完/写完） |
| 性能 | 稍低（可能重复通知） | 稍高（减少通知次数） |
| 要求 | 可用阻塞/非阻塞 fd | **必须使用非阻塞 fd** |

**ET 模式的正确用法**：

```c
/* ET 模式必须循环读取直到 EAGAIN */
while (1) {
    ssize_t n = read(fd, buf, sizeof(buf));
    if (n > 0) {
        /* process data */
    } else if (n < 0) {
        if (errno == EAGAIN) break;  /* all data read, done */
        if (errno == EINTR) continue;
        /* error */
        break;
    } else {
        /* n == 0, peer closed */
        break;
    }
}
```

### EPOLLONESHOT

- 确保一个 fd 在同一时刻只被一个线程处理
- 事件触发一次后自动禁用，需要 `EPOLL_CTL_MOD` 重新启用
- 多线程 epoll 时防止竞争条件

## 三种机制对比

| 特性 | select | poll | epoll |
|------|--------|------|-------|
| 最大 fd 数 | 1024 (FD_SETSIZE) | 无硬限制 | 无硬限制 |
| fd 增删 | 每次重建 | 每次传递数组 | epoll_ctl 增量修改 |
| 内核遍历 | O(n) | O(n) | O(1)（回调机制） |
| 用户遍历 | O(n)（FD_ISSET） | O(n)（检查 revents） | O(就绪数) |
| 内存拷贝 | 每次拷贝 fd_set | 每次拷贝 pollfd[] | mmap 共享 |
| 触发模式 | LT | LT | LT + ET |
| 适用连接数 | < 1024 | 数千 | 数十万+ |
| 可移植性 | POSIX | POSIX | Linux only |

**性能对比**（N=监控的fd数，M=就绪的fd数）：

```
select/poll:  每次调用 O(N)
epoll:        每次调用 O(M)，其中 M << N

当 N=100000, M=100 时:
  select/poll: 扫描 100000 个 fd
  epoll:       只返回 100 个就绪 fd
  性能差距: ~1000 倍
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [select_server.c](select_server.c) | 使用 select 的 TCP echo 服务器 |
| [poll_server.c](poll_server.c) | 使用 poll 的 TCP echo 服务器 |
| [epoll_server.c](epoll_server.c) | 使用 epoll (LT) 的 TCP echo 服务器 |

## 编译与运行

```bash
make

# 启动任一服务器
./select_server 9000
./poll_server 9000
./epoll_server 9000

# 使用 nc 或 tcp_echo_client 测试（可以开多个终端同时连接）
nc 127.0.0.1 9000
```

## 生产环境选择建议

- **Linux 高并发服务器**: 使用 **epoll**（ET 模式 + 非阻塞 fd）
- **跨平台**: 使用 **poll**（或封装层如 libevent/libev）
- **macOS/BSD**: 使用 **kqueue**（类似 epoll 的高性能接口）
- **select**: 仅在 fd 数量很少且需要最大可移植性时使用
