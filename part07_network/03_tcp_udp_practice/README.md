# 7.3 TCP/UDP 编程实战

## TCP vs UDP 对比

| 特性 | TCP | UDP |
|------|-----|-----|
| 连接 | 面向连接（三次握手） | 无连接 |
| 可靠性 | 可靠传输（ACK、重传、排序） | 不可靠（可能丢包、乱序） |
| 数据边界 | 字节流（无边界） | 数据报（有边界） |
| 流量控制 | 滑动窗口 | 无 |
| 拥塞控制 | 有（慢启动、拥塞避免等） | 无 |
| 头部开销 | 20~60 字节 | 8 字节 |
| 传输效率 | 相对较低 | 较高 |
| 适用场景 | 文件传输、HTTP、数据库 | 视频/音频流、DNS、游戏实时数据 |

## TCP 编程要点

### 字节流特性 — 粘包问题

TCP 是字节流协议，没有消息边界。连续两次 `send("Hello")` 和 `send("World")` 可能被
接收方一次 `recv` 读到 `"HelloWorld"`，也可能分多次读取。

```
发送方:  send("Hello")  send("World")
              │              │
  TCP 字节流: [H][e][l][l][o][W][o][r][l][d]
              │
接收方:  recv → "HelloWor"   (第一次)
         recv → "ld"         (第二次)
```

常见解决方案：
1. **固定长度消息**: 每条消息固定 N 字节
2. **分隔符**: 用 `\n` 或 `\r\n` 分隔消息
3. **长度前缀**: 每条消息前 4 字节表示消息体长度（最常用）

```
方案3 (长度前缀):
┌──────────┬──────────────────────┐
│  Length   │       Payload        │
│ (4 bytes) │   (Length bytes)     │
└──────────┴──────────────────────┘
```

### 完整读写辅助函数

由于 `send/recv` 可能不会一次传输所有数据，需要封装完整读写函数：

```c
/* Send all data, retry on partial writes */
ssize_t send_all(int fd, const void *buf, size_t len) {
    const char *p = buf;
    size_t remaining = len;
    while (remaining > 0) {
        ssize_t n = send(fd, p, remaining, 0);
        if (n < 0) return -1;
        p += n;
        remaining -= (size_t)n;
    }
    return (ssize_t)len;
}
```

## UDP 编程要点

### 核心 API

```c
/* 发送数据报（需指定目标地址） */
ssize_t sendto(int sockfd, const void *buf, size_t len, int flags,
               const struct sockaddr *dest_addr, socklen_t addrlen);

/* 接收数据报（获取发送方地址） */
ssize_t recvfrom(int sockfd, void *buf, size_t len, int flags,
                 struct sockaddr *src_addr, socklen_t *addrlen);
```

### UDP 流程

```
        Server                              Client
   ┌──────────────┐                    ┌──────────────┐
   │   socket()   │                    │   socket()   │
   │ (SOCK_DGRAM) │                    │ (SOCK_DGRAM) │
   └──────┬───────┘                    └──────┬───────┘
   ┌──────┴───────┐                           │
   │    bind()    │                           │
   └──────┬───────┘                           │
          │                                   │
          │←── recvfrom() ──── sendto() ─────│
          │                                   │
          │──── sendto() ──── recvfrom() ───→│
          │                                   │
   ┌──────┴───────┐                    ┌──────┴───────┐
   │   close()    │                    │   close()    │
   └──────────────┘                    └──────────────┘
```

- **不需要 listen/accept/connect**
- 服务器 `recvfrom` 获取客户端地址，`sendto` 回复
- 每个 `sendto` 发送完整的数据报（有边界）

### UDP 注意事项

1. **数据报大小限制**: 理论最大 65535-8-20=65507 字节，实际建议 ≤ MTU (1500-28=1472 字节)
2. **无连接**: 一个 UDP socket 可以和多个对端通信
3. **connect() for UDP**: 可以调用 `connect()` 设置默认目的地址，之后用 `send/recv` 代替 `sendto/recvfrom`

## 示例文件

| 文件 | 说明 |
|------|------|
| [tcp_echo_server.c](tcp_echo_server.c) | TCP echo 服务器，循环接受多个客户端（逐个处理） |
| [tcp_echo_client.c](tcp_echo_client.c) | TCP echo 客户端，交互式发送和接收 |
| [udp_server.c](udp_server.c) | UDP echo 服务器，使用 recvfrom/sendto |
| [udp_client.c](udp_client.c) | UDP echo 客户端 |

## 编译与运行

```bash
# 编译
make

# TCP echo
./tcp_echo_server 9000        # 终端 1
./tcp_echo_client 127.0.0.1 9000  # 终端 2

# UDP echo
./udp_server 9001             # 终端 1
./udp_client 127.0.0.1 9001   # 终端 2
```

## 常见问题

1. **"Address already in use"**: 服务器重启时端口处于 TIME_WAIT → 使用 `SO_REUSEADDR`
2. **SIGPIPE**: 向关闭的 TCP 连接写入 → `signal(SIGPIPE, SIG_IGN)` 或使用 `MSG_NOSIGNAL`
3. **UDP 丢包**: 应用层需自行实现确认/重传机制（或接受丢包）
