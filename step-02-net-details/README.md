# step-02-net-details —— 给拓扑加上网络细节

> Step 1 建的是"通用图"：节点、接口、链路、代价——它可以是
> 地铁图、社交图、任何图。Step 2 把它变成**网络拓扑**：
> 给每个接口配 MAC、给接口和回环口配 IP，让图上的每个元素
> 在真实网络里"有名字、有地址"。
> **本步只建模，不发报文**——发报文是 Step 4 的事，ARP/IP 是 Step 5+ 的事。

## 为什么要单独一步

裸图结构（`node_t`/`interface_t`/`link_t`）回答的是**拓扑问题**：
谁连着谁、代价多少。协议代码要回答的是**地址问题**：

| 协议问题 | 需要的字段 |
|---|---|
| ARP 请求"谁的 IP 是 192.168.1.2" | 接口要有 **IP** |
| 以太网帧要填源/目的 MAC | 接口要有 **MAC** |
| 路由表里"下一跳是谁"、路由器 ID | 节点要有**回环地址** |
| ICMP 回包的源地址填什么 | 出接口的 IP |

这些字段和拓扑结构**生命周期不同**（拓扑建成少改，地址可重配），
所以单独一步、单独的结构体挂上去——这正是 Linux 里
`net_device`（拓扑/链路层）与 `in_device`（IPv4 配置）分离的思路。

## 加什么：两级网络属性

```text
node_t                          interface_t
┌───────────────────────┐       ┌───────────────────────────┐
│ node_name             │       │ if_name                   │
│ intf[] / intf_count   │       │ att_node / link           │
│ node_net_props ───────┼──┐    │ intf_net_props ───────────┼──┐
└───────────────────────┘  │    └───────────────────────────┘  │
                           ▼                                   ▼
              ┌─────────────────────┐          ┌────────────────────────────┐
              │ lb_addr (回环 IP)    │          │ mac_addr[6]   (接口 MAC)    │
              │ is_lb_addr_set      │          │ ip_addr       (接口 IP)     │
              └─────────────────────┘          │ mask          (0~32)        │
                                               │ is_ipaddr_set / is_mac_set  │
                                               └────────────────────────────┘
```

- **节点级**：`lb_addr`（loopback，/32 主机地址）——
  路由器的"身份证"，后面路由协议的路由器 ID、ping 路由器的目标地址都是它；
- **接口级**：`mac_addr`（48 bit，二层地址）+
  `ip_addr` + `mask`（三层地址，同一根链路两端必须在同一网段）；
- **每组属性带一个 `is_set` 标志**：未配置 ≠ 配成 0.0.0.0。
  "没配"和"配了全零"必须能区分，协议代码先查标志再取值。

## 三个地址的区别：各管一层、各管一段

MAC、接口 IP、回环 IP 同时挂在一台路由器上，但管的是
**不同的层和不同的范围**。拿测试拓扑里的 R0 说：

```text
Node R0 (Loopback: 122.1.1.1/32)          ← ③ 节点回环 IP
  eth0/0 (MAC: 00:11:22:33:44:50,          ← ① 接口 MAC
          IP: 10.1.1.1/24)                 ← ② 接口 IP
```

| | ① MAC | ② 接口 IP | ③ 回环 IP |
|---|---|---|---|
| 层 | 二层 | 三层 | 三层 |
| 属于 | 接口（一扇门） | 接口（门牌号） | **节点**（整台设备） |
| 范围 | 一条本地链路，出广播域没人认识 | 所在网段 | 全局，只要有一条路通就可达 |
| 数量 | 每接口一个，互不相同 | 每接口一个，各在不同网段 | 每节点**一个**（/32） |
| 生命周期 | 跟接口走 | 跟链路走，链路死它就死 | **接口死了它不死**，绕路仍可达 |
| 回答的问题 | 这根网线上帧该交给谁 | 下一跳是谁、和谁同网段 | 这台"路由器"是谁 |
| 用在哪 | 以太帧源/目的、交换机转发 | 直连通信、路由表下一跳 | 路由器 ID、管理地址、ping 整机的目标 |

**一次发包三者同时在场**——R1 ping R0 的回环 122.1.1.1：

```text
IP 头：  src = 10.1.1.2 (R1 eth0/1 接口IP)   dst = 122.1.1.1 (R0 回环)
以太头： src = 00:...:51 (R1 eth0/1 MAC)     dst = 00:...:50 (R0 eth0/0 MAC)
路由决策：下一跳 = 10.1.1.1 (R0 eth0/0 接口IP) → ARP 把下一跳 IP 解析成 MAC
```

目的地址写**回环**（找的是"R0 这台设备"），下一跳写**接口 IP**
（找的是"从哪扇门进"），帧上写 **MAC**（走的是"这段网线"）。
三个地址各管一段，缺一不可——这也是为什么本步要同时建这三种字段。

## 关键设计决策（写代码前定死）

| 决策 | 选择 | 理由 |
|---|---|---|
| 属性放哪 | **按值嵌入** node/interface 内部 | 生命周期与宿主一致，不引入新的 free 路径（沿用 Step 1 所有权规则） |
| IP 怎么存 | `uint32_t`，**网络字节序** | 后面直接填进报文头，不用每次转换；显示时才转点分十进制 |
| MAC 怎么存 | `unsigned char[6]` | 对齐报文格式；格式化函数负责 `aa:bb:cc:dd:ee:ff` |
| MAC 从哪来 | **链路创建时自动"烧录"**，`intf_set_mac` 可覆盖 | 真实网卡出厂烧死 MAC，没人手动配；模拟器里每搭一张拓扑就手配 6 字节是苦役。自动生成规则：首字节 `0x02`（IEEE 802 本地管理位 U/L=1，明说不是真实厂商 OUI）+ FNV-1a(`"节点名/接口名"`) 散列 3 字节——同一接口每次构建结果一致（测试可复现），不同接口几乎不撞。`intf_unset_mac` 可模拟"拔网卡" |
| 掩码怎么存 | `unsigned char`（0~32 前缀长度） | 比存 `255.255.255.0` 省且不易错；网段计算 = `ip & mask2ulong(mask)` |
| 未配置态 | `is_set` 标志位，不是魔法值 | 0.0.0.0 是合法地址（DHCP 前的源地址就是它） |

## API 计划（对 step-01 的增量，全在旧结构上挂新属性）

```c
/* ---- 配置（建图期调用） ---- */
bool node_set_loopback_addr(node_t *node, const char *ip);   /* "122.1.1.1" */
bool intf_set_mac (interface_t *intf, const char *mac);      /* "00:11:22:33:44:55" */
bool intf_set_ip  (interface_t *intf, const char *ip, char mask);

/* ---- 查询（协议代码用） ---- */
bool node_get_loopback_addr(const node_t *node, uint32_t *out);
bool intf_get_ip (const interface_t *intf, uint32_t *ip_out, char *mask_out);
uint32_t ip_network_addr(uint32_t ip, char mask);            /* 网段号 */
uint32_t ip_broadcast_addr(uint32_t ip, char mask);          /* 定向广播地址 */

/* ---- 同网段判定（ARP/路由的前置问题） ---- */
bool intf_same_subnet(const interface_t *a, const interface_t *b);

/* ---- 撤销配置（set 的逆操作，只清标志位） ---- */
void node_unset_loopback_addr(node_t *node);
void intf_unset_mac(interface_t *intf);
void intf_unset_ip(interface_t *intf);     /* 三层口降回纯二层口 */

/* ---- 按名字寻址接口：(node, if_name) 风格与直接传指针自由组合 ---- */
interface_t *node_get_intf_by_name(const node_t *node, const char *if_name);

/* ---- GET 快捷宏（raw access，net.h） ----
 * 直接展开成字段访问，不做 is_set 检查——只给"已确认配置态"的
 * 热路径用（发包时填帧头）；配置态未知一律走 getter。 */
INTF_MAC(intf)      /* → mac_addr 数组 */
INTF_IP(intf)       /* → ip_addr 值 */
INTF_MASK(intf)     /* → 前缀长度 */
NODE_LB_ADDR(node)  /* → 回环地址值 */
```

地址字符串解析（`"122.1.1.1"` → `uint32_t`）**这一步自己写**，
不用 `inet_pton`——解析点分十进制是练位运算的好题，
而且后面解析报文字段全是同款手法。

## dump 升级（验收的直接证据）

Step 1 的输出：

```text
Node R0
  Local Interface eth0/0 --> Nbr Node R1, Remote Intf eth0/1, cost = 1
```

本步之后：

```text
Node R0 (Loopback: 122.1.1.1/32)
  Local Interface eth0/0 (MAC: 00:11:22:33:44:50, IP: 10.1.1.1/24)
    --> Nbr Node R1, Remote Intf eth0/1, cost = 1
  Local Interface eth0/4 (unassigned)          ← 没配就明说没配
    --> Nbr Node R2, Remote Intf eth0/5, cost = 1
```

## 与图论的呼应（step-00 埋的线在这里收）

| step-00 的概念 | 本步的落地 |
|---|---|
| 顶点的"身份证" | 回环地址 = 节点在协议层的唯一名 |
| 边上的代价（[01 §1.2](../step-00-graph-primer/01-graph-definition.md)） | 已有 `cost`；本步开始边两端还要有**同网段约束** |
| 一条物理线 = 两条方向记录（[01 §1.1](../step-00-graph-primer/01-graph-definition.md)） | 两端接口**各自**配 MAC/IP——两个方向的记录各有地址 |
| ARP 缓存 = 带 TTL 的边（[07](../step-00-graph-primer/07-arp.md)） | 本步的接口 IP/MAC 就是那张映射表要映射的两端 |

## 验收计划

1. 三角拓扑（R0/R1/R2，沿用 Step 1 测试）三个回环 + 六个接口地址配齐，
   dump 输出与预期逐行一致；
2. 未配置接口 dump 显示 `unassigned`，查询 API 返回 false——
   **"没配"不能打印成 0.0.0.0**（例外：MAC 在链路创建时自动
   "烧录"，六个接口两两不同、首字节 0x02 本地管理位）；
3. `ip_network_addr("192.168.1.130", 24)` = `192.168.1.0`，
   `ip_broadcast_addr` = `192.168.1.255`——位运算结果对拍；
4. `intf_same_subnet` 判定同链路两端为 true，跨链路为 false；
5. 地址冲突检查（可选）：同链路两端不同网段时配置 API 拒绝或告警。

## 明确不做（本步边界）

- 不发任何报文、不开 socket、不碰 TUN/TAP；
- 不实现 ARP——但本步的 IP/MAC 字段就是 ARP 表的原料；
- 不配路由表——回环地址只是把它未来的"路由器 ID"准备好。

## 文件组织（拓扑 vs 地址分离）

```text
include/graph.h  拓扑结构：node_t / interface_t / link_t / graph_t
include/net.h    网络属性：node_net_props_t / intf_net_props_t
                 + static inline 初始化函数（init_node_net_props /
                   init_intf_net_props）——"全零=未配置"的语义只挂在
                   这两个函数上，不依赖 calloc 暗零
src/graph.c      拓扑操作（创建时调用上面的 init）
src/net.c        地址解析与配置/查询 API
src/topo.c       标准实验拓扑 build_triangle_topo()——三路由器三角
                 全配好（回环 + 接口 IP，MAC 自动烧录）。
                 测试程序、CLI（step-03）、后续协议实验共用这一张图，
                 拓扑构建是"数据"，与操作机制（graph.c/net.c）分开
```

`static inline` 的选择：函数体只有几行，每个包含 net.h 的 .c 各拿
一份（编译器通常直接内联），没有跨翻译单元链接问题，也不需要
单独的 .c——头文件小工具的标准写法。
