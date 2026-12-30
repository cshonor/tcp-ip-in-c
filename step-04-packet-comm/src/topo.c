/*
 * topo.c —— 标准实验拓扑：三路由器三角（全库共用的"实验台"）
 *
 * 为什么单独一个文件：
 *   拓扑构建是纯"数据"——哪些节点、哪些链路、什么地址。它和
 *   graph.c（图的操作机制）、net.c（地址的操作机制）都不同，
 *   单独成文件后，测试程序（testapp）、CLI（step-03）、后续每个
 *   协议实验都从同一张图出发，不再各自复制一份构建代码。
 *
 *            R0
 *     eth0/0/  \eth0/4
 *          /    \
 *   eth0/1/      \eth0/5
 *        R1------R2
 *    eth0/2    eth0/3
 *
 * 地址规划（每条链路一个 /24 网段，回环 122.1.1.x/32）：
 *   节点   回环          链路            网段
 *   R0    122.1.1.1     R0-R1 链路     10.1.1.0/24   (.1 / .2)
 *   R1    122.1.1.2     R1-R2 链路     20.1.1.0/24   (.1 / .2)
 *   R2    122.1.1.3     R0-R2 链路     30.1.1.0/24   (.1 / .2)
 *   MAC   不手配——create_graph_link 自动"烧录"（0x02 本地管理位
 *         + FNV 散列，模拟网卡出厂 MAC），需要覆盖时调 intf_set_mac。
 */
#include "graph.h"

graph_t *build_triangle_topo(void)
{
    graph_t *topo = create_new_graph("Minimal 3-Router Triangle");
    if (!topo)
        return NULL;

    node_t *R0 = create_graph_node(topo, "R0");
    node_t *R1 = create_graph_node(topo, "R1");
    node_t *R2 = create_graph_node(topo, "R2");

    /* 三根链路（MAC 自动烧录）；cost 全 1：等边三角 */
    create_graph_link(R0, R1, "eth0/0", "eth0/1", 1);
    create_graph_link(R1, R2, "eth0/2", "eth0/3", 1);
    create_graph_link(R0, R2, "eth0/4", "eth0/5", 1);

    /* 节点回环：路由器的"身份证" */
    node_set_loopback_addr(R0, "122.1.1.1");
    node_set_loopback_addr(R1, "122.1.1.2");
    node_set_loopback_addr(R2, "122.1.1.3");

    /* 接口 IP：同一链路两端同网段（intf_set_ip 会做冲突检查） */
    struct { node_t *n; const char *ifn, *ip; } cfg[] = {
        { R0, "eth0/0", "10.1.1.1" },
        { R1, "eth0/1", "10.1.1.2" },
        { R1, "eth0/2", "20.1.1.1" },
        { R2, "eth0/3", "20.1.1.2" },
        { R0, "eth0/4", "30.1.1.1" },
        { R2, "eth0/5", "30.1.1.2" },
    };
    for (size_t i = 0; i < sizeof cfg / sizeof cfg[0]; i++)
        intf_set_ip(node_get_intf_by_name(cfg[i].n, cfg[i].ifn),
                    cfg[i].ip, 24);
    return topo;
}
