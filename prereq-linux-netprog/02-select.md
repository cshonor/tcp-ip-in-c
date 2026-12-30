# 02 · select —— 一个线程等多个 fd

> 导航：[README](README.md) · [01 UDP socket](01-udp-socket.md) · **02 select** · [03 pthread](03-pthread.md)

## 本篇讲什么

I/O 多路复用：一个线程同时等一堆 fd，谁就绪处理谁。
课程的 CLI + 收包模型就靠它——stdin（用户敲命令）和 N 个接口的
UDP socket，一个 select 全看住。

## 要点

**1. 没有多路复用时只有两条烂路。**
轮流非阻塞读（忙轮询烧 CPU）；每 fd 一个线程（N 个接口 N 个线程，
同步复杂度爆炸）。select 给第三条路：**把"等"这件事外包给内核**——
线程睡在内核里，任何一个 fd 就绪才被叫醒。

**2. fd_set 是位图，select 返回后会被改写。**
进去时是"我关心的集合"，出来时是"已就绪的集合"——
所以**每一轮循环都必须重新 FD_ZERO + FD_SET**，这是新手最常踩的坑。
另一个坑：参数 1 `nfds` 是**最大 fd + 1**（不是 fd 个数），
历史遗留设计，内核要扫 `[0, nfds)` 这个区间。

**3. select 的天花板。**
fd_set 大小固定（`FD_SETSIZE` = 1024），fd 数不能超过；
每次调用把整张位图拷进内核、内核 O(n) 扫一遍、再拷回来——
fd 多了就是浪费。这就是 epoll 存在的理由。

## 代码示例

[examples/select_demo.c](examples/select_demo.c)：
同时等 stdin 和 `udp:4001`，谁就绪打印谁。骨架：

```c
for (;;) {
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(STDIN_FILENO, &rfds);   /* CLI 输入 */
    FD_SET(ufd, &rfds);            /* 收包 socket */
    int r = select(ufd + 1, &rfds, NULL, NULL, NULL);
    if (FD_ISSET(STDIN_FILENO, &rfds)) { /* 处理键盘 */ }
    if (FD_ISSET(ufd, &rfds))            { /* recvfrom */ }
    /* 下一轮重新 FD_ZERO/FD_SET——rfds 已被改写 */
}
```

## 实测验证

2026-12-30 真机验证（Ubuntu 24.04，gcc 13.3.0，
`-Wall -Wextra -Werror -std=c11 -O2` 零告警通过）：
用 FIFO 接 stdin、另一个 shell 向 `udp:4001` 发数据报：

```console
stdin ready: hello select        # 键盘输入触发 stdin 就绪
udp ready: 12 bytes: udp payload  # UDP 包触发 socket 就绪
stdin ready: quit                # quit 干净退出，exit 0
```

两路 fd 分别就绪、分别处理，互不阻塞——"一个线程等多个 fd"
在真机上得到确认。

| | select | poll | epoll |
|---|---|---|---|
| fd 集合 | 位图，≤1024 | 数组，无上限 | 内核维护，注册一次 |
| 每次调用 | 整集拷入拷出 + O(n) 扫 | 整集拷入拷出 + O(n) 扫 | 只回**就绪的**，O(就绪数) |
| 跨平台 | 都有 | POSIX | Linux 独有 |
| 适用 | fd 少、要可移植 | fd 中等 | fd 多、只要 Linux |

## HFT/嵌入式关联

- 真实交易网关的事件循环是 **epoll（ET 边沿触发）+ eventfd/timerfd**
  把定时器、线程间通知全变成 fd，一个循环等所有事件源；
- 再往下走是 **io_uring**（连"调用"本身都异步化）和 **DPDK 纯轮询**
  （连 epoll 都不用，死循环直接读网卡 RX 环——就是 step-04
  `comm_pump` 的真实形态：最低延迟的选择是"不等"）；
- 嵌入式裸机没有内核可外包，对应物是中断向量表 + 主循环轮询标志位。

## 衔接

select 解决了"一个线程等多个 fd"，课程却还要一个**收包线程**——
为什么单线程事件循环不够，什么时候必须上多线程？
→ [03 pthread](03-pthread.md)。

## 自测

1. 为什么每一轮都要重新 FD_ZERO/FD_SET？
2. `select` 的第一个参数为什么是"最大 fd + 1"而不是 fd 个数？
3. fd 数到 5000 时 select 有什么问题？epoll 怎么解决的？
4. DPDK 为什么连 epoll 都不用？

<details><summary>参考答案</summary>

1. select 返回时把传入集合改写成"就绪集"，原集合信息丢失，不重建则下一轮监听的是错误集合。
2. 内核把位图当 `[0, nfds)` 区间扫，nfds 决定扫描上界；位图里没有"个数"的概念。
3. select 的 fd_set 最大 1024 根本装不下 5000 个 fd；即使换 poll，
   每次 O(n) 全扫也浪费。epoll 在内核里注册一次，就绪时只回就绪的那些。
4. epoll 再快也有系统调用和上下文切换开销；DPDK 在用户态直接轮询网卡
   RX 环，零 syscall、零中断，换最高吞吐最低抖动。
</details>
