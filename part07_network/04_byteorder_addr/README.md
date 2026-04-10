# 7.4 字节序、sockaddr、getaddrinfo

## 字节序 (Byte Order / Endianness)

多字节整数在内存中的存储顺序有两种：

```
数值: 0x01020304

大端序 (Big-Endian)          小端序 (Little-Endian)
地址  内容                   地址  内容
0x00: 01  (MSB first)       0x00: 04  (LSB first)
0x01: 02                    0x01: 03
0x02: 03                    0x02: 02
0x03: 04                    0x03: 01
```

| 类型 | 说明 | 典型代表 |
|------|------|----------|
| 大端序 (Big-Endian) | 高位字节在低地址 | 网络字节序、SPARC、PowerPC |
| 小端序 (Little-Endian) | 低位字节在低地址 | x86、x86_64、ARM (通常) |

### 网络字节序

TCP/IP 协议规定网络字节序为**大端序**。所有协议头部中的多字节字段
（端口号、IP 地址等）都使用大端序传输。

### 字节序转换函数

```c
#include <arpa/inet.h>

uint16_t htons(uint16_t hostshort);    /* host to network short (16-bit) */
uint32_t htonl(uint32_t hostlong);     /* host to network long  (32-bit) */
uint16_t ntohs(uint16_t netshort);     /* network to host short (16-bit) */
uint32_t ntohl(uint32_t netlong);      /* network to host long  (32-bit) */
```

- `h` = host byte order, `n` = network byte order
- `s` = short (16-bit), `l` = long (32-bit)
- 在大端机器上，这些函数是 no-op

## 地址转换函数

### inet_pton / inet_ntop (推荐，同时支持 IPv4/IPv6)

```c
#include <arpa/inet.h>

/* Presentation to Numeric: "192.168.1.1" → binary */
int inet_pton(int af, const char *src, void *dst);
/* Returns: 1 success, 0 invalid format, -1 error */

/* Numeric to Presentation: binary → "192.168.1.1" */
const char *inet_ntop(int af, const void *src, char *dst, socklen_t size);
/* Returns: pointer to dst on success, NULL on error */
```

- `af`: `AF_INET` 或 `AF_INET6`
- `dst` 缓冲区大小：`INET_ADDRSTRLEN` (16) 或 `INET6_ADDRSTRLEN` (46)

### inet_aton / inet_addr (旧接口，仅 IPv4，不推荐)

```c
/* 不推荐: inet_addr 无法区分 255.255.255.255 和错误 */
in_addr_t inet_addr(const char *cp);

/* 稍好但仍仅支持 IPv4 */
int inet_aton(const char *cp, struct in_addr *inp);
```

## sockaddr 家族

```c
/* 通用地址 (用于函数参数的类型) */
struct sockaddr {
    sa_family_t sa_family;
    char        sa_data[14];
};

/* IPv4 */
struct sockaddr_in {
    sa_family_t    sin_family;   /* AF_INET */
    in_port_t      sin_port;     /* port (network byte order) */
    struct in_addr sin_addr;     /* IPv4 address */
    char           sin_zero[8];  /* padding */
};

/* IPv6 */
struct sockaddr_in6 {
    sa_family_t     sin6_family;   /* AF_INET6 */
    in_port_t       sin6_port;     /* port */
    uint32_t        sin6_flowinfo; /* flow info */
    struct in6_addr sin6_addr;     /* IPv6 address */
    uint32_t        sin6_scope_id; /* scope ID */
};

/* 足够大，可存储任何 sockaddr */
struct sockaddr_storage {
    sa_family_t ss_family;
    /* ... enough padding for any address type ... */
};
```

类型层次：
```
sockaddr_storage (最大，通用存储)
    ├── sockaddr_in   (IPv4, 16 bytes)
    ├── sockaddr_in6  (IPv6, 28 bytes)
    └── sockaddr_un   (UNIX domain)

所有 socket API 参数类型: const struct sockaddr *
需要强制类型转换: (struct sockaddr *)&addr
```

## getaddrinfo — 协议无关的地址解析

```c
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>

int getaddrinfo(const char *node,       /* hostname or IP string */
                const char *service,    /* service name or port string */
                const struct addrinfo *hints,
                struct addrinfo **res);

void freeaddrinfo(struct addrinfo *res);
const char *gai_strerror(int errcode);
```

### addrinfo 结构

```c
struct addrinfo {
    int              ai_flags;     /* AI_PASSIVE, AI_CANONNAME, ... */
    int              ai_family;    /* AF_INET, AF_INET6, AF_UNSPEC */
    int              ai_socktype;  /* SOCK_STREAM, SOCK_DGRAM */
    int              ai_protocol;  /* 0 for any */
    socklen_t        ai_addrlen;   /* length of ai_addr */
    struct sockaddr *ai_addr;      /* binary address */
    char            *ai_canonname; /* canonical hostname */
    struct addrinfo *ai_next;      /* next in linked list */
};
```

### 使用模式

```c
struct addrinfo hints, *result, *rp;

memset(&hints, 0, sizeof(hints));
hints.ai_family   = AF_UNSPEC;     /* IPv4 or IPv6 */
hints.ai_socktype = SOCK_STREAM;   /* TCP */

int s = getaddrinfo("www.example.com", "80", &hints, &result);
if (s != 0) {
    fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(s));
    exit(1);
}

/* Try each address until we successfully connect */
for (rp = result; rp != NULL; rp = rp->ai_next) {
    int fd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
    if (fd < 0) continue;

    if (connect(fd, rp->ai_addr, rp->ai_addrlen) == 0) {
        /* connected! */
        break;
    }
    close(fd);
}

freeaddrinfo(result);
```

### hints.ai_flags

| 标志 | 说明 |
|------|------|
| `AI_PASSIVE` | 用于服务器 bind（node=NULL 时返回 `INADDR_ANY`/`in6addr_any`） |
| `AI_CANONNAME` | 返回规范主机名 |
| `AI_NUMERICHOST` | node 参数必须是数字地址（不做 DNS 解析） |
| `AI_NUMERICSERV` | service 参数必须是端口号字符串 |
| `AI_V4MAPPED` | 当 ai_family=AF_INET6 时，无 IPv6 地址则返回 IPv4-mapped IPv6 地址 |
| `AI_ADDRCONFIG` | 只返回本机配置了的地址类型 |

### 为什么推荐 getaddrinfo

1. **协议无关**: 同时支持 IPv4 和 IPv6
2. **DNS 解析**: 自动解析主机名
3. **服务名**: 支持 "http", "ssh" 等服务名到端口号的转换
4. **完整信息**: 返回 socket 创建所需的全部参数（family, socktype, protocol）
5. **标准化**: POSIX 标准，替代过时的 `gethostbyname`

## 示例文件

| 文件 | 说明 |
|------|------|
| [byteorder_demo.c](byteorder_demo.c) | 字节序检测，htons/htonl 演示 |
| [getaddrinfo_demo.c](getaddrinfo_demo.c) | 域名解析，协议无关客户端连接 |

## 编译与运行

```bash
make

./byteorder_demo
./getaddrinfo_demo www.example.com 80
```
