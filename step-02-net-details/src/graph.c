/*
 * graph.c —— 网络拓扑图实现（Step 2 版：dump 带网络属性）
 *
 * 数据结构定义与所有权规则见 graph.h。拓扑的建/拆/遍历与 Step 1
 * 完全一致——网络属性按值嵌入宿主结构体，calloc 清零后 is_set 标志
 * 天然为 false（未配置），不需要额外的初始化或释放路径。
 *
 * 本文件只保留拓扑操作；地址解析、配置/查询 API 在 net.c。
 *
 * 实现要点：
 *   - 一律 calloc 分配：指针槽位与 is_set 标志自动清零；
 *   - 所有字符串经 str_copy() 定界拷贝，保证 '\0' 收尾、绝不溢出；
 *   - 建链即建立全部双向引用，之后不再需要"补挂"步骤；
 *   - 失败一律返回 NULL，由调用方判空，本文件不打印错误、不设 errno。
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
 * 新节点 intf 槽位全 NULL、intf_count 为 0（calloc 保证）；
 * node_net_props 由 init_node_net_props() 显式初始化（不依赖 calloc
 * 暗零——"全零=未配置"的语义只挂在那一个函数上，见 net.h）。
 */
node_t *create_graph_node(graph_t *topo, const char *node_name)
{
    if (!topo || topo->node_count >= MAX_NODES)
        return NULL;
    node_t *n = calloc(1, sizeof *n);
    if (!n)
        return NULL;
    init_node_net_props(&n->node_net_props);
    str_copy(n->node_name, sizeof n->node_name, node_name);
    topo->nodes[topo->node_count++] = n;
    return n;
}

/*
 * auto_assign_mac —— 链路创建时给接口"烧录"MAC
 *
 * 真实网卡的 MAC 出厂烧死，不用谁去配；模拟器里每搭一张拓扑
 * 就手动配 6 字节 MAC 纯属苦役，所以链路创建时自动生成——
 * 这就是我们的"出厂烧录"。
 *
 * 生成规则：
 *   首字节 0x02——IEEE 802 的 locally administered 位（U/L=1）
 *   置位，明说"这是本地分配的模拟地址，不是任何真实厂商的 OUI"；
 *   其余 5 字节取 FNV-1a("节点名/接口名") 的散列——同一拓扑同一
 *   接口每次构建结果一致（测试可复现、dump 可比对），不同接口
 *   几乎不撞。
 * intf_set_mac() 仍可覆盖（相当于"换了一张网卡"）。
 */
static void auto_assign_mac(interface_t *intf)
{
    char key[NODE_NAME_SIZE + IF_NAME_SIZE + 2];
    snprintf(key, sizeof key, "%s/%s",
             intf->att_node->node_name, intf->if_name);

    uint32_t h = 2166136261u;                 /* FNV-1a offset basis */
    for (const char *p = key; *p; p++) {
        h ^= (unsigned char)*p;
        h *= 16777619u;                       /* FNV prime */
    }

    unsigned char *mac = intf->intf_net_props.mac_addr;
    mac[0] = 0x02;                            /* U/L=1：本地管理地址 */
    mac[1] = 0x00;
    mac[2] = 0x5E;
    mac[3] = (unsigned char)(h >> 16);
    mac[4] = (unsigned char)(h >> 8);
    mac[5] = (unsigned char)h;
    intf->intf_net_props.is_mac_set = true;
}

/*
 * create_graph_link —— 在 node1 与 node2 之间连一根网线
 *
 * 接线四步（顺序无关，但必须全做）：
 *   1. malloc 一条 link_t，两端接口本体随之内嵌分配；
 *   2. 给两端接口命名，att_node 回指各自节点，link 指回自身；
 *   3. 记录 cost；
 *   4. 两端各占节点一个接口槽位。
 * 附赠一步：两端接口自动"烧录"MAC（auto_assign_mac），
 * 模拟网卡出厂；不想要可用 intf_set_mac 覆盖。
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
    init_intf_net_props(&l->intf1.intf_net_props);

    str_copy(l->intf2.if_name, IF_NAME_SIZE, if2_name);
    l->intf2.att_node = node2;
    l->intf2.link     = l;
    init_intf_net_props(&l->intf2.intf_net_props);

    l->cost = cost;

    node1->intf[node1->intf_count++] = &l->intf1;
    node2->intf[node2->intf_count++] = &l->intf2;

    /* att_node 就位后（生成要用节点名），两端"烧录"MAC */
    auto_assign_mac(&l->intf1);
    auto_assign_mac(&l->intf2);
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
 * node_get_intf_by_name —— 按名字线性扫槽位
 *
 * 槽位数上限 MAX_INTF_PER_NODE（10），线性扫足够；
 * 接口更多时才值得换哈希表。
 */
interface_t *node_get_intf_by_name(const node_t *node, const char *if_name)
{
    if (!node || !if_name)
        return NULL;
    for (int i = 0; i < node->intf_count; i++)
        if (strcmp(node->intf[i]->if_name, if_name) == 0)
            return node->intf[i];
    return NULL;
}

/* graph_get_node_by_name —— 按名字线性扫 nodes[]，同上不赘述 */
node_t *graph_get_node_by_name(const graph_t *topo, const char *node_name)
{
    if (!topo || !node_name)
        return NULL;
    for (int i = 0; i < topo->node_count; i++)
        if (strcmp(topo->nodes[i]->node_name, node_name) == 0)
            return topo->nodes[i];
    return NULL;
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
 * dump_intf_props —— 打印一个接口的网络属性部分
 *
 * 两组属性都没配时打印 "(unassigned)"；只配了一组就只显示一组。
 * 输出形如 "(MAC: 00:11:22:33:44:50, IP: 10.1.1.1/24)"。
 */
static void dump_intf_props(const interface_t *intf, FILE *out)
{
    const intf_net_props_t *p = &intf->intf_net_props;

    if (!p->is_mac_set && !p->is_ipaddr_set) {
        fprintf(out, " (unassigned)");
        return;
    }
    fprintf(out, " (");
    if (p->is_mac_set) {
        char mac_buf[18];
        mac_format(p->mac_addr, mac_buf, sizeof mac_buf);
        fprintf(out, "MAC: %s", mac_buf);
    }
    if (p->is_ipaddr_set) {
        char ip_buf[16];
        ip_format(p->ip_addr, ip_buf, sizeof ip_buf);
        fprintf(out, "%sIP: %s/%u", p->is_mac_set ? ", " : "",
                ip_buf, p->mask);
    }
    fputc(')', out);
}

/*
 * dump_intf —— 打印单个接口（属性 + 邻居行）
 *
 * 输出两行（带缩进，供 dump_node / CLI 单接口视图复用）：
 *   Local Interface eth0/0 (MAC: 00:11:22:33:44:50, IP: 10.1.1.1/24)
 *     --> Nbr Node R1, Remote Intf eth0/1, cost = 1
 */
void dump_intf(const interface_t *intf, FILE *out)
{
    if (!intf || !out)
        return;
    const interface_t *remote = intf_remote_end(intf);
    fprintf(out, "  Local Interface %s", intf->if_name);
    dump_intf_props(intf, out);
    if (remote)
        fprintf(out, "\n    --> Nbr Node %s, Remote Intf %s, cost = %u",
                remote->att_node->node_name, remote->if_name,
                intf->link->cost);
    else
        fprintf(out, " (idle)");
    fputc('\n', out);
}

/*
 * dump_node —— 打印单个节点（回环 + 全部接口）
 *
 * 未配置回环打印 "(Loopback: unset)"。
 */
void dump_node(const node_t *node, FILE *out)
{
    if (!node || !out)
        return;
    fprintf(out, "Node %s", node->node_name);
    if (node->node_net_props.is_lb_addr_set) {
        char ip_buf[16];
        ip_format(node->node_net_props.lb_addr, ip_buf, sizeof ip_buf);
        fprintf(out, " (Loopback: %s/32)", ip_buf);
    } else {
        fprintf(out, " (Loopback: unset)");
    }
    fputc('\n', out);
    for (int j = 0; j < node->intf_count; j++)
        dump_intf(node->intf[j], out);
}

/*
 * dump_graph —— 打印整张拓扑（含网络属性）
 *
 * 输出格式（与 testapp 的实际打印一致）：
 *   Topology Name: Minimal 3-Router Triangle
 *   Node R0 (Loopback: 122.1.1.1/32)
 *     Local Interface eth0/0 (MAC: 00:11:22:33:44:50, IP: 10.1.1.1/24)
 *       --> Nbr Node R1, Remote Intf eth0/1, cost = 1
 *
 * MAC/IP 都没配的接口打印 "(unassigned)"；空闲接口打印 "(idle)"，
 * 便于调试半建成的拓扑。out 为输出流：交互时传 stdout，
 * 测试时传内存文件（tmpfile），输出重定向不碰全局状态。
 */
void dump_graph(const graph_t *topo, FILE *out)
{
    if (!topo || !out)
        return;
    fprintf(out, "Topology Name: %s\n", topo->topology_name);
    for (int i = 0; i < topo->node_count; i++)
        dump_node(topo->nodes[i], out);
}
