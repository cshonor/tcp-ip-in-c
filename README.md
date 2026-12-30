# tcp-ip-in-c —— 用 C 语言从零实现 TCP/IP 协议栈

> 目标：不调用 socket API、不依赖内核协议栈，用纯 C 从基础数据结构开始，
> 一步一步把协议栈写出来，直到能跑通真实的三次握手、数据传输和四次挥手。
>
> 定位：这是读完**《TCP/IP 详解 卷一》**（Stevens）之后的配套练习——
> 书里的每个协议都亲手实现一遍，用代码验收"真的看懂了"：
> 能写出来的才算懂，写不出的章节回头重读。
>
> 路线与 [hft-embedded-linux-study](https://github.com/cshonor/hft-embedded-linux-study)、
> [stm32-rtos](https://github.com/cshonor/stm32-rtos) 同属一条主线：
> 前者管 Linux 用户态/内核机制，中者管裸机/寄存器，本仓管**线上跑的字节**。

## 为什么是 HFT 必修课

HFT 的延迟战争最后都打到协议栈上：内核协议栈的一次 `send()` 要经过
系统调用、skbuff 分配、软中断、qdisc 排队——微秒级抖动全在这里产生。
自己实现一遍 TCP/IP，才知道：

- 内核路径上每一跳花的是什么钱（后面看 kernel bypass / DPDK / Solarflare 才看得懂）
- TCP 的每个字段（序号、窗口、SACK、时间戳）在真实报文里长什么样
- 抓包时看到的每个 flag 对应状态机的哪条边

## 实施步骤（按顺序来，一步一个可验收的库/程序）

| Step | 内容 | 对应课程 | 产出 | 验收 |
|---|---|---|---|---|
| 0 | [前置知识：图与协议栈里的五张图](step-00-graph-primer/) | （自补） | 概念文档 | 能答上文末 5 道自测题 |
| 1 | [网络拓扑图](step-01-topo-graph/) | #2 Generic Graph | `libtopo.a` 静态库 | node/interface/link 三路由器三角拓扑建模与遍历测试通过 |
| 2 | [网络细节：给拓扑配地址](step-02-net-details/) | #3 Network Topology | 网络属性结构 + 配置/查询 API | 接口 MAC/IP、节点回环配齐，dump 与网段计算测试通过 |
| 3 | [CLI 命令行](step-03-cli/) | #4 CLI | 交互式操作台（show/config） | `show topology` 输出整网，字符串注入测试全过 |
| 4 | [数据包收发框架](step-04-packet-comm/) | #5 Packet Exchange Infra | `comm` 层（send_pkt_out / pkt_receive / send_pkt_flood + 异步 RX 环/泵） | 包沿链路到对端、泛洪计数正确，测试全过 |
| 5 | Ethernet + ARP + MAC 转发 | #6 Layer 2 | `eth_hdr_t` 帧解析 + ARP 应答 + MAC 学习/转发表 | 局域网主机能查到我们的 MAC |
| 6 | IPv4 + 路由安装 | #7 Layer 3 | `ip_hdr_t` + L3 路由表 | 按路由表跨网段转发正确 |
| 7 | ping / traceroute（ICMP） | #8 Application | ICMP 回显 + 逐跳探测 | `ping` 我们实现的地址能通 |
| 8 | UDP（课程外自延） | — | 数据报收发 | wireshark 抓包字段无异常 |
| 9 | TCP（课程外自延） | — | 状态机 + 可靠传输 | 与 Linux 原生栈握手/挥手成功，netem 丢包下重传正确 |

> 课程 PART A/B 止于 #8 ping/traceroute，**不含传输层**——Step 8/9 是
> 课程之外的自延扩展；PART C（动态计算 L3 路由表， sequel 课程）
> 可作为将来 Step 10 的候选（RIP/OSPF）。
> **协议结构体从 Step 5 起逐层进场**：`eth_hdr_t`（5）→ `ip_hdr_t`（6）
> → `icmp_hdr_t`（7）→ `udp_hdr_t`/`tcp_hdr_t`（8/9），
> comm 层（Step 4）保持只认不透明字节串。
>
> 课程 #4 的系统编程前置（UDP socket / select / pthread）笔记在
> [prereq-linux-netprog/](prereq-linux-netprog/)——课程的 infra 用真
> UDP socket 当网线，本仓 step-04 用函数调用 + RX 环达到同样语义；
> 三件套是将来 TUN/TAP 上真机、socket 后端替换的材料。

Step 0 先补前置：协议栈里到处是图结构（路由、状态机、生成树、ARP、组播树），
先把"图是什么、TCP/IP 里哪五张图"讲明白；
Step 1 打地基：把网络拓扑建模成**静态库**（`.a`）——`node_t` 路由器、
`interface_t` 接口、`link_t` 链路，后面的 Step 直接在拓扑上挂
ARP 缓存、路由表。每个 Step 一个目录，自带 Makefile 和测试。

## 实现形态（Step 5 起）

用户态协议栈，经 **TUN/TAP**（Linux）拿真实链路帧：

```text
你的程序 (本仓)                内核
┌──────────────┐
│  socket API  │  自己实现
├──────────────┤
│     TCP      │  自己实现（状态机/重传/滑动窗口/拥塞控制）
├──────────────┤
│  IPv4/ICMP   │  自己实现（分片/校验和）
├──────────────┤
│  ARP         │  自己实现（问"这个 IP 的 MAC 是谁"）
├──────────────┤
│  Ethernet    │  帧的封装/解析
└──────┬───────┘
       │ read/write /dev/net/tun
═══════╪═══════════  内核只负责把帧搬进来搬出去
       │
   真实网络（先虚拟机 / Pi5 对跑，再上真实局域网）
```

## 参考

- RFC 826（ARP）、RFC 791（IPv4）、RFC 792（ICMP）、RFC 793（TCP）——以原文为准
- 《TCP/IP 详解 卷1》（Stevens）——配合 wireshark 逐字段对照
- lwIP / uIP 源码——嵌入式协议栈的工业实现，卡壳时看它们怎么取舍
- 对照笔记：`hft-embedded-linux-study` 的 TLPI 网络章、`stm32-rtos` 的以太网/PHY 硬件层

## 环境

- 开发机：Linux（Ubuntu 24.04，gcc 13 / clang 18 + ar）
- 运行/对测：Linux 本机 / Raspberry Pi 5（aarch64, Debian 13）经 TUN/TAP
- 抓包验证：wireshark，Step 5 起每步附抓包截图/字段对照表
