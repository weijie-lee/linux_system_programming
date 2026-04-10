# 7.8 Reactor 模型（单/多/主从）

## Reactor 模式概述

Reactor（反应堆）模式是一种**事件驱动**的设计模式，用于处理通过一个或多个输入源
同时传递给服务处理程序的服务请求。

核心组件：
- **Reactor**: 事件循环（event loop），监听事件并分发
- **Handler**: 事件处理器（回调函数），处理具体的 I/O 操作
- **Demultiplexer**: I/O 多路复用器（select/poll/epoll）

```
               ┌─────────────────────────┐
               │     Reactor (事件循环)    │
               │  ┌───────────────────┐  │
Events ──────→ │  │  Demultiplexer    │  │
(connect,      │  │  (epoll_wait)     │  │
 read,         │  └────────┬──────────┘  │
 write)        │           │ dispatch    │
               │  ┌────────▼──────────┐  │
               │  │  Event Handlers   │  │
               │  │  accept_handler() │  │
               │  │  read_handler()   │  │
               │  │  write_handler()  │  │
               │  └───────────────────┘  │
               └─────────────────────────┘
```

## 模型 1：单 Reactor 单线程

```
┌──────────────────────────────────────────┐
│              Single Thread               │
│                                          │
│  ┌────────────┐                          │
│  │  Reactor   │                          │
│  │ (epoll)    │──→ accept_handler()      │
│  │            │──→ read_handler()        │
│  │            │──→ write_handler()       │
│  │            │──→ process() (业务逻辑)   │
│  └────────────┘                          │
└──────────────────────────────────────────┘
```

**特点**：
- 所有操作在一个线程：accept、read、decode、compute、encode、write
- 简单，无线程安全问题
- **缺点**：一个 handler 阻塞会导致所有连接停顿

**适用场景**：Redis 6.0 以前的网络模型（业务处理极快）

## 模型 2：单 Reactor 多线程

```
┌──────────────────────────────────┐
│          Main Thread             │
│  ┌────────────┐                  │
│  │  Reactor   │──→ accept()      │
│  │ (epoll)    │──→ read()        │
│  │            │──→ write()       │
│  └─────┬──────┘                  │
│        │ dispatch to worker pool │
└────────┼─────────────────────────┘
         │
    ┌────┴─────┐
    ▼          ▼
┌────────┐ ┌────────┐
│Worker 1│ │Worker 2│ ... (线程池)
│process()│ │process()│     处理业务逻辑
│encode() │ │encode() │
└────────┘ └────────┘
```

**特点**：
- Reactor 线程负责 I/O（accept、read、write）
- 业务逻辑交给线程池处理
- **缺点**：单 Reactor 线程在高连接数时可能成为瓶颈

## 模型 3：主从 Reactor（Netty 模型）

```
┌──────────────────────────┐
│    Main Reactor Thread   │
│  ┌────────────┐          │
│  │Main Reactor│          │
│  │ (epoll)    │──→ accept()
│  └─────┬──────┘          │
│        │ distribute      │
│        │ new connections  │
└────────┼─────────────────┘
         │
    ┌────┼────────┐
    ▼    ▼        ▼
┌──────────┐ ┌──────────┐
│Sub Reactor│ │Sub Reactor│ ... (每个一个线程)
│  (epoll)  │ │  (epoll)  │
│ read()    │ │ read()    │
│ process() │ │ process() │
│ write()   │ │ write()   │
└──────────┘ └──────────┘
```

**特点**：
- **Main Reactor**: 只负责 accept 新连接
- **Sub Reactor**: 各自负责一部分连接的 I/O 和业务处理
- 每个 Sub Reactor 在独立线程中运行自己的 epoll 事件循环
- 连接分配：Round-Robin 或最少连接数

**优势**：
- Main Reactor 不会被 I/O 操作阻塞
- Sub Reactor 并行处理，充分利用多核 CPU
- 这是 **Netty、Nginx、Memcached** 等高性能框架的核心模型

## 三种模型对比

| 特性 | 单 Reactor 单线程 | 单 Reactor 多线程 | 主从 Reactor |
|------|-------------------|-------------------|-------------|
| 线程数 | 1 | 1 + 线程池 | 1 + N |
| accept | Reactor 线程 | Reactor 线程 | Main Reactor |
| I/O 操作 | Reactor 线程 | Reactor 线程 | Sub Reactor |
| 业务处理 | Reactor 线程 | 线程池 | Sub Reactor (或线程池) |
| 复杂度 | 低 | 中 | 高 |
| 性能 | 低 | 中 | 高 |
| 瓶颈 | 单线程 | 单 Reactor | 几乎无 |
| 代表 | Redis (旧) | 一般服务器 | Netty, Nginx |

## 示例文件

| 文件 | 说明 |
|------|------|
| [single_reactor.c](single_reactor.c) | 单 Reactor 单线程：epoll 事件循环 + 回调 |
| [multi_reactor.c](multi_reactor.c) | 主从 Reactor：Main Reactor accept + Sub Reactor I/O |

## 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o single_reactor single_reactor.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o multi_reactor multi_reactor.c

# 测试
./single_reactor 9000    # 终端 1
nc 127.0.0.1 9000        # 终端 2+3+...

./multi_reactor 9000 4   # 4 个 sub-reactor 线程
nc 127.0.0.1 9000
```

## Makefile 说明

multi_reactor 需要链接 pthread，该目录的 Makefile 已设置 `LDFLAGS = -lpthread`。
