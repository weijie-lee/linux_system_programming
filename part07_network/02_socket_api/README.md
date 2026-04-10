# 7.2 socket API

## Socket 概述

Socket（套接字）是 UNIX "一切皆文件" 哲学在网络编程中的体现。
创建 socket 后得到一个文件描述符，可以像操作文件一样进行 read/write 操作。

```
应用程序
   │
   │  socket API (用户态)
   ▼
┌─────────────────────────────┐
│       Socket 抽象层         │ ← socket fd
├─────────────────────────────┤
│   TCP / UDP (传输层)        │
├─────────────────────────────┤
│   IP (网络层)               │
├─────────────────────────────┤
│   设备驱动 (链路层)         │
└─────────────────────────────┘
```

## Socket 类型

| 类型 | 宏 | 协议 | 特点 |
|------|-----|------|------|
| 流式套接字 | `SOCK_STREAM` | TCP | 面向连接、可靠、有序、字节流 |
| 数据报套接字 | `SOCK_DGRAM` | UDP | 无连接、不可靠、有边界 |
| 原始套接字 | `SOCK_RAW` | IP | 直接访问 IP 层 |

## TCP 客户端/服务器流程

```
        Server                              Client
   ┌──────────────┐                    ┌──────────────┐
   │   socket()   │                    │   socket()   │
   └──────┬───────┘                    └──────┬───────┘
   ┌──────┴───────┐                           │
   │    bind()    │                           │
   └──────┬───────┘                           │
   ┌──────┴───────┐                           │
   │   listen()   │                           │
   └──────┬───────┘                           │
   ┌──────┴───────┐                    ┌──────┴───────┐
   │   accept()   │←── 三次握手 ──────│  connect()   │
   │   (阻塞等待) │                    └──────┬───────┘
   └──────┬───────┘                           │
          │         ┌──────────────┐          │
          │←────────│  recv/read   │←─────────│ send/write
          │         └──────────────┘          │
          │         ┌──────────────┐          │
          │─────────│  send/write  │─────────→│ recv/read
          │         └──────────────┘          │
   ┌──────┴───────┐                    ┌──────┴───────┐
   │   close()    │                    │   close()    │
   └──────────────┘                    └──────────────┘
```

## 核心 API 详解

### socket() — 创建套接字

```c
#include <sys/socket.h>

int socket(int domain, int type, int protocol);
```

- `domain`: 地址族
  - `AF_INET`: IPv4
  - `AF_INET6`: IPv6
  - `AF_UNIX` / `AF_LOCAL`: UNIX 域套接字
- `type`: 套接字类型 (`SOCK_STREAM`, `SOCK_DGRAM`, `SOCK_RAW`)
- `protocol`: 通常为 0（自动选择）
- 返回: socket fd，失败返回 -1

### bind() — 绑定地址和端口

```c
int bind(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
```

- 服务器必须调用 bind 绑定已知地址
- 客户端通常不需要 bind（内核自动分配临时端口）
- 绑定 `INADDR_ANY` (0.0.0.0) 表示接受所有网卡的连接

### listen() — 开始监听

```c
int listen(int sockfd, int backlog);
```

- 将 socket 转换为被动监听 socket
- `backlog`: 全连接队列 (accept queue) 的最大长度
  - Linux 实际取 min(backlog, `/proc/sys/net/core/somaxconn`)
  - 不是并发连接数的限制

### accept() — 接受连接

```c
int accept(int sockfd, struct sockaddr *addr, socklen_t *addrlen);
```

- 从全连接队列中取出一个已完成三次握手的连接
- 返回新的 **已连接 socket fd**（用于和客户端通信）
- 原 **监听 socket** 继续用于接受新连接
- `addr`: 输出参数，客户端地址（可传 NULL）
- 默认阻塞，队列为空时等待

### connect() — 发起连接

```c
int connect(int sockfd, const struct sockaddr *addr, socklen_t addrlen);
```

- 客户端主动发起三次握手
- TCP: 阻塞直到连接建立或超时
- UDP: 仅设置默认目的地址，不实际建立连接

### send() / recv() — 收发数据

```c
ssize_t send(int sockfd, const void *buf, size_t len, int flags);
ssize_t recv(int sockfd, void *buf, size_t len, int flags);
```

- 也可使用通用的 `read()` / `write()` 系统调用
- `flags` 常用值:
  - `0`: 默认行为
  - `MSG_DONTWAIT`: 非阻塞操作
  - `MSG_PEEK`: 查看数据但不移除（recv）
  - `MSG_NOSIGNAL`: 不产生 SIGPIPE（send）

### close() / shutdown() — 关闭连接

```c
int close(int fd);                          /* 关闭 fd，引用计数为 0 时发送 FIN */
int shutdown(int sockfd, int how);          /* 半关闭 */
```

- `shutdown` 的 `how` 参数:
  - `SHUT_RD` (0): 关闭读端
  - `SHUT_WR` (1): 关闭写端，发送 FIN
  - `SHUT_RDWR` (2): 关闭读写

## sockaddr 地址结构

```c
/* 通用地址结构 (16 字节) */
struct sockaddr {
    sa_family_t sa_family;    /* 地址族: AF_INET, AF_INET6, ... */
    char        sa_data[14];  /* 协议地址 */
};

/* IPv4 地址结构 */
struct sockaddr_in {
    sa_family_t    sin_family;  /* AF_INET */
    in_port_t      sin_port;    /* 端口号 (网络字节序) */
    struct in_addr sin_addr;    /* IPv4 地址 */
    unsigned char  sin_zero[8]; /* 填充，与 sockaddr 等长 */
};

struct in_addr {
    in_addr_t s_addr;           /* 32-bit IPv4 地址 (网络字节序) */
};
```

典型初始化：
```c
struct sockaddr_in addr;
memset(&addr, 0, sizeof(addr));
addr.sin_family = AF_INET;
addr.sin_port = htons(8080);
addr.sin_addr.s_addr = htonl(INADDR_ANY);
/* 或: inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr); */
```

## 示例文件

| 文件 | 说明 |
|------|------|
| [tcp_server.c](tcp_server.c) | 基础 TCP 服务器：创建、绑定、监听、接受一个客户端、收发数据 |
| [tcp_client.c](tcp_client.c) | 基础 TCP 客户端：连接服务器、发送数据、接收响应 |

## 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_server tcp_server.c
gcc -std=c11 -Wall -Wextra -O0 -g -o tcp_client tcp_client.c

# 终端 1
./tcp_server 8080

# 终端 2
./tcp_client 127.0.0.1 8080
```

## 注意事项

1. **字节序**：端口和 IP 地址必须使用网络字节序 (`htons`, `htonl`)
2. **SIGPIPE**：向已关闭的连接写入会产生 SIGPIPE 信号，通常需要忽略
3. **部分读写**：`send/recv` 可能不会一次传输所有数据，需要循环处理
4. **地址复用**：服务器重启时可能遇到 "Address already in use"，需设置 `SO_REUSEADDR`
