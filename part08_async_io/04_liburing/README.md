# 8.4 liburing 使用

## 概述

`liburing` 是 Jens Axboe 维护的 io_uring 官方用户态库，封装了底层的系统调用和环形缓冲区管理，
提供了简洁易用的 API。生产环境中推荐使用 liburing 而非原始系统调用。

## 核心 API

### 初始化与销毁

```c
#include <liburing.h>

/* 创建 io_uring 实例 */
int io_uring_queue_init(unsigned entries, struct io_uring *ring, unsigned flags);

/* 带参数创建 */
int io_uring_queue_init_params(unsigned entries, struct io_uring *ring,
                               struct io_uring_params *p);

/* 销毁实例 */
void io_uring_queue_exit(struct io_uring *ring);
```

### 获取 SQE 并准备操作

```c
/* 获取一个空闲 SQE */
struct io_uring_sqe *io_uring_get_sqe(struct io_uring *ring);

/* 准备各类操作 (inline helper functions) */
void io_uring_prep_read(struct io_uring_sqe *sqe, int fd, void *buf,
                        unsigned nbytes, __u64 offset);
void io_uring_prep_write(struct io_uring_sqe *sqe, int fd, const void *buf,
                         unsigned nbytes, __u64 offset);
void io_uring_prep_readv(struct io_uring_sqe *sqe, int fd,
                         const struct iovec *iovecs, unsigned nr_vecs,
                         __u64 offset);
void io_uring_prep_accept(struct io_uring_sqe *sqe, int fd,
                          struct sockaddr *addr, socklen_t *addrlen,
                          int flags);
void io_uring_prep_recv(struct io_uring_sqe *sqe, int fd, void *buf,
                        size_t len, int flags);
void io_uring_prep_send(struct io_uring_sqe *sqe, int fd, const void *buf,
                        size_t len, int flags);
void io_uring_prep_close(struct io_uring_sqe *sqe, int fd);

/* 设置 user_data 用于关联请求与完成 */
void io_uring_sqe_set_data(struct io_uring_sqe *sqe, void *data);
```

### 提交

```c
/* 提交 SQ 中的所有待提交 SQE */
int io_uring_submit(struct io_uring *ring);

/* 提交并等待至少 wait_nr 个完成 */
int io_uring_submit_and_wait(struct io_uring *ring, unsigned wait_nr);
```

### 收割 CQE

```c
/* 阻塞等待一个 CQE */
int io_uring_wait_cqe(struct io_uring *ring, struct io_uring_cqe **cqe_ptr);

/* 非阻塞 peek 一个 CQE */
int io_uring_peek_cqe(struct io_uring *ring, struct io_uring_cqe **cqe_ptr);

/* 带超时等待 */
int io_uring_wait_cqe_timeout(struct io_uring *ring,
                              struct io_uring_cqe **cqe_ptr,
                              struct __kernel_timespec *ts);

/* 批量 peek */
unsigned io_uring_peek_batch_cqe(struct io_uring *ring,
                                 struct io_uring_cqe **cqes, unsigned count);

/* 获取 CQE 的 user_data */
void *io_uring_cqe_get_data(struct io_uring_cqe *cqe);

/* 标记 CQE 已消费（移动 CQ head） */
void io_uring_cqe_seen(struct io_uring *ring, struct io_uring_cqe *cqe);
```

## 典型使用模式

```c
struct io_uring ring;
io_uring_queue_init(256, &ring, 0);

/* 1. Get an SQE */
struct io_uring_sqe *sqe = io_uring_get_sqe(&ring);

/* 2. Prepare the operation */
io_uring_prep_read(sqe, fd, buf, len, offset);
io_uring_sqe_set_data(sqe, my_context);

/* 3. Submit */
io_uring_submit(&ring);

/* 4. Wait for completion */
struct io_uring_cqe *cqe;
io_uring_wait_cqe(&ring, &cqe);

/* 5. Process result */
int result = cqe->res;
void *ctx = io_uring_cqe_get_data(cqe);

/* 6. Mark CQE as consumed */
io_uring_cqe_seen(&ring, cqe);

io_uring_queue_exit(&ring);
```

## 示例程序

- [liburing_read.c](liburing_read.c) — 使用 liburing 进行文件读取
- [liburing_echo.c](liburing_echo.c) — 使用 liburing 实现 Echo Server

## 编译

```bash
# 安装 liburing（Ubuntu/Debian）
sudo apt install liburing-dev

# 编译
gcc -Wall -Wextra -O0 -g -std=c11 -o liburing_read liburing_read.c -luring
gcc -Wall -Wextra -O0 -g -std=c11 -o liburing_echo liburing_echo.c -luring
```

## 安装 liburing

```bash
# From package manager
sudo apt install liburing-dev      # Debian/Ubuntu
sudo dnf install liburing-devel    # Fedora/RHEL

# From source
git clone https://github.com/axboe/liburing.git
cd liburing
./configure
make && sudo make install
```
