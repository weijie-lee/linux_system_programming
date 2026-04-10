# 7.11 实战：手写高并发 echo 服务器

## 设计目标

综合本章所有知识，实现一个生产质量的高并发 echo 服务器：

- **epoll Edge-Triggered (ET)** 模式
- **非阻塞 I/O** (所有 fd 设置 O_NONBLOCK)
- **per-connection buffer** (每个连接独立的读写缓冲区)
- **优雅关闭** (SIGINT/SIGTERM 信号处理)
- 完整的错误处理

## 架构设计

```
                    ┌──────────────────────────────────┐
     Clients ──────→│        epoll (ET mode)           │
                    │  ┌─────────────────────────────┐ │
                    │  │ Event Loop                   │ │
                    │  │                              │ │
                    │  │  listen_fd ready?             │ │
                    │  │    → accept_all()             │ │
                    │  │    → register new fd (EPOLLIN)│ │
                    │  │                              │ │
                    │  │  client_fd EPOLLIN?           │ │
                    │  │    → read_all() until EAGAIN  │ │
                    │  │    → copy to write buffer     │ │
                    │  │    → enable EPOLLOUT           │ │
                    │  │                              │ │
                    │  │  client_fd EPOLLOUT?          │ │
                    │  │    → write_all() until EAGAIN │ │
                    │  │    → if done, disable EPOLLOUT│ │
                    │  │                              │ │
                    │  │  EPOLLERR | EPOLLHUP?        │ │
                    │  │    → close and cleanup        │ │
                    │  └─────────────────────────────┘ │
                    └──────────────────────────────────┘
```

## 关键设计决策

### 为什么用 ET 模式

| LT 模式 | ET 模式 |
|---------|---------|
| 只要 fd 就绪就通知 | 只在状态变化时通知一次 |
| 可能重复通知 | 减少 epoll_wait 返回次数 |
| 不要求读完所有数据 | **必须一次读完/写完** |
| 编程简单 | 编程复杂但性能更好 |

### per-connection buffer

每个连接维护独立的缓冲区：
```c
struct connection {
    int   fd;
    char  rbuf[BUF_SIZE];   /* read buffer */
    int   rlen;              /* data in read buffer */
    char  wbuf[BUF_SIZE];   /* write buffer */
    int   wlen;              /* data to write */
    int   wpos;              /* current write position */
};
```

原因：
1. ET 模式下可能多次 EAGAIN，需要跨调用保存状态
2. 写操作可能无法一次完成，需要记录写入进度
3. 解耦读写：读完数据后不必立即写出

### 状态机

```
              ┌──────┐
  accept() ──→│ READ │
              └──┬───┘
                 │ data available → echo
                 ▼
              ┌───────┐
              │ WRITE │ (EPOLLOUT enabled)
              └──┬────┘
                 │ all data written
                 ▼
              ┌──────┐
              │ READ │ (EPOLLOUT disabled, EPOLLIN only)
              └──────┘
```

## 性能要点

1. **accept 循环**: ET 模式下必须循环 accept 直到 EAGAIN
2. **read 循环**: 必须循环 read 直到 EAGAIN（否则不会再收到通知）
3. **write 循环**: 循环 write 直到 EAGAIN（注册 EPOLLOUT 等待下次可写）
4. **EPOLLOUT 管理**: 只在有数据待发送时注册 EPOLLOUT，否则会一直触发
5. **MSG_NOSIGNAL**: send 时使用此标志避免 SIGPIPE

## 测试方法

```bash
# 启动服务器
./high_concurrency_echo 9000

# 测试 1: 单客户端
nc 127.0.0.1 9000

# 测试 2: 多客户端并发
for i in $(seq 1 100); do
    echo "hello from client $i" | nc -q1 127.0.0.1 9000 &
done
wait

# 测试 3: 压力测试 (需要安装 wrk 或 ab)
# 或使用自定义脚本打开大量并发连接
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [high_concurrency_echo.c](high_concurrency_echo.c) | 完整的高并发 echo 服务器实现 |

## 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o high_concurrency_echo high_concurrency_echo.c

./high_concurrency_echo 9000
```

## 与其他章节的关系

本节综合了前面所有知识：

| 知识点 | 来源章节 |
|--------|---------|
| TCP 连接管理 | 7.1 TCP/IP 协议栈, 7.2 Socket API |
| 完整的收发数据 | 7.3 TCP/UDP 编程实战 |
| 地址转换 | 7.4 字节序与地址 |
| SO_REUSEADDR, TCP_NODELAY | 7.5 Socket 选项 |
| 非阻塞 I/O, EAGAIN | 7.6 阻塞/非阻塞 |
| epoll ET 模式 | 7.7 I/O 多路复用 |
| 事件回调架构 | 7.8 Reactor 模型 |
