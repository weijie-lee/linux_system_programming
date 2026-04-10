# Part 7: 网络编程 (Network Programming)

本部分是 Linux 系统编程的核心模块，系统地介绍从底层协议到高并发服务器架构的完整知识体系。
从 TCP/IP 协议栈原理出发，逐步深入 socket 编程、I/O 模型、I/O 多路复用、Reactor 模式，
最终手写高并发 echo 服务器，贯穿理论与实战。

## 目录

| 章节 | 主题 | 关键内容 |
|------|------|----------|
| [7.1 TCP/IP 协议栈回顾](01_tcpip_review/) | 协议基础理论 | OSI vs TCP/IP 模型, 协议头部, 三次握手/四次挥手, TCP 状态机, Nagle 算法, 滑动窗口 |
| [7.2 socket API](02_socket_api/) | Socket 编程基础 | socket/bind/listen/accept/connect, sockaddr_in, 基础 TCP 客户端/服务器 |
| [7.3 TCP/UDP 编程实战](03_tcp_udp_practice/) | TCP 与 UDP 编程 | TCP echo 服务器, UDP 回射, TCP vs UDP 选型 |
| [7.4 字节序、sockaddr、getaddrinfo](04_byteorder_addr/) | 地址与字节序 | 大小端, htons/htonl, inet_pton/inet_ntop, getaddrinfo 协议无关编程 |
| [7.5 socket 选项](05_socket_options/) | 套接字选项 | SO_REUSEADDR, SO_KEEPALIVE, TCP_NODELAY, SO_LINGER, SO_RCVBUF/SO_SNDBUF |
| [7.6 阻塞/非阻塞、同步/异步](06_blocking_nonblocking/) | I/O 模型 | 5 种 I/O 模型, fcntl O_NONBLOCK, EAGAIN 处理 |
| [7.7 I/O 多路复用](07_io_multiplexing/) | select/poll/epoll | select FD_SETSIZE 限制, poll 改进, epoll ET/LT, 内核实现 (红黑树+就绪链表) |
| [7.8 Reactor 模型](08_reactor/) | 事件驱动架构 | 单 Reactor 单线程, 单 Reactor 多线程, 主从 Reactor (Netty 模型) |
| [7.9 零拷贝](09_zero_copy/) | 高性能数据传输 | sendfile, splice, mmap, DMA, 减少内核/用户态拷贝 |
| [7.10 惊群问题与 SO_REUSEPORT](10_thundering_herd/) | 多进程/多线程 accept | 惊群现象, EPOLLEXCLUSIVE, SO_REUSEPORT 按 CPU 分发 |
| [7.11 实战：高并发 echo 服务器](11_echo_server/) | 综合实战 | epoll ET + 非阻塞 I/O + 连接管理 + 优雅关闭 |

## 编译说明

所有示例代码使用 C11 标准：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o <output> <source.c>
```

部分多线程示例需链接 pthread：

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o <output> <source.c>
```

使用顶层 Makefile 一键编译：

```bash
make          # 编译所有章节
make clean    # 清理所有编译产物
```

## 学习路线

```
7.1 TCP/IP 协议栈回顾 (理论基础)
 │
 ├──→ 7.2 Socket API ──→ 7.3 TCP/UDP 编程实战
 │         │
 │         ├──→ 7.4 字节序与地址转换
 │         │
 │         └──→ 7.5 Socket 选项
 │
 ├──→ 7.6 阻塞/非阻塞 I/O ──→ 7.7 I/O 多路复用 (select/poll/epoll)
 │                                      │
 │                                      └──→ 7.8 Reactor 模型
 │
 ├──→ 7.9 零拷贝 (性能优化)
 │
 ├──→ 7.10 惊群问题 (多进程服务器)
 │
 └──→ 7.11 高并发 echo 服务器 (综合实战，融合 7.1~7.10 知识)
```

建议按照 7.1→7.2→7.3 掌握基础，然后 7.4/7.5 补充细节知识，
再通过 7.6→7.7→7.8 深入 I/O 模型与事件驱动，最后 7.9/7.10/7.11 进入高性能实战。
