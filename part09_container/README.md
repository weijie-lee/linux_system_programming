# Part 9: 容器核心技术 (Container Internals)

本篇深入 Linux 容器的底层机制，从 Namespace 隔离、Cgroup 资源限制到容器网络和安全机制，
手把手构建一个迷你容器，理解 Docker/containerd 的技术基石。

## 目录

| 章节 | 主题 | 关键内容 |
|------|------|----------|
| [9.1 Namespace 详解](01_namespace/) | Namespace Details | 8 种 namespace、clone/unshare/setns |
| [9.2 手写迷你容器](02_mini_container/) | Mini Container | clone + pivot_root + mount /proc |
| [9.3 Cgroup v1 vs v2](03_cgroup/) | Cgroup Overview | 层级结构、控制器、统一层级 |
| [9.4 用 cgroup 限制资源](04_cgroup_limit/) | Resource Limiting | 内存限制、OOM kill |
| [9.5 容器网络](05_container_network/) | Container Networking | veth pair、bridge、NAT |
| [9.6 Capability、seccomp](06_capability_seccomp/) | Security | Linux capabilities、seccomp-bpf |

## 编译

```bash
make          # 编译所有示例
make clean    # 清理
```

## 注意事项

- 大部分示例需要 **root 权限** 运行
- Namespace 操作需要 Linux 3.8+
- Cgroup v2 需要 Linux 4.5+（推荐 5.0+）
- seccomp-bpf 需要 Linux 3.5+
- 建议在虚拟机或容器中实验，避免影响宿主机
