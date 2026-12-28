/*
 * graph.c —— 网络拓扑图实现
 *
 * 数据结构定义与所有权规则见 graph.h，这里只记录实现层的约定：
 *
 * 内存布局：
 *   graph_t.nodes[]     节点指针数组（定长上限 MAX_NODES）
 *   node_t.intf[]       接口指针数组，指向所属 link 内嵌的 interface_t
 *   link_t              一次 malloc，内嵌两端 interface_t
 *
 * 实现要点：
 *   - 一律 calloc 分配：nodes[]/intf[] 指针槽位清零，node_count/
 *     intf_count 从 0 开始，省掉手工 memset。
 *     （calloc 分配内存时会自动把所有字节初始化为 0，而 memset
 *     常用来手动给已分配的内存填 0，所以如果用 calloc 申请并直接
 *     要零初始化的内存，确实可以省去后面再调用 memset 清零的步骤，
 *     不过 memset 还能做其他值的批量填充，适用场景比 calloc 的
 *     自动清零更广。）
 *   - 所有字符串经 str_copy() 定界拷贝，保证 '\0' 收尾、绝不溢出；
 *   - 建链即建立全部双向引用（intf.att_node 回指节点、intf.link 指向
 *     链路、节点槽位记录接口指针），之后不再需要"补挂"步骤；
 *   - 本文件不打印错误、不设 errno：失败一律返回 NULL，由调用方判空
 *     （与 graph.h 的错误约定一致）。
 *
 * 释放顺序（destroy_graph）：按节点扫接口，遇到 link 的 intf1 侧就整条
 * 释放（每条 link 恰好被一个节点的 intf1 指向，不会 double free），
 * 再释放节点和图。
 */
#include "graph.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * str_copy —— 有界字符串拷贝
 *
 * 用 snprintf 而不是 strncpy：
 *   - strncpy 在 src 超长时不补 '\0'，且会用 '\0' 填满整个 dst（浪费）；
 *   - snprintf 永远保证 dst 以 '\0' 收尾（dstsz > 0 时）。
 * src 为 NULL 时按空串处理，调用方无需特判。
 */
static void str_copy(char *dst, size_t dstsz, const char *src)
{
    snprintf(dst, dstsz, "%s", src ? src : "");
}

/*
 * create_new_graph —— 创建一张空拓扑
 *
 * calloc 之后 topology_name 之外的所有字段天然为 0/NULL，
 * 只需拷贝拓扑名即可返回。
 *
 * 写法 sizeof *g（不写 sizeof(graph_t)）：
 *   优点：
 *     - 不用重复写结构体名字，不容易出现类型不匹配；
 *     - 修改类型的时候，只改左边一处，不容易漏改；
 *     - sizeof *g 是编译期运算，不会真的解引用，就算 g 还没赋值
 *       也安全。
 *   缺点：
 *     - 对新手不直观，第一眼不容易看懂；
 *     - 阅读者需要反应一下：g 刚刚声明，已经在作用域里了。
 *   对比 sizeof(*g) 与 sizeof(graph_t)：
 *     - sizeof(*g)：简洁、不容易写错；
 *     - sizeof(graph_t)：直白，可读性更强。
 *   工程上两种都合法，看团队规范：追求健壮、减少类型不一致就优先
 *   前者；追求一眼看懂就写后者。
 */
graph_t *create_new_graph(const char *topo_name)
{
    graph_t *g = calloc(1, sizeof *g);
    if (!g)
        return NULL;
    str_copy(g->topology_name, sizeof g->topology_name, topo_name);
    return g;
}

/*
 * create_graph_node —— 向拓扑中加入一台路由器
 *
 * 失败路径：topo 为 NULL 或节点数已达 MAX_NODES（定长数组不扩容）。
 * 新节点intf槽位全 NULL、intf_count 为 0（calloc 保证）。
 */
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

/*
 * create_graph_link —— 在 node1 与 node2 之间连一根网线
 *
 * 接线四步（顺序无关，但必须全做）：
 *   1. malloc 一条 link_t，两端接口本体随之内嵌分配；
 *   2. 给两端接口命名，att_node 回指各自节点，link 指回自身；
 *   3. 记录 cost；
 *   4. 两端各占节点一个接口槽位。
 *
 * 失败路径：节点为 NULL 或任一节点槽位已满；此时不产生任何分配，
 * 调用方无需清理。成功后接口生命周期归 link 所有，禁止单独 free。
 */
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

/*
 * intf_remote_end —— 取链路对端接口
 *
 * 用指针同一性判断本端是 intf1 还是 intf2，返回另一端；
 * 空闲接口（link == NULL）返回 NULL。
 */
interface_t *intf_remote_end(const interface_t *intf)
{
    if (!intf || !intf->link)
        return NULL;
    link_t *l = intf->link;
    return (intf == &l->intf1) ? &l->intf2 : &l->intf1;
}

/*
 * get_nbr_node —— 取链路对端的邻居路由器
 *
 * 就是 intf_remote_end() + att_node 的组合，空闲接口返回 NULL。
 */
node_t *get_nbr_node(const interface_t *intf)
{
    interface_t *remote = intf_remote_end(intf);
    return remote ? remote->att_node : NULL;
}

/*
 * destroy_graph —— 销毁整张拓扑
 *
 * 关键判断 `intf == &intf->link->intf1`：一条 link 被两端节点的
 * 槽位各指一次，只在 intf1 那一侧 free，保证每条 link 恰好 free
 * 一次，两端接口随 link 一并释放。节点本体和图本体随后释放。
 * 传 NULL 是合法空操作。
 */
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

/*
 * dump_graph —— 向 stdout 打印整张拓扑
 *
 * 输出格式（与 testapp 的实际打印一致）：
 *   Topology Name: Minimal 3-Router Triangle
 *   Node R0
 *     Local Interface eth0/0 --> Nbr Node R1, Remote Intf eth0/1, cost = 1
 *     Local Interface eth0/4 --> Nbr Node R2, Remote Intf eth0/5, cost = 1
 *
 * 空闲接口打印 "(idle)"，便于调试半建成的拓扑。
 */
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
