# step-04-packet-comm —— 数据包收发框架（comm 层）

> Step 1~3 建好了"静态世界"：图建好了、地址配齐了、CLI 能看能改。
> 但节点之间还**一个包都没走过**。Step 4 给图装上"动"的能力：
> 节点从接口把数据包发出去，对端节点在自己的接口上收到它。
> 这是后续一切协议（ARP/IP/TCP）的传送带——协议层只负责
> 造包，怎么"从这头到那头"全归本层管。
> **代码已按本设计落地**：`include/comm.h` + `src/comm.c`，
> CLI 挂 `ping`/`flood` 两条触发命令，测试全过。

## 为什么单独一步

ARP 请求、IP 报文、未来的 TCP 段，最终都要变成"一串字节，
从某根线的一端流到另一端"。如果每个协议自己实现"发包"，
就会有三份雷同的链路遍历代码；而且"发包"这件事本身有
自己的设计问题（缓冲区谁管、MTU 怎么查、收到包交给谁），
值得独立成层。

类比 OSI 里的**物理层 + 数据链路层的发送侧**：本层不关心
包里装的是什么（看不到以太头/IP 头，那是 Step 5+ 的事），
只保证"字节流沿着拓扑图的边，从出发接口到达对端接口"。

## 三个公开 API（`comm.h` 声明 / `comm.c` 实现）

```c
/* 节点从外出接口 intf 把 pkt（pkt_size 字节）发出去；
 * 返回值：实际发送的字节数，失败返回负值 */
int send_pkt_out(char *pkt, unsigned int pkt_size, interface_t *intf);

/* 接口 intf 收到对端发来的 pkt，交给所属节点 node 处理；
 * 返回值：0 成功，负值失败（本步先打日志，协议分发是 Step 5+） */
int pkt_receive(node_t *node, interface_t *intf,
                char *pkt, unsigned int pkt_size);

/* 节点把 pkt 从所有已接线的接口各发一份（泛洪）；
 * 返回值：成功发出的份数。ARP 请求、STP BPDU 都靠它 */
int send_pkt_flood(node_t *node, char *pkt, unsigned int pkt_size);
```

### send_pkt_out：一根链路上的"单向传送"

```text
R0.eth0/0 ──send_pkt_out──▶ [link_t 这根线] ──▶ R1.eth0/1 收到
     │                                                │
     └─ 调用方（协议层）给：pkt + size + 从哪个口出      └─ pkt_receive(R1, eth0/1, pkt, size)
```

实现核心三行逻辑：

1. 从 `intf` 找到挂着的 `link_t`（`intf->link`），
   再找到**对端接口**（`intf_remote_end()`，step-01 已有）；
2. 检查链路另一端存在且在线（`link` 非 NULL；
   空闲口发包 = 往空气里发，返回错误）；
3. 调用对端的 `pkt_receive(remote->att_node, remote, pkt, size)`。

**注意数据流向是"同步"的**：`send_pkt_out` 返回时，
对端已经处理完这个包了。真实网络是异步的（包在网线上飞
的时候发送方早返回了）。本层两条路径都提供：
同步路径简单、可复现、与课程对位；异步语义由下面的
"RX 环 + 显式泵"路径复现——不引入线程。

### 异步路径：RX 环 + 显式泵（真实网卡的样子）

真实 NIC 的发包是异步的：驱动把帧描述符塞进 TX 环、DMA 搬走，
对端帧进 RX 环，协议栈**什么时候收是它自己的事**（中断/NAPI
轮询）。本层用三个 API 复现这个语义：

```c
int  send_pkt_out_async(const char *pkt, unsigned int size, interface_t *intf);
int  send_pkt_flood_async(node_t *node, const char *pkt, unsigned int size);
unsigned int comm_pump(node_t *node);   /* 收包泵 ≈ NAPI poll / rte_eth_rx_burst */
```

```text
R0.eth0/0 ──send_pkt_out_async──▶ [拷贝进 R1 的 RX 环] ──▶ 返回（R1 还没收到！）
                                                              │
                          comm_pump(R1) ◀─────────────────────┘
                              └─ 环里每个包逐个调 pkt_receive
```

- **异步必须拷贝**：发送方返回后缓冲区可能立刻被复用，
  入环即拷（所有权转移到环）；同步路径才能只读借用；
- **不用线程**：队列 + 显式泵单线程无锁、时序完全确定
  （测试可断言"泵前没收到、泵后收到"）——这正是
  DPDK/内核旁路的轮询模型：不要中断，不要收包线程，
  应用自己决定什么时候收；
- **环满 tail drop**：每节点环 64 槽（牺牲一槽判满，可用 63），
  满了直接丢，返回负值——真 NIC 就这么干；
- 环按 `node*` 惰性注册，comm 层自己记账，node_t 结构不动。

### send_pkt_flood：一次 N 个 send_pkt_out

```text
        eth0/0 ──▶ R1.eth0/1
R0 ───┤
        eth0/4 ──▶ R2.eth0/5
```

遍历 `node->intf[]`，跳过没接线的口（`link == NULL`），
每口调一次 `send_pkt_out`。返回成功发出的份数——
调用方靠它知道"泛洪到达了几个邻居"。

这正是 [step-00 图 4](../step-00-graph-primer/07-arp.md)
里"ARP 泛洪 = BFS"的代码骨架；本步先只泛到直接邻居
（一跳），跨跳泛洪要配合"收到后不重复转发"的判定，
那是 ARP 层的事。

### pkt_receive：本步先"接住"，分发留后面

本步的 `pkt_receive` 只做两件事：

1. 打日志：`Node R1 received 42B on eth0/1 from R0/eth0/0`；
2. 返回 0。

**不做协议解析**——包里是以太帧还是随便什么字节，本层
不看不问。Step 5 起它会长出"看 EtherType 字段，0806 给
ARP、0800 给 IP"的分发逻辑。本步的日志就是验收工具：
能看到"包真的到了对端、从哪个口进的、多少字节"。

## 关键设计决策（写代码前定死）

| 决策 | 选择 | 理由 |
|---|---|---|
| 发包模型 | **同步 + 异步双路径** | 同步（send 直调 receive）简单可复现、与课程对位；异步（RX 环 + 显式泵）复现真实 NIC 语义 |
| 异步实现 | **队列 + 显式泵，不用线程** | 单线程无锁、时序确定可测试；即 DPDK/内核旁路的轮询模型 |
| 缓冲区归属 | 同步：调用方拥有，receive 只读；异步：**入环即拷贝** | 异步下发送方返回后缓冲区即失效，所有权必须转移 |
| 环满 | **tail drop**，返回负值 | 真 NIC 环满就丢；调用方必须能感知 |
| 空闲口发包 | 返回负值错误 | 往没接线的口发包是协议层的 bug，必须暴露 |
| 泛洪跳过 | `link == NULL` 的口 | 没接线的口不存在"对端" |
| 环路上的重复 | 本层**不管** | 一跳泛洪没有环的问题；跨跳防环是协议层职责 |
| MTU | 异步路径限 1518，超长拒收不分片 | 拷贝需要定长槽；分片是 IP 层的事 |

## 与图论的呼应（step-00 埋的线在这里收）

| step-00 的概念 | 本步的落地 |
|---|---|
| 有向边（[01 §1.1](../step-00-graph-primer/01-graph-definition.md)） | `send_pkt_out` 只沿"本端→对端"一个方向走；反向通信要另一次调用 |
| 接口 = 顶点的一半，链路 = 边 | 包的传送完全沿图的边走，不存在的边走不了包 |
| 泛洪 = BFS（[07 §ARP](../step-00-graph-primer/07-arp.md)） | `send_pkt_flood` 是 BFS 的第一圈展开 |

## API 之外要补的库能力

`send_pkt_out` 需要"从接口找链路、从链路找对端"——
`intf_remote_end()` step-01 已有；`intf->link` 字段已有。
**预计零新增库结构**，只加 `comm.h/comm.c` 两个文件。

### 读代码向导：intf_remote_end 为什么在 comm.c 里"没有实现"

在 `comm.c` 里翻 `intf_remote_end` 只能找到调用（28/44/116 行），
找不到函数体——这是 C 分模块结构的预期行为，三个位置各管一段：

| 角色 | 位置 |
|---|---|
| 声明（承诺"有这么个函数"，签名合同） | `include/graph.h` |
| 实现（函数本体） | `src/graph.c` |
| 调用（使用方） | `src/comm.c` |
| 缝合 | 链接器：Makefile 把 `graph.o` 和 `comm.o` 链到一起时填坑 |

**实现归 `graph.c` 的道理**：它是 step-01 写的**图查询**能力
（给一端接口，返回链路另一端），属于拓扑模块；`comm.c` 只是消费者。
实现本身用指针同一性判断方向，零方向标志位：

```c
interface_t *intf_remote_end(const interface_t *intf)
{
    if (!intf || !intf->link)
        return NULL;                         /* 空闲接口没有对端 */
    link_t *l = intf->link;
    return (intf == &l->intf1) ? &l->intf2 : &l->intf1;
}
```

这个"声明在 .h / 实现在一个 .c / 调用在别的 .c / 链接器缝合"
的模式，后面每个新层（arp.c、ip.c……）都会反复用：
**头文件是层与层之间的合同，.c 是关起门的实现。**


CLI 侧配套（本步做）：

```text
tcpip# ping <node> <src-if>        ← 同步：从指定接口发一个测试包，立即见收包日志
tcpip# flood <node>                ← 同步：节点泛洪测试包
tcpip# aping <node> <src-if>       ← 异步：只进对端 RX 环（queued），泵之前没人收到
tcpip# pump <node>                 ← 收包泵：交付该节点环里积压的包
```

`aping` + `pump` 与 `ping` 对比着玩，同步/异步的差异肉眼可见。

让"包在图上流动"在 CLI 里可见可玩——这是本层唯一的
验收面板（测试里用断言，CLI 里用眼睛）。

## 验收（写代码时逐条对）

1. `send_pkt_out` 从 R0.eth0/0 发包，R1 的 `pkt_receive` 日志
   显示正确的节点名、接口名、字节数；
2. 空闲口发包返回负值，不崩溃；
3. `send_pkt_flood` 从 R0 泛洪，R1、R2 各收到一份，
   返回份数 = 2；
4. 发送方缓冲区在 `pkt_receive` 里**不被修改**（只读承诺）；
5. 字符串注入测试全过（沿用 step-03 的测试框架）；
6. CLI 里 `ping` / `flood` 可见完整日志；
7. `aping` 后无收包日志，`pump` 对端后才有（异步语义可观测）；
8. RX 环灌满 63 个后第 64 个 tail drop 返回负值；泵干后环空。

## 明确不做（本步边界）

- **不解析包内容**：没有以太头/IP 头的概念，pkt 是不透明字节串；
- 不用线程做异步（队列 + 显式泵已覆盖异步语义，且时序确定）；
- 不做环检测、TTL、重复抑制（跨跳泛洪的防环是 ARP/协议层的事）；
- 不模拟延迟、乱序；丢包只有环满 tail drop 这一种（真 NIC 行为）。

## 文件组织（本目录完整独立，继承 step-03 全量文件）

```text
include/  graph.h net.h cli.h（继承）+ comm.h（本步新增）
src/      graph.c net.c topo.c cli.c main.c（继承）+ comm.c（本步新增）
tests/    test_cli.c（继承扩展：加 ping/flood 的字符串测试）
Makefile  从 0 到 1 写全（每个 .c 一条规则，不跨目录）
```
