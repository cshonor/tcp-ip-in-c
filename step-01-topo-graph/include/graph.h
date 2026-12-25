#ifndef GRAPH_H
#define GRAPH_H

/*
 * graph.h —— 网络拓扑图（Generic Graph Construction）
 *
 * 把真实物理世界组织成数据结构（对应课程 graph.h/graph.c/testapp.c）：
 * 路由器是节点（node_t），网线两端的水晶头是接口（interface_t），
 * 一根网线是一条链路（link_t），整张网络是一张拓扑图（graph_t）。
 *
 * 内存布局（所有权关系）：
 *
 *   graph_t                node_t               link_t（一次 malloc）
 *   +--------------+       +--------------+     +------------------------+
 *   | topology_name|       | node_name    |     | intf1 (interface_t)    |
 *   | nodes[32] ---|------>| intf[10] ----|---->|   if_name              |
 *   | node_count   |       | intf_count   |     |   att_node --(回指)---+ |--> node_t
 *   +--------------+       +--------------+     |   link ------(指向)--+ ||
 *                                               +----------------------|-+|
 *                                               | intf2 (interface_t)  | |
 *                                               +----------------------|-+|
 *                                               | cost                 | |
 *                                               +----------------------|-+|
 *                                                                      | |
 *   intf[i].link ------------------------------------------------------+ |
 *   intf1.att_node ------------------------------------------------------+
 *
 * 所有权规则（谁 malloc 谁 free）：
 *   - nodes[] / intf[] 数组里只存【指针】，不拥有本体；
 *   - 节点本体由 create_graph_node() 分配，随 destroy_graph() 释放；
 *   - 接口本体【按值嵌入】link_t 内部，随 link 一起 malloc/free，
 *     不允许单独 free 一个 interface_t（否则 double free）。
 *
 * 错误约定：指针型返回值，成功返回对象指针，失败返回 NULL；
 *           本库不抛异常、不设 errno，调用方自行判空。
 */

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
    char     if_name[IF_NAME_SIZE]; /* 接口名，如 "eth0/0"，建链时拷贝 */
    node_t  *att_node;              /* 所属节点（回指），attach node */
    link_t  *link;                  /* 挂着的链路；NULL = 空闲接口 */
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
    char         node_name[NODE_NAME_SIZE];   /* 节点名，如 "R0" */
    interface_t *intf[MAX_INTF_PER_NODE];     /* 接口槽位（仅指针） */
    int          intf_count;                  /* 已占用槽位数 */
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

/* -------------------------------- 打印 --------------------------------- */

/*
 * dump_graph —— 向 stdout 打印整张拓扑
 *
 * 格式示例（与实际输出一致）：
 *   Topology Name: Minimal 3-Router Triangle
 *   Node R0
 *     Local Interface eth0/0 --> Nbr Node R1, Remote Intf eth0/1, cost = 1
 *     Local Interface eth0/4 --> Nbr Node R2, Remote Intf eth0/5, cost = 1
 */
void dump_graph(const graph_t *topo);

#endif /* GRAPH_H */
