# 7.9 零拷贝：sendfile、splice、mmap

## 传统数据传输的问题

将文件通过 socket 发送给客户端（如 HTTP 静态文件服务），传统方式：

```c
char buf[4096];
int n = read(fd, buf, sizeof(buf));   /* 文件 → 用户态 buf */
write(sockfd, buf, n);                 /* 用户态 buf → socket */
```

### 传统 read + write 的数据流（4 次拷贝 + 4 次上下文切换）

```
用户态  ┌──────────┐        ┌──────────┐
        │ read()   │        │ write()  │
        │ 系统调用 │        │ 系统调用 │
────────┤          ├────────┤          ├───────
内核态  │          ▼        ▲          │
        │  ┌──────────┐  ┌──┴───────┐  │
        │  │Page Cache│→│User Buffer│→│Socket Buffer│
        │  └────┬─────┘  └──────────┘  └─────┬──────┘
        │       ▲ ②CPU拷贝    ③CPU拷贝        │
        │  ①DMA │                          ④DMA│
        │       │                              ▼
硬件    │  ┌────┴─────┐                  ┌─────┴──────┐
        │  │   磁盘   │                  │   网卡NIC   │
        └──┴──────────┘                  └────────────┘

上下文切换: 用户→内核(read) → 内核→用户(read返回)
            → 用户→内核(write) → 内核→用户(write返回)
= 4次上下文切换 + 4次数据拷贝 (2 DMA + 2 CPU)
```

## 零拷贝方案

### mmap + write（3 次拷贝）

```c
void *addr = mmap(NULL, file_size, PROT_READ, MAP_PRIVATE, fd, 0);
write(sockfd, addr, file_size);
munmap(addr, file_size);
```

```
用户态  ┌──────────┐        ┌──────────┐
        │  mmap()  │        │ write()  │
────────┤          ├────────┤          ├───────
内核态  │          │        │          │
        │  ┌──────────────────┐        │
        │  │   Page Cache     │→│Socket Buffer│
        │  │ (用户态可直接访问)│  └─────┬──────┘
        │  └────┬─────────────┘  ②CPU  │
        │  ①DMA │                  ③DMA│
        │       │                      ▼
硬件    │  ┌────┴─────┐          ┌─────┴──────┐
        │  │   磁盘   │          │   网卡NIC   │
        └──┴──────────┘          └────────────┘

= 2次上下文切换 + 3次拷贝 (2 DMA + 1 CPU)
省去了: 从 Page Cache → 用户缓冲区的拷贝
```

### sendfile（2 次拷贝，推荐）

```c
#include <sys/sendfile.h>
ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count);
```

```
用户态  ┌───────────────┐
        │  sendfile()   │  ← 一次系统调用完成
────────┤               ├───────
内核态  │               │
        │  ┌──────────┐ │
        │  │Page Cache├─┼──→│Socket Buffer│
        │  └────┬─────┘ │    └─────┬──────┘
        │  ①DMA │        │  ②CPU   │
        │       │        │     ③DMA│
        │       │        │         ▼
硬件    │  ┌────┴─────┐  │   ┌─────┴──────┐
        │  │   磁盘   │  │   │   网卡NIC   │
        └──┴──────────┘──┘   └────────────┘

= 2次上下文切换 + 3次拷贝 (2 DMA + 1 CPU)
Linux 2.4+支持 scatter-gather DMA 时: 2 DMA + 0 CPU = 真正零拷贝
```

**注意**：
- `in_fd` 必须支持 mmap（通常是普通文件）
- `out_fd` 必须是 socket
- Linux 2.6.33+ 支持任意文件之间的 sendfile

### splice（管道中转，0 CPU 拷贝）

```c
#define _GNU_SOURCE
#include <fcntl.h>

ssize_t splice(int fd_in, loff_t *off_in, int fd_out, loff_t *off_out,
               size_t len, unsigned int flags);
```

```
用户态  ┌──────────────────────────────────┐
        │  splice(file → pipe)             │
        │  splice(pipe → socket)           │
────────┤                                  ├───────
内核态  │  ┌──────────┐  ┌──────┐  ┌──────┴──┐
        │  │Page Cache├→│ Pipe  ├→│Socket Buf│
        │  └────┬─────┘  └──────┘  └────┬────┘
        │  ①DMA │     引用传递    ②DMA   │
        │       │   (无CPU拷贝)          │
硬件    │  ┌────┴─────┐            ┌─────┴──────┐
        │  │   磁盘   │            │   网卡NIC   │
        └──┴──────────┘            └────────────┘

= 0 CPU 拷贝（理想情况下只有 DMA 拷贝）
pipe 只传递页面引用，不复制数据
```

**flags**：
- `SPLICE_F_MOVE`: 尝试移动页面（内核可能忽略）
- `SPLICE_F_NONBLOCK`: 非阻塞操作
- `SPLICE_F_MORE`: 提示后续还有更多数据（类似 TCP_CORK）

**限制**：至少一端必须是 pipe。

## 方案对比

| 方案 | CPU 拷贝 | DMA 拷贝 | 上下文切换 | 适用场景 |
|------|----------|----------|-----------|---------|
| read + write | 2 | 2 | 4 | 通用 |
| mmap + write | 1 | 2 | 4 | 需要修改数据 |
| sendfile | 0~1 | 2 | 2 | 文件→socket（最常用） |
| splice | 0 | 2 | 2 | 需要 pipe，最高效 |

## DMA (Direct Memory Access)

DMA 是硬件执行的数据传输，不占用 CPU 周期：
- **磁盘 DMA**: 磁盘控制器直接将数据搬到内核内存
- **网络 DMA**: 网卡直接从内核内存读取数据发送

零拷贝的目标：消除 CPU 参与的数据拷贝，只保留不可避免的 DMA 拷贝。

## 实际应用

| 软件 | 使用的技术 |
|------|-----------|
| Nginx | sendfile |
| Kafka | sendfile (Java FileChannel.transferTo) |
| Apache | sendfile, mmap |
| MySQL | sendfile (传输大结果集) |

## 示例文件

| 文件 | 说明 |
|------|------|
| [sendfile_demo.c](sendfile_demo.c) | 使用 sendfile 发送文件的简易文件服务器 |
| [splice_demo.c](splice_demo.c) | 使用 splice 在 pipe 和 socket 之间零拷贝传输 |

## 编译与运行

```bash
make

# 创建测试文件
dd if=/dev/urandom of=/tmp/testfile bs=1M count=10

# sendfile demo
./sendfile_demo 9000 /tmp/testfile   # 终端 1
nc 127.0.0.1 9000 > /tmp/received    # 终端 2
md5sum /tmp/testfile /tmp/received    # 验证完整性

# splice demo
./splice_demo 9000 /tmp/testfile     # 终端 1
nc 127.0.0.1 9000 > /tmp/received    # 终端 2
```
