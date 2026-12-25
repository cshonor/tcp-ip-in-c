/*
 * testapp.c —— 拓扑图测试（对应课程 testapp.c）
 *
 * 按课程截图建最小三路由器三角拓扑：
 *
 *            R0
 *     eth0/0/  \eth0/4
 *          /    \
 *   eth0/1/      \eth0/5
 *        R1------R2
 *    eth0/2    eth0/3
 *
 * 验证：
 *   1. 3 个节点、每节点 2 个接口
 *   2. 每条链路的对端接口/对端节点正确
 *   3. dump_graph 打印完整拓扑
 */
#include "graph.h"
#include <stdio.h>
#include <string.h>

/*
 * check —— 打印并累计一条断言结果
 * @return : 0 = 通过，1 = 失败（供 fails 计数器累加）
 */
static int check(const char *name, int cond)
{
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    return cond ? 0 : 1;
}

/* find_intf —— 在节点上按接口名线性查找槽位，找不到返回 NULL */
static interface_t *find_intf(const node_t *n, const char *if_name)
{
    for (int i = 0; i < n->intf_count; i++)
        if (strcmp(n->intf[i]->if_name, if_name) == 0)
            return n->intf[i];
    return NULL;
}

/*
 * build_first_topology —— 按课程截图建最小三路由器三角拓扑
 *
 * 三条链路 cost 全取 1（跳数最简情形）；节点入图顺序即 nodes[] 下标
 * 顺序（R0=0, R1=1, R2=2），main 里的断言依赖这一点。
 */
static graph_t *build_first_topology(void)
{
    graph_t *topo = create_new_graph("Minimal 3-Router Triangle");

    node_t *R0 = create_graph_node(topo, "R0");
    node_t *R1 = create_graph_node(topo, "R1");
    node_t *R2 = create_graph_node(topo, "R2");

    create_graph_link(R0, R1, "eth0/0", "eth0/1", 1);
    create_graph_link(R1, R2, "eth0/2", "eth0/3", 1);
    create_graph_link(R0, R2, "eth0/4", "eth0/5", 1);

    return topo;
}

int main(void)
{
    int fails = 0;

    graph_t *topo = build_first_topology();
    if (!topo) {
        puts("create_new_graph failed");
        return 1;
    }

    puts("topology basics:");
    fails += check("node count == 3", topo->node_count == 3);

    node_t *R0 = topo->nodes[0];
    node_t *R1 = topo->nodes[1];
    node_t *R2 = topo->nodes[2];
    fails += check("R0 has 2 intf", R0->intf_count == 2);
    fails += check("R1 has 2 intf", R1->intf_count == 2);
    fails += check("R2 has 2 intf", R2->intf_count == 2);

    puts("link endpoints:");
    interface_t *e00 = find_intf(R0, "eth0/0");
    interface_t *e04 = find_intf(R0, "eth0/4");
    interface_t *e02 = find_intf(R1, "eth0/2");
    fails += check("R0 eth0/0 exists", e00 != NULL);
    fails += check("R0 eth0/0 -> R1 eth0/1",
                   e00 && get_nbr_node(e00) == R1 &&
                   strcmp(intf_remote_end(e00)->if_name, "eth0/1") == 0);
    fails += check("R0 eth0/4 -> R2 eth0/5",
                   e04 && get_nbr_node(e04) == R2 &&
                   strcmp(intf_remote_end(e04)->if_name, "eth0/5") == 0);
    fails += check("R1 eth0/2 -> R2 eth0/3",
                   e02 && get_nbr_node(e02) == R2 &&
                   strcmp(intf_remote_end(e02)->if_name, "eth0/3") == 0);

    puts("dump:");
    dump_graph(topo);

    destroy_graph(topo);

    if (fails == 0)
        puts("ALL TESTS PASSED");
    return fails ? 1 : 0;
}
