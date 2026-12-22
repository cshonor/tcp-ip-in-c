# tcp-ip-in-c —— 用 C 语言从零实现 TCP/IP 协议栈

> 目标：不调用 socket API、不依赖内核协议栈，用纯 C 从以太网帧开始，
> 一层一层把 ARP → IPv4 → ICMP → UDP → TCP 写出来，直到能跑通
> 真实的三次握手、数据传输和四次挥手。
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

## 实现形态

用户态协议栈，经 **TUN/TAP**（Linux）或 raw socket 拿真实链路帧：

```text
你的程序 (本仓)                内核
┌──────────────┐
│  socket API  │  自己实现
├──────────────┤
│     TCP      │  自己实现（状态机/重传/滑动窗口/拥塞控制）
├──────────────┤
│  IPv4/ICMP   │  自己实现（分片/校验和/路由表查一跳）
├──────────────┤
│  ARP         │  自己实现（问"这个 IP 的 MAC 是谁"）
├──────────────┤
│  Ethernet    │  帧的封装/解析
└──────┬───────┘
       │ read/write /dev/net/tun
═══════╪═══════════  内核只负责把帧搬进来搬出去
       │
   真实网络（先虚拟机/ Pi5 对跑，再上真实局域网）
```

## 里程碑（每个都有明确验收）

| # | 里程碑 | 验收标准 |
|---|---|---|
| 1 | Ethernet + ARP | 能应答 ARP 请求，局域网里别的主机能查到我们的 MAC |
| 2 | IPv4 + ICMP | `ping` 我们实现的 IP 地址能通，ttl/校验和全对 |
| 3 | UDP | 两端互发 UDP 报文，wireshark 抓包字段无异常 |
| 4 | TCP 连接 | 与 Linux 原生协议栈完成三次握手 + 四次挥手 |
| 5 | TCP 可靠传输 | 丢包环境（netem 造丢包）下重传正确、数据不乱序 |
| 6 | 性能测量 | 与内核栈并排测 RTT/吞吐，表格对比 |

## 参考

- RFC 791（IPv4）、RFC 793（TCP）、RFC 826（ARP）、RFC 792（ICMP）——以原文为准
- 《TCP/IP 详解 卷1》（Stevens）——配合 wireshark 逐字段对照
- lwIP / uIP 源码——嵌入式协议栈的工业实现，卡壳时看它们怎么取舍
- 对照笔记：`hft-embedded-linux-study` 的 TLPI 网络章、`stm32-rtos` 的以太网/PHY 硬件层

## 环境

- 开发机：Windows（本仓克隆在 `D:\repos\tcp-ip-in-c`）+ macOS `cdev`（clang 23.1.0）
- 运行/对测：Raspberry Pi 5（aarch64, Debian 13）经 TUN/TAP
- 抓包验证：wireshark，每个里程碑附抓包截图/字段对照表
