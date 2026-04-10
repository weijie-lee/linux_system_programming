# 9.5 容器网络

## 概述

容器网络基于 Linux 网络命名空间和虚拟网络设备构建。核心概念包括：

- **veth pair**: 虚拟以太网对，连接两个网络命名空间
- **bridge**: 虚拟网桥，连接多个 veth 到同一个二层网络
- **NAT**: 通过 iptables MASQUERADE 让容器访问外网

## 容器网络架构

```
                        Host Network Namespace
 ┌──────────────────────────────────────────────────────┐
 │                                                      │
 │  ┌──────────┐                                        │
 │  │  eth0     │──── Internet                          │
 │  │ 10.0.0.1 │                                        │
 │  └────┬─────┘                                        │
 │       │  iptables NAT (MASQUERADE)                   │
 │  ┌────┴─────┐                                        │
 │  │  docker0  │  (bridge, 172.17.0.1)                 │
 │  └─┬──────┬─┘                                        │
 │    │      │                                          │
 │  veth0  veth1     ← host-side veth endpoints         │
 └──┬──────┬────────────────────────────────────────────┘
    │      │
    │      │         ← veth pairs cross namespace boundary
    │      │
 ┌──┴──┐ ┌┴────┐
 │eth0 │ │eth0 │    ← container-side veth endpoints
 │.0.2 │ │.0.3 │
 │     │ │     │
 │ C1  │ │ C2  │    ← Container network namespaces
 └─────┘ └─────┘
```

## veth pair 工作原理

veth（Virtual Ethernet）是成对创建的虚拟网络接口。从一端发送的数据包
会自动出现在另一端，就像一根虚拟网线。

```bash
# 创建 veth pair
ip link add veth0 type veth peer name veth1

# 将一端移入网络命名空间
ip link set veth1 netns <ns_name>

# 配置 IP 地址
ip addr add 10.0.0.1/24 dev veth0
ip -n <ns_name> addr add 10.0.0.2/24 dev veth1

# 启动接口
ip link set veth0 up
ip -n <ns_name> link set veth1 up
```

## Bridge 配置

```bash
# 创建 bridge
ip link add br0 type bridge
ip addr add 172.17.0.1/24 dev br0
ip link set br0 up

# 将 veth 连接到 bridge
ip link set veth0 master br0
```

## NAT 配置

```bash
# 启用 IP 转发
echo 1 > /proc/sys/net/ipv4/ip_forward

# 配置 MASQUERADE
iptables -t nat -A POSTROUTING -s 172.17.0.0/24 ! -o br0 -j MASQUERADE
```

## 使用 ip netns 命令

```bash
# 创建命名网络命名空间
ip netns add ns1
ip netns add ns2

# 列出所有命名 namespace
ip netns list

# 在 namespace 中执行命令
ip netns exec ns1 ip addr show
ip netns exec ns1 ping 10.0.0.1

# 删除 namespace
ip netns del ns1
```

## 示例程序

- [veth_demo.c](veth_demo.c) — 创建网络命名空间和 veth pair，配置 IP 并 ping

## 编译

```bash
gcc -Wall -Wextra -O0 -g -std=c11 -o veth_demo veth_demo.c
```

## 运行

```bash
sudo ./veth_demo
```

需要 root 权限来创建网络命名空间和配置网络接口。
