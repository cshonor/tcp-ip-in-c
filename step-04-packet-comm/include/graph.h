#ifndef GRAPH_H
#define GRAPH_H

/*
 * graph.h —— 网络拓扑图 + 网络属性（Step 2：net details）
 *
 * 在 Step 1 的裸拓扑（node_t/interface_t/link_t）上，按"两级网络属性"
 * 挂上地址信息：
 *
 *   node_t                          interface_t
 *   +-----------------------+       +---------------------------+
 *   | node_name             |       | if_name                   |
 *   | intf[] / intf_count   |       | att_node / link           |
 *   | node_net_props        |       | intf_net_props            |
 *   |   lb_addr (回环 IP)    |       |   mac_addr[6]  (接口 MAC)  |
 *   |   is_lb_addr_set      |       |   ip_addr + mask (接口 IP) |
 *   +-----------------------+       |   is_ipaddr_set/is_mac_set|
 *                                   +---------------------------+
 *
 * 设计决策（与 step-02 README 一致）：
 *   - 属性【按值嵌入】宿主结构体：生命周期与宿主一致，不引入新的
 *     malloc/free 路径，沿用 Step 1 的所有权规则；
 *   - IP 用 uint32_t 存"网络字节序语义的值"：第一个点分十进制段在
 *     最高字节（192.168.1.1 = 0xC0A80101）。网段运算直接用值做位与，
 *     填报文头时按大端字节序写出即可，无需 htonl；
 *   - MAC 用 unsigned char[6]，对齐以太网帧格式；
 *   - 掩码存前缀长度 unsigned char（0~32），不存 255.255.255.0；
 *   - "未配置"用 is_set 标志位表示，不用魔法值——0.0.0.0 是合法地址
 *     （DHCP 完成前的源地址就是它），必须能与"没配"区分开。
 *
 * 拓扑部分的结构与所有权规则不变（详见 Step 1 的注释）：
 *   - nodes[] / intf[] 数组里只存【指针】，不拥有本体；
 *   - 接口本体按值嵌入 link_t 内部，随 link 一起 malloc/free；
 *   - 节点本体由 create_graph_node() 分配，随 destroy_graph() 释放。
 *
 * 错误约定：指针型 API 失败返回 NULL；bool 型 API 失败返回 false；
 *           本库不抛异常、不设 errno，调用方自行判断。
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>   /* FILE *：dump 系列输出流参数 */

#include "net.h"   /* 网络属性结构：node_net_props_t / intf_net_props_t */

/* ---------------- 容量上限（定长数组，够用即可，省得写动态扩容） ------- */
#define TOPO_NAME_SIZE    32   /* 拓扑名最大长度（含 '\0'） */
#define NODE_NAME_SIZE    16   /* 节点名最大长度，如 "R0"（含 '\0'） */
#define IF_NAME_SIZE      16   /* 接口名最大长度，如 "eth0/0"（含 '\0'） */
#define MAX_NODES         32   /* 一张拓扑最多 32 台路由器 */
#define MAX_INTF_PER_NODE 10   /* 一台路由器最多 10 个接口（槽位） */

/*
 * 前置声明：interface_t 里要放 node_t* / link_t*，而 node_t / link_t 的
 * 完整定义在 interface_t 之后 —— 结构体互相引用形成环，必须先给不完整
 * 类型起个别名，让编译器先认识这两个名字。
 */
typedef struct node node_t;
typedef struct link link_t;

/*
 * interface_t —— 路由器接口（对应真实网卡的网口，如 eth0/0）
 *
 * 本体按值嵌入 link_t 内部（见 struct link），节点上的 intf[] 只存指针。
 * 一个接口要么空闲（link == NULL），要么挂着唯一一条链路。
 */
typedef struct interface {
    char             if_name[IF_NAME_SIZE]; /* 接口名，建链时拷贝 */
    node_t          *att_node;              /* 所属节点（回指） */
    link_t          *link;                  /* 挂着的链路；NULL = 空闲接口 */
    intf_net_props_t intf_net_props;        /* 接口级网络属性（按值嵌入） */
} interface_t;

/*
 * link_t —— 物理链路 = 一对按值嵌入的接口 + 代价
 *
 * 一次 malloc 同时得到两端的 interface_t（intf1/intf2），
 * free(link) 即同时释放两端接口，接口生命周期与链路严格一致。
 * cost 供后续路由协议（如 Dijkstra）选路用，跳数最简情形取 1。
 */
struct link {
    interface_t  intf1;   /* 链路一端接口（归属节点 node1） */
    interface_t  intf2;   /* 链路另一端接口（归属节点 node2） */
    unsigned int cost;    /* 链路代价，越小越优 */
};

/*
 * node_t —— 路由器节点
 *
 * intf[] 是"接口槽位表"：只存指针，指向嵌入在某条 link_t 里的接口本体；
 * 槽位用后向先填满，intf_count 是当前已占用槽位数。
 */
struct node {
    char             node_name[NODE_NAME_SIZE]; /* 节点名，如 "R0" */
    interface_t     *intf[MAX_INTF_PER_NODE];   /* 接口槽位（仅指针） */
    int              intf_count;                /* 已占用槽位数 */
    node_net_props_t node_net_props;            /* 节点级网络属性（按值嵌入） */
};

/*
 * graph_t —— 整张拓扑
 *
 * nodes[] 同理只存指针；节点本体由 create_graph_node() 分配，
 * 统一由 destroy_graph() 释放。
 */
typedef struct graph {
    char    topology_name[TOPO_NAME_SIZE]; /* 拓扑名 */
    node_t *nodes[MAX_NODES];              /* 节点表（仅指针） */
    int     node_count;                    /* 当前节点数 */
} graph_t;

/* ------------------------------- 建 / 拆 ------------------------------- */

/*
 * create_new_graph —— 创建一张空拓扑
 * @topo_name : 拓扑名，长度需 < TOPO_NAME_SIZE
 * @return    : 成功返回新拓扑指针（调用方用 destroy_graph 释放），失败 NULL
 */
graph_t *create_new_graph(const char *topo_name);

/*
 * create_graph_node —— 向拓扑中加入一台路由器
 * @topo      : 目标拓扑
 * @node_name : 节点名，长度需 < NODE_NAME_SIZE
 * @return    : 成功返回新节点指针，失败 NULL（拓扑已满 / 名字超长）
 */
node_t  *create_graph_node(graph_t *topo, const char *node_name);

/*
 * create_graph_link —— 在 node1 与 node2 之间连一根网线
 *
 * 效果：malloc 一条 link_t，两端接口分别命名为 if1_name/if2_name，
 *       att_node 分别回指 node1/node2，并各占两节点的一个接口槽位。
 *
 * @node1/node2 : 链路两端节点（可以是同一台，即自环）
 * @if1_name    : node1 侧接口名，长度需 < IF_NAME_SIZE
 * @if2_name    : node2 侧接口名，长度需 < IF_NAME_SIZE
 * @cost        : 链路代价
 * @return      : 成功返回 link_t 指针，失败 NULL（任一节点槽位已满）
 */
link_t  *create_graph_link(node_t *node1, node_t *node2,
                           const char *if1_name, const char *if2_name,
                           unsigned int cost);

/*
 * destroy_graph —— 销毁整张拓扑
 *
 * 释放顺序：先沿每个节点的 intf[] 释放所有 link_t（按 intf1 侧归属，
 * 每条链路只 free 一次），再释放节点本体，最后释放 graph_t。
 * 调用后 topo 指针即失效，不得再使用。
 */
void     destroy_graph(graph_t *topo);

/* -------------------------------- 查询 --------------------------------- */

/*
 * intf_remote_end —— 取链路对端接口
 * @intf   : 本端接口（必须已挂链路）
 * @return : 对端接口指针；intf 空闲（link == NULL）时返回 NULL
 */
interface_t *intf_remote_end(const interface_t *intf);

/*
 * get_nbr_node —— 取链路对端的邻居路由器
 * @intf   : 本端接口（必须已挂链路）
 * @return : 邻居节点指针；intf 空闲时返回 NULL
 *           等价于 intf_remote_end(intf)->att_node
 */
node_t      *get_nbr_node(const interface_t *intf);

/*
 * node_get_intf_by_name —— 在节点上按接口名查接口
 *
 * 线性扫 intf[] 槽位。有了它，"给 R0 的 eth0/0 配地址"可以写成
 *   intf_set_ip(node_get_intf_by_name(R0, "eth0/0"), "10.1.1.1", 24);
 * ——(node, if_name) 寻址与直接传 interface_t* 两种风格自由组合，
 * 不需要再为每个 setter 复制一份按名字寻址的变体。
 *
 * @node    : 目标节点
 * @if_name : 接口名（如 "eth0/0"）
 * @return  : 命中的接口指针；槽位空或名字不存在返回 NULL
 */
interface_t *node_get_intf_by_name(const node_t *node, const char *if_name);

/*
 * graph_get_node_by_name —— 在拓扑里按节点名查节点
 * @topo      : 目标拓扑
 * @node_name : 节点名（如 "R0"）
 * @return    : 命中的节点指针；不存在返回 NULL
 */
node_t *graph_get_node_by_name(const graph_t *topo, const char *node_name);

/* ------------------------- 网络属性：配置（建图期） --------------------- */

/*
 * node_set_loopback_addr —— 配置节点回环地址
 * @node : 目标节点
 * @ip   : 点分十进制串，如 "122.1.1.1"（回环按 /32 主机地址对待）
 * @return : 成功 true；ip 串非法 / node 为 NULL 时 false，且不改动原配置
 */
bool node_set_loopback_addr(node_t *node, const char *ip);

/*
 * intf_set_mac —— 配置接口 MAC 地址
 * @intf : 目标接口
 * @mac  : 冒号分隔的十六进制串，如 "00:11:22:33:44:55"（每组须两位）
 * @return : 成功 true；格式非法时 false，且不改动原配置
 */
bool intf_set_mac(interface_t *intf, const char *mac);

/*
 * intf_set_ip —— 配置接口 IP 地址与前缀长度
 * @intf : 目标接口
 * @ip   : 点分十进制串，如 "10.1.1.1"
 * @mask : 前缀长度 0~32
 * @return : 成功 true。失败（且不改动原配置）的情形：
 *           - ip 串非法或 mask > 32；
 *           - 对端接口已配 IP 且与本端不在同一网段（同链路两端必须
 *             同网段，否则链路三层不可达）——此时向 stderr 打印告警。
 */
bool intf_set_ip(interface_t *intf, const char *ip, unsigned char mask);

/*
 * unset 系列 —— 撤销配置，回到"未配置"态
 *
 * 只清标志位（字段值保留但从此无意义），是 set 的逆操作。
 * 用途：把接口从三层口降回纯二层口（unset IP 留 MAC）、
 * 重配前清场、模拟"网线那头的设备换了一张没配地址的网卡"。
 * 对已未配置的属性调用是安全的空操作。
 */
void node_unset_loopback_addr(node_t *node);
void intf_unset_mac(interface_t *intf);
void intf_unset_ip(interface_t *intf);

/* ------------------------- 网络属性：查询（协议代码用） ----------------- */

/*
 * node_get_loopback_addr —— 查询节点回环地址
 * @out  : 输出参数，成功时写入回环 IP（网络字节序语义的值）
 * @return : 已配置 true；未配置 / 参数为 NULL 时 false（out 不被写入）
 */
bool node_get_loopback_addr(const node_t *node, uint32_t *out);

/*
 * intf_get_ip —— 查询接口 IP 与前缀长度
 * @ip_out   : 输出 IP（可为 NULL 表示不关心）
 * @mask_out : 输出前缀长度（可为 NULL 表示不关心）
 * @return   : 已配置 true；未配置 / intf 为 NULL 时 false
 */
bool intf_get_ip(const interface_t *intf, uint32_t *ip_out,
                 unsigned char *mask_out);

/*
 * intf_get_mac —— 查询接口 MAC
 * @mac_out : 输出缓冲区，长度至少 MAC_ADDR_LEN
 * @return  : 已配置 true；未配置 / 参数为 NULL 时 false
 */
bool intf_get_mac(const interface_t *intf, unsigned char mac_out[MAC_ADDR_LEN]);

/* ------------------------- 地址运算与格式转换 --------------------------- */

/*
 * ip_parse —— 点分十进制串 → uint32_t（网络字节序语义的值）
 *
 * 自己解析，不用 inet_pton：每段必须是 0~255 的十进制数，恰好四段，
 * 不允许前导空白、多余字符或空段。例："192.168.1.1" → 0xC0A80101。
 * @return : 解析成功 true 并写入 *out；任何格式错误返回 false。
 */
bool ip_parse(const char *str, uint32_t *out);

/*
 * ip_format —— uint32_t → 点分十进制串
 * @buf : 输出缓冲区（至少 16 字节，"255.255.255.255\0"）
 * 与 ip_parse 互逆：ip_format 的输出必能被 ip_parse 解析回原值。
 */
void ip_format(uint32_t ip, char *buf, size_t bufsz);

/*
 * mac_format —— MAC 地址 → "aa:bb:cc:dd:ee:ff"
 * @buf : 输出缓冲区（至少 18 字节）
 */
void mac_format(const unsigned char mac[MAC_ADDR_LEN], char *buf, size_t bufsz);

/*
 * ip_network_addr —— 计算网段号：ip & 掩码
 * 例：ip_network_addr(192.168.1.130, 24) = 192.168.1.0
 */
uint32_t ip_network_addr(uint32_t ip, unsigned char mask);

/*
 * ip_broadcast_addr —— 计算定向广播地址：网段号 | 主机位全 1
 * 例：ip_broadcast_addr(192.168.1.130, 24) = 192.168.1.255
 */
uint32_t ip_broadcast_addr(uint32_t ip, unsigned char mask);

/*
 * intf_same_subnet —— 两接口是否在同一网段（ARP/路由的前置问题）
 *
 * 判定规则：双方都配了 IP、前缀长度一致、且网段号相同。
 * 任一方未配置时返回 false（"不知道"不算同网段）。
 */
bool intf_same_subnet(const interface_t *a, const interface_t *b);

/* -------------------------------- 打印 --------------------------------- */

/*
 * dump 三层：graph → node → intf，各自独立可用（CLI 的
 * show topology / show node / show interface 一一对应）。
 * out 为输出流：交互传 stdout，测试传 tmpfile——
 * 输出重定向不碰全局状态。
 *
 * dump_graph 格式示例（与实际输出一致）：
 *   Topology Name: Minimal 3-Router Triangle
 *   Node R0 (Loopback: 122.1.1.1/32)
 *     Local Interface eth0/0 (MAC: 00:11:22:33:44:50, IP: 10.1.1.1/24)
 *       --> Nbr Node R1, Remote Intf eth0/1, cost = 1
 *     Local Interface eth0/4 (unassigned)
 *       --> Nbr Node R2, Remote Intf eth0/5, cost = 1
 *
 * 未配置回环的节点打印 "(Loopback: unset)"；MAC/IP 都没配的接口打印
 * "(unassigned)"——"没配"绝不打印成 0.0.0.0。
 */
void dump_graph(const graph_t *topo, FILE *out);
void dump_node (const node_t *node, FILE *out);
void dump_intf (const interface_t *intf, FILE *out);

/* ----------------------- 标准实验拓扑（src/topo.c） ---------------------- */

/*
 * build_triangle_topo —— 建"三路由器三角"标准实验拓扑
 *
 * 全库共用的实验台：测试程序、CLI（step-03）、后续协议实验都从
 * 同一张图出发。节点 R0/R1/R2，三链路全互联，回环 122.1.1.x/32，
 * 每链路一个 /24（10/20/30.1.1.0），MAC 自动烧录。
 * 地址规划详见 src/topo.c 头注释。
 *
 * @return : 建好的图；失败返回 NULL。调用方负责 destroy_graph。
 */
graph_t *build_triangle_topo(void);

#endif /* GRAPH_H */
