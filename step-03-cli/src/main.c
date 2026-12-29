/*
 * main.c —— 建演示拓扑，把控制权交给 CLI
 *
 * 拓扑沿用 Step 2 的三路由器三角（地址规划见下），
 * 后续会从配置文件加载——加载器只是"把文件行翻译成建图 API 调用"。
 *
 *            R0 (lo: 122.1.1.1)
 *     eth0/0/  \eth0/4
 *          /    \
 *   eth0/1/      \eth0/5
 *        R1------R2
 *    eth0/2    eth0/3
 *   (lo .2)    (lo .3)
 *
 *   R0-R1：10.1.1.0/24（.1 / .2）
 *   R1-R2：20.1.1.0/24（.1 / .2）
 *   R0-R2：30.1.1.0/24（.1 / .2）
 *   MAC 不管——create_graph_link 自动"烧录"（02:00:5e:xx:xx:xx）。
 */
#include "cli.h"
#include <stdio.h>

static graph_t *build_demo_topology(void)
{
    graph_t *topo = create_new_graph("Minimal 3-Router Triangle");
    if (!topo)
        return NULL;

    node_t *R0 = create_graph_node(topo, "R0");
    node_t *R1 = create_graph_node(topo, "R1");
    node_t *R2 = create_graph_node(topo, "R2");

    create_graph_link(R0, R1, "eth0/0", "eth0/1", 1);
    create_graph_link(R1, R2, "eth0/2", "eth0/3", 1);
    create_graph_link(R0, R2, "eth0/4", "eth0/5", 1);

    node_set_loopback_addr(R0, "122.1.1.1");
    node_set_loopback_addr(R1, "122.1.1.2");
    node_set_loopback_addr(R2, "122.1.1.3");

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

int main(void)
{
    graph_t *topo = build_demo_topology();
    if (!topo) {
        fputs("build topology failed\n", stderr);
        return 1;
    }
    puts("TCP/IP stack playground —— help 查看命令，quit 退出");
    cli_loop(topo, stdin, stdout);
    destroy_graph(topo);
    return 0;
}
