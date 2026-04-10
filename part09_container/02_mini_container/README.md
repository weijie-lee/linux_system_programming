# 9.2 clone + unshare 手写迷你容器

## 概述

通过组合 `clone()` 的各种 namespace 标志、`pivot_root` 切换根文件系统、
以及挂载 `/proc`，我们可以手写一个最小化的容器运行环境。

这正是 Docker 和其他容器运行时底层所做的事情（简化版）。

## 容器创建步骤

```
1. clone(CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS | ...)
   ├── 创建新的 PID namespace (child is PID 1)
   ├── 创建新的 UTS namespace (独立 hostname)
   └── 创建新的 Mount namespace (独立挂载树)

2. 子进程内部:
   ├── sethostname("container")
   ├── mount("", "/", ..., MS_PRIVATE | MS_REC) 递归私有化挂载
   ├── mount(rootfs, rootfs, "bind", MS_BIND, NULL) 绑定挂载新根
   ├── pivot_root(rootfs, old_root)
   ├── umount(old_root)
   ├── mount("proc", "/proc", "proc", ...)
   └── execv("/bin/sh", ...)
```

## pivot_root vs chroot

| 特性 | chroot | pivot_root |
|------|--------|------------|
| 安全性 | 容易逃逸 (CAP_SYS_CHROOT) | 更安全，交换根 |
| 旧根访问 | 仍可通过 fd 访问 | 可以 unmount 旧根 |
| 容器用途 | 不推荐 | Docker/runc 使用 |
| mount ns | 不需要 | 需要独立的 mount namespace |

## 示例程序

- [mini_container.c](mini_container.c) — 手写迷你容器

## 编译与准备

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o mini_container mini_container.c
```

### 准备 rootfs

```bash
# 方法 1: 使用 debootstrap (Debian/Ubuntu)
sudo debootstrap --variant=minbase focal /tmp/container_rootfs

# 方法 2: 使用 Alpine Linux miniroot
wget https://dl-cdn.alpinelinux.org/alpine/v3.18/releases/x86_64/alpine-minirootfs-3.18.0-x86_64.tar.gz
mkdir -p /tmp/container_rootfs
sudo tar xzf alpine-minirootfs-*.tar.gz -C /tmp/container_rootfs

# 方法 3: 最小化手动创建 (for testing only)
sudo mkdir -p /tmp/container_rootfs/{bin,proc,sys,dev,tmp}
sudo cp /bin/sh /bin/ls /bin/cat /bin/ps /tmp/container_rootfs/bin/
# (Also need to copy dependent shared libraries)
```

### 运行

```bash
sudo ./mini_container /tmp/container_rootfs
# You get a shell inside the container
# Try: hostname, ps, ls /
```

## 注意事项

- 需要 root 权限
- rootfs 目录必须包含基本的文件系统结构和 /bin/sh
- 建议在虚拟机中实验
- 这是一个教学演示，不具备生产容器的安全特性
