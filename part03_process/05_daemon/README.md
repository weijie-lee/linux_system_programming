# 3.5 守护进程

## 概述

**守护进程 (Daemon)** 是在后台运行的长期服务进程，没有控制终端，通常在系统启动时启动，
提供各种系统服务（如 sshd、crond、httpd）。

---

## 为什么需要守护进程？

| 需求 | 原因 |
|------|------|
| 长期运行 | 不因用户注销而终止 |
| 后台运行 | 不占用终端 |
| 独立于终端 | 不受终端信号（SIGHUP）影响 |
| 系统服务 | 为其他进程/用户提供服务 |

---

## 经典守护进程创建步骤

### 步骤总览

```
1. fork()            → 父进程退出，子进程继续
2. setsid()          → 创建新会话，脱离终端
3. 再次 fork()       → 确保不会重新获取控制终端 (可选但推荐)
4. chdir("/")        → 避免占用可卸载的文件系统
5. umask(0)          → 不继承父进程的文件创建掩码
6. 关闭文件描述符     → 关闭或重定向 stdin/stdout/stderr
7. 核心逻辑          → 执行守护进程的主要工作
```

### 详细说明

#### Step 1: fork + 父进程退出

```c
pid_t pid = fork();
if (pid < 0) exit(EXIT_FAILURE);
if (pid > 0) exit(EXIT_SUCCESS);  /* parent exits */
/* child continues */
```

- 确保子进程不是进程组长（setsid 的前提条件）
- 让 Shell 认为命令已完成

#### Step 2: setsid()

```c
if (setsid() == -1) exit(EXIT_FAILURE);
```

- 创建新会话（新 SID）
- 成为新进程组的组长
- **脱离控制终端**（这是关键！）

#### Step 3: 第二次 fork（可选）

```c
pid = fork();
if (pid < 0) exit(EXIT_FAILURE);
if (pid > 0) exit(EXIT_SUCCESS);  /* first child exits */
/* grandchild continues as daemon */
```

- 第二次 fork 后，孙子进程 **不是** 会话首进程
- 因此它永远无法自动获取控制终端（某些系统上 open 终端设备会自动设为 ctty）

#### Step 4: chdir("/")

```c
chdir("/");
```

- 避免守护进程的当前目录阻止文件系统卸载

#### Step 5: umask(0)

```c
umask(0);
```

- 确保守护进程创建文件时不受继承的 umask 限制
- 具体权限由 open/mkdir 的 mode 参数控制

#### Step 6: 关闭/重定向文件描述符

```c
close(STDIN_FILENO);
close(STDOUT_FILENO);
close(STDERR_FILENO);

/* Redirect to /dev/null to prevent errors from stale fd 0,1,2 */
open("/dev/null", O_RDONLY);   /* fd 0 = stdin  */
open("/dev/null", O_WRONLY);   /* fd 1 = stdout */
open("/dev/null", O_WRONLY);   /* fd 2 = stderr */
```

---

## systemd 与现代守护进程

### 传统 vs 现代

| 方面 | 传统 (SysV init) | 现代 (systemd) |
|------|------------------|----------------|
| 守护化 | 程序自己 fork + setsid | systemd 管理，程序前台运行即可 |
| 启动管理 | /etc/init.d/ 脚本 | .service 单元文件 |
| 日志 | 程序写日志文件 | 输出到 stdout/stderr，journal 收集 |
| 依赖管理 | 启动顺序脚本 | 声明式依赖 (After=, Requires=) |
| 重启策略 | 自定义脚本 | Restart=always/on-failure |

### systemd 服务示例

```ini
# /etc/systemd/system/myservice.service
[Unit]
Description=My Daemon Service
After=network.target

[Service]
Type=simple
ExecStart=/usr/local/bin/my_daemon
Restart=on-failure
RestartSec=5

[Install]
WantedBy=multi-user.target
```

```bash
systemctl daemon-reload
systemctl start myservice
systemctl enable myservice    # 开机自启
systemctl status myservice
journalctl -u myservice -f    # 查看日志
```

### systemd 下的守护进程

如果程序由 systemd 管理，通常 **不需要** 传统的 daemon 化步骤：
- 直接在前台运行（`Type=simple`）
- 日志输出到 stdout/stderr（journal 自动收集）
- 如果仍需传统 fork 方式，使用 `Type=forking`

---

## PID 文件

传统守护进程通常写 PID 文件，用于：
- 防止重复启动
- 提供停止/重启信号的目标

```c
/* Write PID file */
FILE *fp = fopen("/var/run/mydaemon.pid", "w");
if (fp) {
    fprintf(fp, "%d\n", getpid());
    fclose(fp);
}

/* On shutdown: remove PID file */
unlink("/var/run/mydaemon.pid");
```

---

## 示例程序

| 文件 | 说明 |
|------|------|
| [daemon_demo.c](daemon_demo.c) | 经典守护进程创建，定期写时间戳到日志文件 |

### 编译与运行

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -o daemon_demo daemon_demo.c

# 运行守护进程
./daemon_demo

# 查看运行状态
cat /tmp/daemon_demo.pid
cat /tmp/daemon_demo.log
tail -f /tmp/daemon_demo.log

# 停止守护进程
kill $(cat /tmp/daemon_demo.pid)
```

---

## 关键要点

1. 守护进程是脱离终端的后台长期服务
2. 经典创建步骤：fork → setsid → fork → chdir → umask → close fds
3. 双 fork 防止意外获取控制终端
4. 现代 Linux 推荐使用 systemd 管理守护进程
5. systemd 管理下的程序应前台运行，日志输出到 stdout
