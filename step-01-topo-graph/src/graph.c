/*
 * graph.c —— 网络拓扑图实现
 *
 * 内存布局：
 *   graph_t.nodes[]     节点指针数组（定长上限 MAX_NODES）
 *   node_t.intf[]       接口指针数组，指向所属 link 内嵌的 interface_t
 *   link_t              一次 malloc，内嵌两端 interface_t
 *
 * 释放顺序：按节点扫接口，遇到 link 的 intf1 侧就整条释放（每条 link
 * 恰好被一个节点的 intf1 指向，不会 double free），再释放节点和图。
 */
#include "graph.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void str_copy(char *dst, size_t dstsz, const char *src)
{
    snprintf(dst, dstsz, "%s", src ? src : "");
}

graph_t *create_new_graph(const char *topo_name)
{
    graph_t *g = calloc(1, sizeof *g);
    if (!g)
        return NULL;
    str_copy(g->topology_name, sizeof g->topology_name, topo_name);
    return g;
}

node_t *create_graph_node(graph_t *topo, const char *node_name)
{
    if (!topo || topo->node_count >= MAX_NODES)
        return NULL;
    node_t *n = calloc(1, sizeof *n);
    if (!n)
        return NULL;
    str_copy(n->node_name, sizeof n->node_name, node_name);
    topo->nodes[topo->node_count++] = n;
    return n;
}

link_t *create_graph_link(node_t *node1, node_t *node2,
                          const char *if1_name, const char *if2_name,
                          unsigned int cost)
{
    if (!node1 || !node2 ||
        node1->intf_count >= MAX_INTF_PER_NODE ||
        node2->intf_count >= MAX_INTF_PER_NODE)
        return NULL;

    link_t *l = calloc(1, sizeof *l);
    if (!l)
        return NULL;

    str_copy(l->intf1.if_name, IF_NAME_SIZE, if1_name);
    l->intf1.att_node = node1;
    l->intf1.link     = l;

    str_copy(l->intf2.if_name, IF_NAME_SIZE, if2_name);
    l->intf2.att_node = node2;
    l->intf2.link     = l;

    l->cost = cost;

    node1->intf[node1->intf_count++] = &l->intf1;
    node2->intf[node2->intf_count++] = &l->intf2;
    return l;
}

interface_t *intf_remote_end(const interface_t *intf)
{
    if (!intf || !intf->link)
        return NULL;
    link_t *l = intf->link;
    return (intf == &l->intf1) ? &l->intf2 : &l->intf1;
}

node_t *get_nbr_node(const interface_t *intf)
{
    interface_t *remote = intf_remote_end(intf);
    return remote ? remote->att_node : NULL;
}

void destroy_graph(graph_t *topo)
{
    if (!topo)
        return;
    for (int i = 0; i < topo->node_count; i++) {
        node_t *n = topo->nodes[i];
        for (int j = 0; j < n->intf_count; j++) {
            interface_t *intf = n->intf[j];
            if (intf && intf->link && intf == &intf->link->intf1)
                free(intf->link);
        }
        free(n);
    }
    free(topo);
}

void dump_graph(const graph_t *topo)
{
    if (!topo)
        return;
    printf("Topology Name: %s\n", topo->topology_name);
    for (int i = 0; i < topo->node_count; i++) {
        const node_t *n = topo->nodes[i];
        printf("Node %s\n", n->node_name);
        for (int j = 0; j < n->intf_count; j++) {
            const interface_t *intf   = n->intf[j];
            const interface_t *remote = intf_remote_end(intf);
            printf("  Local Interface %s", intf->if_name);
            if (remote)
                printf(" --> Nbr Node %s, Remote Intf %s, cost = %u",
                       remote->att_node->node_name, remote->if_name,
                       intf->link->cost);
            else
                printf(" (idle)");
            putchar('\n');
        }
    }
}
