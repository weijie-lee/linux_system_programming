# 7.5 socket 选项

## 概述

Socket 选项用于控制 socket 的行为特性。通过 `setsockopt` 和 `getsockopt` 设置和查询。

```c
#include <sys/socket.h>

int getsockopt(int sockfd, int level, int optname,
               void *optval, socklen_t *optlen);

int setsockopt(int sockfd, int level, int optname,
               const void *optval, socklen_t optlen);
```

- `level`: 选项所在的协议层
  - `SOL_SOCKET`: 通用 socket 选项
  - `IPPROTO_TCP`: TCP 选项
  - `IPPROTO_IP`: IP 选项

## 核心选项详解

### SO_REUSEADDR — 地址重用

```c
int optval = 1;
setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
```

**作用**：
1. 允许绑定处于 `TIME_WAIT` 状态的地址+端口
2. 允许绑定 `0.0.0.0:port` 时，其他 socket 已绑定 `192.168.1.1:port`

**使用场景**：服务器重启时避免 "Address already in use" 错误。**几乎所有服务器程序都应设置此选项**。

```
服务器退出后:
  端口 8080 处于 TIME_WAIT (持续 60s)
  
没有 SO_REUSEADDR:
  bind() → "Address already in use" → 需等待 60s

有 SO_REUSEADDR:
  bind() → 成功！可以立即重启
```

### SO_REUSEPORT — 端口重用

```c
int optval = 1;
setsockopt(sockfd, SOL_SOCKET, SO_REUSEPORT, &optval, sizeof(optval));
```

**作用**（Linux 3.9+）：
- 允许**多个 socket** 绑定到相同的 IP:port
- 内核在这些 socket 之间**负载均衡**分发连接
- 每个 socket 通常在不同的线程/进程中

**使用场景**：多进程/多线程服务器，每个 worker 独立 accept（详见 7.10 节）。

### SO_KEEPALIVE — TCP 保活

```c
int optval = 1;
setsockopt(sockfd, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval));
```

**作用**：当连接空闲一段时间后，自动发送探测包确认对端是否存活。

默认参数（可通过 sysctl 或 per-socket 修改）：
| 参数 | 默认值 | 含义 |
|------|--------|------|
| `tcp_keepalive_time` | 7200s (2h) | 空闲多久后开始探测 |
| `tcp_keepalive_intvl` | 75s | 每次探测间隔 |
| `tcp_keepalive_probes` | 9 | 最大探测次数 |

Per-socket 设置：
```c
int idle = 60;     /* start probing after 60s idle */
int intvl = 10;    /* 10s between probes */
int cnt = 5;       /* give up after 5 probes */
setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE,  &idle,  sizeof(idle));
setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT,   &cnt,   sizeof(cnt));
```

**使用场景**：检测死连接（如对端断电、网线拔掉等无法正常 FIN 的情况）。

### TCP_NODELAY — 禁用 Nagle 算法

```c
int optval = 1;
setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &optval, sizeof(optval));
```

**作用**：禁用 Nagle 算法，小数据包立即发送，不等待 ACK 或凑满 MSS。

```
有 Nagle (默认):
  write(1 byte) → 缓冲 → 等 ACK 或 MSS → 发送
  延迟增大，带宽利用率高

有 TCP_NODELAY:
  write(1 byte) → 立即发送 TCP 段
  延迟低，可能产生更多小包
```

**使用场景**：低延迟协议（SSH 交互、游戏、实时通信、RPC）。

### SO_LINGER — 控制 close 行为

```c
struct linger lg;
lg.l_onoff  = 1;   /* enable linger */
lg.l_linger = 5;   /* timeout in seconds */
setsockopt(sockfd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg));
```

三种模式：

| l_onoff | l_linger | close() 行为 |
|---------|----------|-------------|
| 0 | (ignored) | 默认行为：close 立即返回，内核在后台发送剩余数据 |
| 1 | 0 | **Hard close**：立即发送 RST，丢弃发送缓冲区数据，跳过 TIME_WAIT |
| 1 | >0 | close 阻塞最多 l_linger 秒等待数据发送完毕，超时则 RST |

**注意**：`l_linger=0` 的 hard close 会导致对端收到 RST 而非正常 FIN，可能丢数据。
一般不推荐，除非需要立即释放连接资源。

### SO_RCVBUF / SO_SNDBUF — 缓冲区大小

```c
int buf_size = 256 * 1024;  /* 256 KB */
setsockopt(sockfd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size));
setsockopt(sockfd, SOL_SOCKET, SO_SNDBUF, &buf_size, sizeof(buf_size));
```

**注意事项**：
- Linux 内核会将设置的值**翻倍**（额外空间用于内核管理）
- 受 `net.core.rmem_max` 和 `net.core.wmem_max` 限制
- TCP 自动调节缓冲区大小（`net.ipv4.tcp_rmem`, `net.ipv4.tcp_wmem`），通常不需要手动设置
- 应在 `connect()`/`listen()` 之前设置

### SO_RCVTIMEO / SO_SNDTIMEO — 超时

```c
struct timeval tv;
tv.tv_sec  = 5;     /* 5 seconds */
tv.tv_usec = 0;
setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
```

- 超时后 recv/send 返回 -1，errno = `EAGAIN` / `EWOULDBLOCK`
- 设为 0（默认）表示永不超时
- **不影响** select/poll/epoll 的超时

## 选项汇总表

| 选项 | 层级 | 类型 | 说明 |
|------|------|------|------|
| `SO_REUSEADDR` | SOL_SOCKET | int (bool) | 允许地址重用 |
| `SO_REUSEPORT` | SOL_SOCKET | int (bool) | 允许端口重用 (Linux 3.9+) |
| `SO_KEEPALIVE` | SOL_SOCKET | int (bool) | TCP 保活检测 |
| `SO_LINGER` | SOL_SOCKET | struct linger | 控制 close 行为 |
| `SO_RCVBUF` | SOL_SOCKET | int | 接收缓冲区大小 |
| `SO_SNDBUF` | SOL_SOCKET | int | 发送缓冲区大小 |
| `SO_RCVTIMEO` | SOL_SOCKET | struct timeval | 接收超时 |
| `SO_SNDTIMEO` | SOL_SOCKET | struct timeval | 发送超时 |
| `SO_ERROR` | SOL_SOCKET | int | 获取并清除 socket 错误 (只读) |
| `TCP_NODELAY` | IPPROTO_TCP | int (bool) | 禁用 Nagle 算法 |
| `TCP_KEEPIDLE` | IPPROTO_TCP | int | keepalive 空闲时间 (秒) |
| `TCP_KEEPINTVL` | IPPROTO_TCP | int | keepalive 探测间隔 (秒) |
| `TCP_KEEPCNT` | IPPROTO_TCP | int | keepalive 探测次数 |

## 示例文件

| 文件 | 说明 |
|------|------|
| [sockopt_demo.c](sockopt_demo.c) | 演示设置和获取各种 socket 选项 |

## 编译与运行

```bash
make
./sockopt_demo
```
