# 6.3 线程取消、TLS

## 线程取消 (Thread Cancellation)

### pthread_cancel

```c
int pthread_cancel(pthread_t thread);
```

向目标线程发送取消请求。线程是否真正取消取决于其取消状态和类型。

### 取消状态与类型

```c
/* 设置取消状态: 可取消 / 不可取消 */
int pthread_setcancelstate(int state, int *oldstate);
  /* PTHREAD_CANCEL_ENABLE  (默认) */
  /* PTHREAD_CANCEL_DISABLE */

/* 设置取消类型: 延迟 / 异步 */
int pthread_setcanceltype(int type, int *oldtype);
  /* PTHREAD_CANCEL_DEFERRED     (默认) - 到达取消点时才取消 */
  /* PTHREAD_CANCEL_ASYNCHRONOUS - 随时取消 (危险！) */
```

### 取消点 (Cancellation Points)

延迟取消模式下，线程只在"取消点"处响应取消请求。常见取消点包括：

| 必须是取消点 | 可能是取消点 |
|-------------|-------------|
| `pthread_cond_wait()` | `printf()` |
| `pthread_cond_timedwait()` | `read()`, `write()` |
| `pthread_join()` | `sleep()`, `usleep()` |
| `sem_wait()` | `open()`, `close()` |
| `pthread_testcancel()` | `recv()`, `send()` |

`pthread_testcancel()` 可手动创建取消点。

### 清理处理函数 (Cleanup Handlers)

线程被取消时需要释放资源（解锁 mutex、释放内存等）：

```c
/* 注册清理函数 (必须配对使用) */
pthread_cleanup_push(cleanup_func, arg);

/* ... 可能被取消的代码 ... */

/* 移除清理函数: execute=1 执行它, execute=0 不执行 */
pthread_cleanup_pop(execute);
```

**重要**：`pthread_cleanup_push` 和 `pthread_cleanup_pop` 是宏，
可能展开为 `{` 和 `}`，必须在同一函数、同一作用域中配对。

清理函数在以下情况执行：
1. 线程被取消
2. 线程调用 `pthread_exit()`
3. `pthread_cleanup_pop(1)` 非零参数

## 线程本地存储 (Thread-Local Storage)

### 方法一：`__thread` 关键字 (GCC 扩展 / C11 `_Thread_local`)

```c
static __thread int tls_var = 0;           /* GCC 扩展 */
static _Thread_local int tls_var2 = 0;     /* C11 标准 */
```

- 编译期确定，最高效
- 每个线程有独立的副本
- 只能用于全局/静态变量
- 初始化值仅限编译期常量

### 方法二：pthread 特定数据 (pthread_key_*)

```c
pthread_key_t key;

/* 创建 key (一次), destructor 在线程退出时自动调用 */
pthread_key_create(&key, destructor_func);

/* 设置当前线程的值 */
pthread_setspecific(key, value);

/* 获取当前线程的值 */
void *val = pthread_getspecific(key);

/* 删除 key (不调用 destructor) */
pthread_key_delete(key);
```

- 运行时动态，更灵活
- 可存储堆分配的数据
- 支持析构函数自动清理
- 有数量上限 (`PTHREAD_KEYS_MAX`, 通常 1024)

### 对比

| 特性 | `__thread` / `_Thread_local` | `pthread_key_*` |
|------|------------------------------|------------------|
| 性能 | 高 (直接寻址) | 中等 (函数调用) |
| 灵活性 | 低 (编译期) | 高 (运行时) |
| 析构函数 | 无 | 有 |
| 动态分配 | 不支持 | 支持 |
| 可移植性 | C11+ | POSIX |

## 示例文件

| 文件 | 说明 |
|------|------|
| [cancel_demo.c](cancel_demo.c) | 线程取消 + cleanup handler 演示 |
| [tls_demo.c](tls_demo.c) | `__thread` 和 `pthread_key_*` TLS 演示 |

## 编译

```bash
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o cancel_demo cancel_demo.c
gcc -std=c11 -Wall -Wextra -O0 -g -lpthread -o tls_demo tls_demo.c
```
