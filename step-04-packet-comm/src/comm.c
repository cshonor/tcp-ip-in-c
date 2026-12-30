/*
 * comm.c —— 数据包收发框架实现
 *
 * 三个 API 的全部复杂度来自图结构的遍历：
 *   send_pkt_out  = 沿一条边走一步（有向：本端 → 对端）
 *   send_pkt_flood = 沿一个顶点的所有边各走一步（BFS 第一圈）
 *   pkt_receive   = 边的终点落点，本步只打日志
 */
#include "comm.h"

static FILE *comm_log; /* NULL = stdout */

void comm_set_log(FILE *out)
{
    comm_log = out;
}

int pkt_receive(node_t *node, interface_t *intf,
                char *pkt, unsigned int pkt_size)
{
    (void)pkt; /* 本步不解析包内容：pkt 是不透明字节串 */
    if (!node || !intf)
        return -1;

    FILE *out = comm_log ? comm_log : stdout;
    /* 发送侧接口 = 本接口（收端）沿链路回看过去的对端 */
    interface_t *peer = intf_remote_end(intf);
    if (peer && peer->att_node)
        fprintf(out, "Node %s received %uB on %s from %s/%s\n",
                node->node_name, pkt_size, intf->if_name,
                peer->att_node->node_name, peer->if_name);
    else
        fprintf(out, "Node %s received %uB on %s\n",
                node->node_name, pkt_size, intf->if_name);
    return 0;
}

int send_pkt_out(char *pkt, unsigned int pkt_size, interface_t *intf)
{
    if (!pkt || !intf)
        return -1;

    interface_t *remote = intf_remote_end(intf);
    if (!remote)
        return -1; /* 空闲口：往空气里发包，协议层的 bug，必须暴露 */

    if (pkt_receive(remote->att_node, remote, pkt, pkt_size) < 0)
        return -1;
    return (int)pkt_size;
}

int send_pkt_flood(node_t *node, char *pkt, unsigned int pkt_size)
{
    if (!node || !pkt)
        return -1;

    int sent = 0;
    /* 槽位表可能有空洞，逐槽检查；没接线的口不存在"对端"，跳过 */
    for (int i = 0; i < MAX_INTF_PER_NODE; i++) {
        interface_t *intf = node->intf[i];
        if (!intf || !intf->link)
            continue;
        if (send_pkt_out(pkt, pkt_size, intf) > 0)
            sent++;
    }
    return sent;
}
