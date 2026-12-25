#ifndef GRAPH_H
#define GRAPH_H

/*
 * graph.h —— 网络拓扑图（Generic Graph Construction）
 *
 * 把真实物理世界组织成数据结构（对应课程 graph.h/graph.c/testapp.c）：
 *
 *   graph_t            拓扑，挂一组 node_t
 *   node_t             路由器（R0/R1/R2），挂一组 interface_t
 *   interface_t        接口（eth0/0 ... eth0/5），归属一个 node，
 *                      通过 link 指向对端
 *   link_t             物理链路 = 一对 interface_t + cost
 *
 *        R0 eth0/0 ----link---- eth0/1 R1
 *
 * 错误约定：失败返回 NULL，成功返回对象指针。
 */

#define TOPO_NAME_SIZE    32
#define NODE_NAME_SIZE    16
#define IF_NAME_SIZE      16
#define MAX_NODES         32
#define MAX_INTF_PER_NODE 10

typedef struct node node_t;
typedef struct link link_t;

typedef struct interface {
    char     if_name[IF_NAME_SIZE];
    node_t  *att_node;   /* 所属节点 */
    link_t  *link;       /* 挂着的链路，NULL = 空闲接口 */
} interface_t;

struct link {
    interface_t  intf1;
    interface_t  intf2;
    unsigned int cost;
};

struct node {
    char         node_name[NODE_NAME_SIZE];
    interface_t *intf[MAX_INTF_PER_NODE];
    int          intf_count;
};

typedef struct graph {
    char    topology_name[TOPO_NAME_SIZE];
    node_t *nodes[MAX_NODES];
    int     node_count;
} graph_t;

/* 建/拆 */
graph_t *create_new_graph(const char *topo_name);
node_t  *create_graph_node(graph_t *topo, const char *node_name);
link_t  *create_graph_link(node_t *node1, node_t *node2,
                           const char *if1_name, const char *if2_name,
                           unsigned int cost);
void     destroy_graph(graph_t *topo);

/* 查询 */
interface_t *intf_remote_end(const interface_t *intf);  /* 链路对端接口 */
node_t      *get_nbr_node(const interface_t *intf);     /* 链路对端节点 */

/* 打印整张拓扑 */
void dump_graph(const graph_t *topo);

#endif /* GRAPH_H */
