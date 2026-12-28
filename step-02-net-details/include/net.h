#ifndef NET_H
#define NET_H

/*
 * net.h —— 网络属性层：给裸拓扑挂"地址"
 *
 * 文件分工（拓扑 vs 地址分离）：
 *   graph.h —— 拓扑结构：node_t / interface_t / link_t / graph_t
 *   net.h   —— 网络属性：node_net_props_t / intf_net_props_t，
 *              外加它们的 static inline 初始化函数。
 *
 * 为什么要 static inline 的显式 init：
 *   属性结构按值嵌入 node/interface，创建者（graph.c）负责初始化。
 *   把"初始化的正确姿势"收进头文件的 static inline 函数，
 *   调用点不用知道结构体内部有哪些字段、哪个标志该清——
 *   加字段时只改这一处，不会漏初始化（靠 calloc 暗零是把
 *   "全零=未配置"的语义绑死在分配方式上，换 malloc 就破）。
 *
 * static inline 的代价与收益：
 *   每个包含本头文件的 .c 都拿一份函数体（可能有未使用警告外的
 *   零成本），编译器通常直接内联掉；没有跨翻译单元的链接问题，
 *   也不需要 .c 文件——适合这种几行的初始化/小工具函数。
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MAC_ADDR_LEN  6   /* 以太网 MAC 地址长度（字节） */

/*
 * node_net_props_t —— 节点级网络属性
 *
 * lb_addr 是回环口 IP（/32 主机地址）：路由器的"身份证"，后续路由协议
 * 的路由器 ID、ping 路由器的目标地址都是它。未配置时 is_lb_addr_set
 * 为 false，此时 lb_addr 的值无意义，协议代码必须先查标志再取值。
 */
typedef struct node_net_props {
    uint32_t lb_addr;         /* 回环 IP，网络字节序语义的值 */
    bool     is_lb_addr_set;  /* false = 未配置（不是 0.0.0.0） */
} node_net_props_t;

/*
 * intf_net_props_t —— 接口级网络属性
 *
 * mac_addr：48 bit 二层地址，以太网帧的源/目的 MAC 从这里取；
 * ip_addr + mask：三层地址（前缀长度 0~32），同一根链路两端必须在
 * 同一网段（intf_set_ip 会做这个检查）。
 * 两组属性各有独立的 is_set 标志：可以只配 MAC 不配 IP（纯二层口）。
 */
typedef struct intf_net_props {
    unsigned char mac_addr[MAC_ADDR_LEN]; /* 接口 MAC */
    bool          is_mac_set;             /* false = MAC 未配置 */
    uint32_t      ip_addr;                /* 接口 IP，网络字节序语义的值 */
    unsigned char mask;                   /* 前缀长度 0~32 */
    bool          is_ipaddr_set;          /* false = IP 未配置 */
} intf_net_props_t;

/* 显式初始化：标志全清、内容全零。语义只依赖本函数，不依赖分配方式。 */
static inline void
init_node_net_props(node_net_props_t *p)
{
    p->lb_addr        = 0;
    p->is_lb_addr_set = false;
}

static inline void
init_intf_net_props(intf_net_props_t *p)
{
    memset(p->mac_addr, 0, MAC_ADDR_LEN);   /* 6 字节——不是 48！
                                               MAC 是 48 位 = 6 字节 */
    p->is_mac_set    = false;
    p->ip_addr       = 0;
    p->mask          = 0;
    p->is_ipaddr_set = false;
}

/*
 * --------------------- GET 快捷宏（raw access） ---------------------
 *
 * 直接展开成字段访问，省掉中间变量——给"已经确认配置态"的代码用：
 * 比如发包路径上，接口能进入发包流程就意味着 IP/MAC 已配，
 * 再调一次带标志检查的 getter 纯属浪费。
 *
 * ⚠ 与 getter 的分工：
 *   getter（intf_get_ip 等）先查 is_set 再取值，未配置返回 false；
 *   宏不做任何检查，直接吐字段当前值——标志位 false 时拿到的是
 *   残留值/零值，用错了地方就是静默读脏数据。
 *   规则：配置态未知 → 用 getter；已验证配置态的热路径 → 用宏。
 *
 * 用法示例（将来填以太网帧头）：
 *   memcpy(eth->src_mac, INTF_MAC(oif), MAC_ADDR_LEN);
 *   ip_hdr->dst_ip = NODE_LB_ADDR(peer);   // 已确认 peer 配了回环
 */
#define INTF_MAC(intf)      ((intf)->intf_net_props.mac_addr)
#define INTF_IP(intf)       ((intf)->intf_net_props.ip_addr)
#define INTF_MASK(intf)     ((intf)->intf_net_props.mask)
#define NODE_LB_ADDR(node)  ((node)->node_net_props.lb_addr)

#endif /* NET_H */
