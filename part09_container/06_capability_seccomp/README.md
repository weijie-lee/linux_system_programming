# 9.6 Capability、seccomp

## 概述

传统 Unix 的权限模型只有两个级别：普通用户和 root（UID 0）。
Linux 引入了 **Capabilities** 和 **seccomp** 来实现更细粒度的安全控制。

## Linux Capabilities

### 概念

将 root 的权限拆分成多个独立的 capability，进程可以只持有所需的最小权限集。

### 常见 Capabilities

| Capability | 功能 |
|-----------|------|
| `CAP_NET_RAW` | 使用 RAW socket（如 ping） |
| `CAP_NET_BIND_SERVICE` | 绑定 1024 以下端口 |
| `CAP_NET_ADMIN` | 网络管理操作 |
| `CAP_SYS_ADMIN` | 大量系统管理操作（mount 等） |
| `CAP_SYS_PTRACE` | ptrace 其他进程 |
| `CAP_DAC_OVERRIDE` | 绕过文件权限检查 |
| `CAP_SETUID` | 设置 UID |
| `CAP_SETGID` | 设置 GID |
| `CAP_KILL` | 向任意进程发送信号 |
| `CAP_CHOWN` | 修改文件所有者 |
| `CAP_SYS_CHROOT` | 使用 chroot() |
| `CAP_MKNOD` | 创建设备文件 |

### Capability 集合

每个进程有多个 capability 集合：

```
Permitted (P):   进程可以使用的最大能力集
Effective (E):   当前生效的能力集（实际权限检查用这个）
Inheritable (I): 可以传递给 exec 后的新程序
Bounding:        限制可获取的最大能力集
Ambient:         无特权程序也能继承的能力
```

### 命令行工具

```bash
# 查看当前进程 capabilities
cat /proc/self/status | grep -i cap
getpcaps $$

# 给文件设置 capability（替代 setuid）
setcap cap_net_bind_service+ep /path/to/program

# 查看文件的 capability
getcap /path/to/program

# 以指定 capabilities 运行
capsh --caps="cap_net_raw+eip" -- -c "ping 8.8.8.8"
```

## seccomp (Secure Computing)

### 概念

seccomp 限制进程可以使用的 **系统调用**。这是最后一道安全防线：
即使代码被攻破，攻击者也无法调用被禁止的系统调用。

### seccomp 模式

| 模式 | 说明 |
|------|------|
| `SECCOMP_MODE_STRICT` | 只允许 read, write, exit, sigreturn |
| `SECCOMP_MODE_FILTER` | BPF 过滤器，自定义允许/禁止的 syscall |

### seccomp-bpf 过滤器

```c
/* BPF filter rule example */
struct sock_filter filter[] = {
    /* Load syscall number */
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
    /* Allow read */
    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, __NR_read, 0, 1),
    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    /* ... more rules ... */
    /* Default: kill */
    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL),
};
```

### seccomp 返回值

| 返回值 | 行为 |
|--------|------|
| `SECCOMP_RET_KILL_PROCESS` | 杀死整个进程 |
| `SECCOMP_RET_KILL_THREAD` | 杀死当前线程 |
| `SECCOMP_RET_TRAP` | 发送 SIGSYS 信号 |
| `SECCOMP_RET_ERRNO` | 返回指定的 errno |
| `SECCOMP_RET_TRACE` | 通知 ptrace tracer |
| `SECCOMP_RET_LOG` | 允许但记录日志 |
| `SECCOMP_RET_ALLOW` | 允许 |

### Docker 默认 seccomp profile

Docker 默认禁止约 44 个系统调用，包括：
- `reboot`, `mount`, `umount2`
- `kexec_load`, `kexec_file_load`
- `swapon`, `swapoff`
- `pivot_root`, `unshare` (部分)
- `bpf` (eBPF)

## 示例程序

- [cap_demo.c](cap_demo.c) — 读取和操作进程 capabilities (需要 -lcap)
- [seccomp_demo.c](seccomp_demo.c) — 设置 seccomp 过滤器阻止特定系统调用 (需要 -lseccomp)

## 编译

```bash
# 安装依赖
sudo apt install libcap-dev libseccomp-dev   # Debian/Ubuntu
sudo dnf install libcap-devel libseccomp-devel # Fedora

# 编译
gcc -Wall -Wextra -O0 -g -std=c11 -o cap_demo cap_demo.c -lcap
gcc -Wall -Wextra -O0 -g -std=c11 -o seccomp_demo seccomp_demo.c -lseccomp
```
