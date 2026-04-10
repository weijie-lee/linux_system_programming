# 7.10 惊群问题与 SO_REUSEPORT

## 惊群问题 (Thundering Herd)

### 什么是惊群

多个进程/线程同时阻塞在同一个 socket 上等待事件（如 `accept`），
当一个新连接到来时，内核唤醒**所有**等待者，但只有一个能成功处理，
其余的被白白唤醒，浪费 CPU。

```
        新连接到来
            │
            ▼
┌─────────────────────────┐
│      Listening Socket    │
└────────┬────┬────┬──────┘
         │    │    │
    唤醒  │    │    │  唤醒
         ▼    ▼    ▼
    Worker Worker Worker    ← 3 个都被唤醒
      1      2      3
      ✓      ✗      ✗      ← 只有 1 个成功 accept
    (成功) (EAGAIN)(EAGAIN)
```

### 惊群出现的场景

| 场景 | 说明 |
|------|------|
| **accept 惊群** | 多进程/线程 accept 同一个 listen_fd |
| **epoll 惊群** | 多进程/线程 epoll_wait 监听同一个 listen_fd |

### Linux 内核的演进

| 版本 | 解决方案 |
|------|---------|
| Linux 2.6+ | **accept 惊群已解决**：内核只唤醒一个等待 accept 的进程 |
| Linux 4.5+ | **EPOLLEXCLUSIVE**：epoll_wait 只唤醒一个等待者 |
| Linux 3.9+ | **SO_REUSEPORT**：每个进程独立 socket，内核负载均衡 |

## EPOLLEXCLUSIVE (Linux 4.5+)

```c
struct epoll_event ev;
ev.events = EPOLLIN | EPOLLEXCLUSIVE;  /* exclusive wakeup */
ev.data.fd = listen_fd;
epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);
```

**效果**：当 listen_fd 就绪时，只唤醒**一个** epoll_wait 等待者（而非全部）。

**限制**：
- 只能用于 `EPOLL_CTL_ADD`，不能用于 `EPOLL_CTL_MOD`
- 不保证严格公平（可能某个 worker 处理更多）

## SO_REUSEPORT (Linux 3.9+)

### 原理

允许多个 socket 绑定同一个 IP:port。内核为每个 socket 维护独立的 accept queue，
新连接根据四元组 hash 分发到某一个 socket。

```
传统模型:
  所有 Worker 共享一个 listen_fd
  ┌──────────────┐
  │  listen_fd   │ ← 一个 accept queue
  └──┬───┬───┬───┘
     │   │   │
  Worker Worker Worker

SO_REUSEPORT:
  每个 Worker 有自己的 listen_fd
  ┌────────┐  ┌────────┐  ┌────────┐
  │ fd_1   │  │ fd_2   │  │ fd_3   │  ← 各自的 accept queue
  └───┬────┘  └───┬────┘  └───┬────┘
      │           │           │
   Worker 1   Worker 2   Worker 3
                  ▲
                  │
       内核根据四元组 hash 分发
       (源IP:源Port → 目的IP:目的Port)
```

### 优势

1. **无惊群**：每个 socket 只有一个进程处理
2. **无锁竞争**：不需要多进程竞争同一个 accept
3. **CPU 亲和性**：Linux 4.6+ 支持 per-CPU 分发，减少跨 CPU 缓存失效
4. **平滑升级**：新进程可以绑定同一端口，旧进程逐步退出（类似 Nginx reload）

### 使用方式

```c
int fd = socket(AF_INET, SOCK_STREAM, 0);

int optval = 1;
setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval));

/* 每个进程都 bind + listen 到同一个地址 */
bind(fd, (struct sockaddr *)&addr, sizeof(addr));
listen(fd, backlog);

/* 各自 accept */
int conn = accept(fd, ...);
```

### 注意事项

1. **所有 socket 都必须设置 SO_REUSEPORT**，否则后续 bind 会失败
2. Linux 4.6+ 支持 **CBPF/eBPF** 自定义分发策略（`SO_ATTACH_REUSEPORT_CBPF`）
3. Worker 退出时，其 accept queue 中未处理的连接可能被 RST
4. hash 分发不保证绝对均匀，但统计上接近均匀

## Nginx 的演进

| 版本 | 方案 |
|------|------|
| 早期 | accept_mutex：互斥锁保证只有一个 worker accept |
| 后来 | EPOLLEXCLUSIVE (Linux 4.5+) |
| 现代 | SO_REUSEPORT (Linux 3.9+, Nginx 1.9.1+) |

```nginx
# nginx.conf
listen 80 reuseport;    # 启用 SO_REUSEPORT
```

## 三种方案对比

| 特性 | accept_mutex | EPOLLEXCLUSIVE | SO_REUSEPORT |
|------|-------------|----------------|--------------|
| 原理 | 用户态互斥锁 | 内核唤醒策略 | 独立 socket |
| 惊群 | 完全避免 | 大幅减少 | 完全避免 |
| 锁竞争 | 有（互斥锁） | 无 | 无 |
| accept queue | 共享 | 共享 | 独立 |
| 负载均衡 | 取决于锁获取 | 不保证均匀 | 内核 hash |
| CPU 亲和 | 无 | 无 | 有 (4.6+) |
| 平滑升级 | 困难 | 困难 | 天然支持 |
| Linux 要求 | 无 | 4.5+ | 3.9+ |

## 示例文件

| 文件 | 说明 |
|------|------|
| [reuseport_demo.c](reuseport_demo.c) | 多进程 SO_REUSEPORT 演示，连接自动分发 |

## 编译与运行

```bash
make

# 启动 4 个 worker 进程
./reuseport_demo 9000 4

# 多个终端同时连接测试
for i in $(seq 1 10); do
    echo "hello $i" | nc 127.0.0.1 9000 &
done
wait
```

观察输出中不同 Worker 处理不同连接的情况。
