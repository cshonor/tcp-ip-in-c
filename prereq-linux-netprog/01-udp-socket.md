# 01 · UDP socket —— 无连接的数据报

> 导航：[README](README.md) · **01 UDP socket** · [02 select](02-select.md) · [03 pthread](03-pthread.md)

## 本篇讲什么

UDP socket 的最小骨架：`socket / bind / sendto / recvfrom / close`。
课程的 packet infra 就是拿它把"链路"变成真 UDP 字节流——
节点接口 = localhost 的一个 UDP 端口，发包 = `sendto()` 对端端口。

## 要点

**1. UDP 无连接——没有 listen/accept/connect 那一套。**
TCP 是"打电话"（先建连再说话），UDP 是"寄信"（写好地址就扔出去）。
socket 创建后不记"对方是谁"，每次 `sendto` 都现带对端地址，
`recvfrom` 收包时顺带告诉你"谁寄来的"（回包就靠这个地址）。

**2. bind 把 socket 钉在 (IP, 端口) 上。**
服务器必须 bind（否则别人找不到你）；客户端可以不 bind——
内核自动分一个临时端口（ephemeral port）。

**3. 字节序：端口和 IP 过线前必须转网络字节序（大端）。**
`htons(PORT)`、`htonl(INADDR_LOOPBACK)`；收回来用 `ntohs/ntohl` 转回。
x86/ARM 默认小端，不转的话端口 4000（0x0FA0）在线上就变成 0xA00F = 40960。
这正是 Step 5 写 `eth_hdr_t` 时会天天打交道的那套宏。

**4. 一次 recvfrom = 一个完整数据报。**
UDP 保留报文边界：对端发了几个包，你就收几次，不会粘连也不会拆半
（TCP 字节流两者都可能）。缓冲区放不下就**截断丢弃**，没有"下次接着收"。
数据报可能丢、可能乱序、可能重复——UDP 一概不管，这正是它快的原因。

## 代码示例

[examples/udp_server.c](examples/udp_server.c) 与
[examples/udp_client.c](examples/udp_client.c)：
服务器 bind 在 `127.0.0.1:4000` 收一个包回 "ACK"；客户端发 "hello udp" 等回复。
核心四句：

```c
int fd = socket(AF_INET, SOCK_DGRAM, 0);        /* SOCK_DGRAM = UDP */
bind(fd, (struct sockaddr *)&self, sizeof self); /* 钉在 (127.0.0.1, 4000) */
recvfrom(fd, buf, sizeof buf - 1, 0,             /* 收，并拿到对端地址 */
         (struct sockaddr *)&peer, &plen);
sendto(fd, reply, len, 0,                        /* 发，现带对端地址 */
       (struct sockaddr *)&peer, plen);
```

跑起来后 `sudo tcpdump -i lo udp port 4000 -X` 能抓到真包——
这就是课程方案相比函数调用仿真的独特价值：**包是真实字节流**。

## 实测验证

2026-12-30 真机验证（Ubuntu 24.04，gcc 13.3.0，
`-Wall -Wextra -Werror -std=c11 -O2` 零告警通过）：

```console
$ ./udp_server &          # 后台起服务器
$ ./udp_client
reply: ACK
# 服务器端输出：
# got 9 bytes from 127.0.0.1:<ephemeral>: hello udp
```

符合本篇全部预期：客户端不 bind 由内核分临时端口；服务器靠
`recvfrom` 带回的对端地址回 "ACK"；9 字节数据报（"hello udp"）
一次收全、边界完整。

## HFT/嵌入式关联

- **行情全是 UDP**：交易所组播行情用 UDP 裸奔——丢一个包比重传一个包便宜
  （重传引入的延迟比丢包本身更伤）。TCP 的"可靠"在 HFT 里是缺点不是优点；
- `sendto` 的内核路径（socket 层 → UDP → IP → qdisc → 网卡驱动）每一段
  都是延迟来源，DPDK/Onload 这类内核旁路方案存在就是为了绕开它；
- 组播接收只是多一步 `IP_ADD_MEMBERSHIP` setsockopt，骨架完全一样；
- 嵌入式里 UDP 是日志/遥测/发现协议的默认选择（资源小、无状态）。

## 衔接

下一个问题自然来了：一个进程里既有 CLI（stdin）又有 N 个接口的
socket，**一个线程怎么同时等这么多 fd？** → [02 select](02-select.md)。

## 自测

1. UDP 为什么不需要 listen/accept？没有它们，`recvfrom` 靠什么知道回包地址？
2. `htons(4000)` 在小端机器上做了什么？不转会怎样？
3. 对端用两次 `sendto` 各发 10 字节，接收方缓冲区 1500 字节，
   一次 `recvfrom` 能收到 20 字节吗？换成 TCP 呢？
4. 为什么 HFT 行情宁可 UDP 丢包也不用 TCP 保证送达？

<details><summary>参考答案</summary>

1. UDP 无连接，socket 不维护"对端"状态；`recvfrom` 通过 `peer` 参数带回发送方地址。
2. 把 0x0FA0 转成网络字节序（大端）——小端机器上即字节交换为 0xA00F 的内存布局；
   不转则对端按大端解读出端口 40960，包送不到。
3. 不能：UDP 保留报文边界，一次 recvfrom 只给一个数据报（10 字节），第二个包下次收。
   TCP 是字节流，可能一次收 20、也可能两次各收任意字节数。
4. 重传等待的延迟 >> 丢一条旧行情的损失；行情是"最新的才值钱"，
   旧包重传回来也已是废数据。
</details>
