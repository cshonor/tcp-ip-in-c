# 03 · pthread —— 收包线程 + CLI 主线程

> 导航：[README](README.md) · [01 UDP socket](01-udp-socket.md) · [02 select](02-select.md) · **03 pthread**

## 本篇讲什么

线程 = 同一地址空间里的两个执行流：共享全部内存，各有自己的栈和 PC。
课程的 packet infra 用两根线：**主线程跑 CLI，收包线程跑 select 循环**——
包真正"异步"到达（你敲命令的当口，包随时进来）。
这一步也回答了上一篇留的问题：单线程 select 循环里，CLI 命令处理
如果耗时（比如将来跑一次 Dijkstra），收包就被卡住——
**计算与 I/O 分离，是多线程的真实动机**。

## 要点

**1. 创建与回收。**
`pthread_create(&tid, NULL, fn, arg)` 起线程，`pthread_join(tid, NULL)`
等它结束并回收。不 join 也不 detach 的线程退出后变"僵尸"，资源不释放。

**2. 共享变量不加保护 = 数据竞争 = C 标准里的未定义行为。**
不是"可能算错"那么简单——编译器和 CPU 都假定单线程语义做优化
（寄存器缓存、乱序），数据竞争下优化结果不可预测。
最朴素的保护是互斥锁：`pthread_mutex_lock/unlock`，
临界区越短越好（锁住→读/写→解锁，别在临界区里打日志、别干慢活）。

**3. `-pthread` 编译选项不能省。**
它既定义编译宏（`_REENTRANT` 等）又链线程库；
缺了的后果不是链接报错而是**行为未定义**——最阴险的一类 bug。

**4. 线程退出/唤醒是个设计问题。**
阻塞在 `recvfrom` 的线程叫不醒（Linux 上 close fd 不保证解除阻塞）。
常见解法：select/poll 带超时轮询退出标志（本仓示例的用法）、
eventfd/self-pipe 把"退出"也变成一个 fd 事件（select 一并等它，
零延迟唤醒）。

## 代码示例

[examples/pthread_demo.c](examples/pthread_demo.c)：
收包线程 `select(200ms 超时)` 轮询收包 + 检查退出标志；
主线程 CLI 循环（`stat` 查收包计数 / `quit` 退出）。
注意三个细节：共享的 `g_stop`/`g_rx_count` 每次访问都持锁；
提示符 `printf("cli> ")` 后必须 `fflush`（无换行不冲缓冲区）；
退出时先置标志再 `pthread_join`，等收包线程走完最后一轮。

## 实测验证

2026-12-30 真机验证（Ubuntu 24.04，gcc 13.3.0，
`-Wall -Wextra -Werror -std=c11 -O2 -pthread` 零告警通过）：
运行中向 `udp:4002` 发两个数据报，CLI 敲 `stat` / `quit`：

```console
udp:4002, commands: stat / quit
cli> [rx-thread] pkt #1, 8 bytes: pkt one
stat
rx_count = 1
cli> [rx-thread] pkt #2, 8 bytes: pkt two
quit                            # exit 0，进程干净退出
```

三个设计点全部得到实证：包在敲命令的当口**异步**进来（收包线程
独立打印）；`stat` 读到的计数与已收包数一致（mutex 保护无竞争）；
`quit` 置标志后收包线程在 ≤200ms 内走完最后一轮被 join，
不挂死。

- **线程绑核**（`pthread_setaffinity_np`）+ 内核 `isolcpus` 隔核：
  收包线程钉在专属核上，操作系统调度器不碰它——消除迁移和抢占抖动；
- **无锁队列（SPSC ring）**替代 mutex：单生产者单消费者场景下，
  用序号 + 内存序（memory order）就能无锁传包——step-04 的 RX 环
  换成并发读写下就是它；DPDK 的 `rte_ring` 就是这个模式；
- **false sharing**：两个线程各写各的变量但落在同一 cache line
  （通常 64B），性能照样互相拖死——计数器要对齐填充到 cache line；
- 嵌入式对应物：ISR（中断服务程序）与主循环的"生产者-消费者"，
  临界区保护 = 关中断（没有锁可用），同一个数据竞争问题换个皮。

## 衔接

三件套齐了：socket 当真网线、select 等多路事件、pthread 分离
计算与 I/O。回看 step-04 的取舍（函数调用 + RX 环 + 显式泵）
就更清楚了：**我们牺牲的是"真"（真字节流、真异步），
换来的是"可测可移植"**；将来上 TUN/TAP 真机时，
这三件套就是把 comm 层换成 socket 后端的全部材料。

## 自测

1. 数据竞争为什么比"算错数"更严重？（从编译器优化角度说）
2. `pthread_create` 的第四个参数怎么传？传局部变量地址有什么前提？
3. 为什么阻塞在 `recvfrom` 的线程没法靠主线程 close(fd) 可靠唤醒？
   示例和工业代码各怎么解决？
4. 两个线程各写各的计数器，为什么还可能互相拖慢？

<details><summary>参考答案</summary>

1. 编译器/CPU 按单线程语义优化：变量可缓存在寄存器、访存可乱序。
   数据竞争下这些优化结果不可预测——是 UB，不是"结果略偏"。
2. `void *arg` 透传给线程函数。传局部变量地址的前提是：
   该变量活得比线程使用它的时间长（示例里传 main 的 `ufd`，
   main 会 join 线程，所以安全）。
3. Linux 上 close 只是减 fd 引用计数，不解除已在阻塞的 syscall。
   示例用 select 带超时轮询退出标志；工业代码用 eventfd/self-pipe
   把退出本身变成 fd 事件，select 立即返回。
4. false sharing：两个变量落在同一 cache line，CPU 核间一致性协议
   （MESI）导致 cache line 在核间反复弹跳。解法：按 cache line 对齐填充。
</details>
