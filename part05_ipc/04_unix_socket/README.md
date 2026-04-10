# 5.4 Unix 域套接字

---

## 概述

Unix 域套接字（Unix Domain Socket）是一种在**同一主机**上进程间通信的高效机制。虽然和网络 socket 使用相同的 API（socket/bind/listen/accept/connect），但它不经过网络协议栈，性能远优于 TCP loopback。

Unix 域套接字的独特优势：

- **全双工通信**（不像管道的半双工）
- **同时支持字节流（SOCK_STREAM）和数据报（SOCK_DGRAM）**
- **文件描述符传递**（SCM_RIGHTS）— 其他 IPC 机制无法做到
- **性能**：比 TCP loopback 快约 2 倍（无 TCP/IP 协议开销）
- **凭据传递**（SCM_CREDENTIALS）— 可以验证对端进程的 PID/UID/GID

> **学习目标**：掌握 Unix 域套接字的创建和使用，理解 SOCK_STREAM 和 SOCK_DGRAM 的区别，了解文件描述符传递机制。

---

## 核心概念

### 1. Unix 域套接字 vs 网络套接字

| 特性 | Unix 域套接字 | 网络套接字 (TCP/UDP) |
|------|-------------|---------------------|
| 地址族 | `AF_UNIX` (= `AF_LOCAL`) | `AF_INET` / `AF_INET6` |
| 地址格式 | 文件系统路径 | IP + Port |
| 通信范围 | 同一主机 | 跨主机 |
| 协议栈 | 无（直接内核缓冲区） | TCP/IP |
| 性能 | 更快 | 较慢 |
| fd 传递 | 支持 | 不支持 |

### 2. 地址结构

```c
#include <sys/un.h>

struct sockaddr_un {
    sa_family_t sun_family;    /* AF_UNIX */
    char        sun_path[108]; /* socket file path */
};
```

- `sun_path` 是 socket 文件的路径（如 `/tmp/my_socket`）
- 路径长度限制通常为 108 字节
- 也支持**抽象命名空间**（Linux 特有）：`sun_path[0] = '\0'`，不在文件系统中创建文件

### 3. SOCK_STREAM（字节流）

- 面向连接、可靠、有序的字节流（类似 TCP）
- 服务端：`socket → bind → listen → accept`
- 客户端：`socket → connect`
- 传输数据使用 `read()` / `write()` 或 `send()` / `recv()`

### 4. SOCK_DGRAM（数据报）

- 无连接、不可靠（但 Unix 域中实际上保证可靠送达）
- 保持消息边界（每次 `sendto()` 发送的数据作为一个完整消息被 `recvfrom()` 接收）
- 发送端也需要 `bind()` 以便接收端知道回复地址

### 5. socketpair()

```c
int socketpair(int domain, int type, int protocol, int sv[2]);
```

- 创建一对已连接的 Unix 域套接字（全双工管道）
- 常用于父子进程间通信（替代两个管道）
- `sv[0]` 和 `sv[1]` 可以互相读写

### 6. 文件描述符传递（SCM_RIGHTS）

Unix 域套接字最强大的功能之一：通过 `sendmsg()` / `recvmsg()` 传递文件描述符。

```c
/* Use sendmsg() with cmsg containing SCM_RIGHTS */
struct msghdr msg;
struct cmsghdr *cmsg;
char cmsgbuf[CMSG_SPACE(sizeof(int))];

/* Set up ancillary data to carry the fd */
msg.msg_control = cmsgbuf;
msg.msg_controllen = sizeof(cmsgbuf);

cmsg = CMSG_FIRSTHDR(&msg);
cmsg->cmsg_level = SOL_SOCKET;
cmsg->cmsg_type = SCM_RIGHTS;
cmsg->cmsg_len = CMSG_LEN(sizeof(int));
memcpy(CMSG_DATA(cmsg), &fd_to_send, sizeof(int));
```

**原理**：内核在发送端查找 fd 对应的 `struct file`，在接收端分配一个新 fd 指向同一个 `struct file`。两个 fd 编号不同，但指向同一个打开文件。

---

## 内核视角

### Unix 域套接字的内核实现

```
Process A                              Process B
┌──────────┐                          ┌──────────┐
│  write() │                          │  read()  │
│    ↓     │                          │    ↑     │
│  socket  │──→ kernel sk_buff ──→    │  socket  │
│  (AF_UNIX)│    (no TCP/IP!)        │  (AF_UNIX)│
└──────────┘                          └──────────┘
```

- Unix 域套接字在内核中由 `unix_sock` 结构管理
- 数据传输使用 `sk_buff`（socket buffer），但**不经过任何网络协议处理**
- SOCK_STREAM 的数据通过 `unix_stream_sendmsg()` / `unix_stream_recvmsg()` 直接在两个 socket 的缓冲区之间传递
- 文件描述符传递通过 `scm_send()` / `scm_recv()` 在内核中完成

### 性能优势

与 TCP loopback（127.0.0.1）相比：
- 无 TCP 三次握手/四次挥手
- 无 TCP 序列号/确认号/窗口管理
- 无 IP 路由查表
- 无校验和计算
- 数据从发送缓冲区直接移动到接收缓冲区

---

## 代码实战

本节包含以下示例代码：

| 文件 | 内容 |
|------|------|
| `unix_stream_server.c` | Unix 域流式服务器：创建 socket 文件、bind、listen、accept、echo |
| `unix_stream_client.c` | Unix 域流式客户端：connect、发送数据、接收 echo 回复 |

编译与运行方式：

```bash
make                    # build all
./unix_stream_server &  # run server in background
./unix_stream_client    # run client
kill %1                 # stop server
make clean              # cleanup
```

---

## 常见陷阱

### 1. Socket 文件未删除

`bind()` 创建的 socket 文件在服务端退出后**不会自动删除**。再次运行会得到 `EADDRINUSE` 错误。

**解决**：启动前 `unlink()` 旧文件，或在退出处理中清理。

### 2. sun_path 长度限制

`sockaddr_un.sun_path` 通常限制为 108 字节（含终止符）。路径过长会导致 `bind()` 失败。

**解决**：使用较短的路径，或使用 Linux 抽象命名空间（`sun_path[0] = '\0'`）。

### 3. 权限问题

socket 文件的权限受 `umask` 影响。如果客户端无权访问 socket 文件，`connect()` 会返回 `EACCES`。

**解决**：在 `bind()` 后调用 `chmod()`，或在程序开始时设置合适的 `umask()`。

### 4. SOCK_DGRAM 发送端未 bind

如果 SOCK_DGRAM 的发送端没有 `bind()` 到一个地址，接收端无法知道回复地址（`recvfrom()` 返回的地址为空）。

### 5. fd 传递时发送端已关闭 fd

传递的文件描述符在内核中会增加引用计数。即使发送端在传递后关闭了 fd，接收端仍然可以使用收到的 fd。但如果在 `sendmsg()` 之前就关闭了 fd，传递会失败。

---

## 面试高频题

1. **Unix 域套接字和网络套接字有什么区别？** — 地址族不同（AF_UNIX vs AF_INET），Unix 域不经过网络协议栈，性能更好，支持 fd 传递。

2. **Unix 域套接字比 TCP loopback 快多少？为什么？** — 通常快约 2 倍。因为省去了 TCP/IP 协议栈的所有处理（握手、序列号、校验和、路由等）。

3. **什么是 SCM_RIGHTS？有什么用？** — 通过 Unix 域套接字传递文件描述符的机制。用于进程间共享打开的文件、socket、设备等。常见于特权进程打开文件后传递 fd 给非特权进程。

4. **socketpair() 和 pipe() 的区别？** — socketpair 创建的是全双工通道，pipe 创建的是半双工。socketpair 支持 SOCK_DGRAM（保持消息边界），pipe 不支持。

5. **Nginx/HAProxy 等如何使用 Unix 域套接字？** — 反向代理与后端服务在同一主机时，使用 Unix 域套接字代替 TCP 连接，减少协议开销提升性能。

---

## 小节总结

| 要点 | 说明 |
|------|------|
| AF_UNIX | 同一主机 IPC，不经过网络协议栈 |
| SOCK_STREAM | 面向连接的可靠字节流 |
| SOCK_DGRAM | 数据报，保持消息边界，Unix 域中可靠 |
| socketpair | 创建一对已连接的全双工套接字 |
| SCM_RIGHTS | 通过辅助数据传递文件描述符 |
| Socket 文件 | bind 创建，退出后需手动 unlink |
| 抽象命名空间 | sun_path[0]='\0'，不创建文件系统文件 |

---

## 练习题

1. 修改 echo 服务器，使其支持多个客户端同时连接（使用 `fork()` 或 `select()/poll()/epoll`）。

2. 实现基于 SOCK_DGRAM 的 Unix 域通信：一个服务器和多个客户端，服务器接收消息并回复。注意客户端也需要 `bind()`。

3. 实现文件描述符传递：进程 A 打开一个文件，通过 Unix 域套接字将 fd 传递给进程 B，进程 B 使用该 fd 读取文件内容。

4. 使用 `socketpair()` 实现父子进程间的双向通信，替代"两个管道"的方案。比较代码复杂度。

5. 编写一个基准测试：比较 Unix 域套接字和 TCP loopback 传输相同数据量的延迟和吞吐量差异。
