/*
 * comm.c —— 数据包收发框架实现
 *
 * 三个 API 的全部复杂度来自图结构的遍历：
 *   send_pkt_out  = 沿一条边走一步（有向：本端 → 对端）
 *   send_pkt_flood = 沿一个顶点的所有边各走一步（BFS 第一圈）
 *   pkt_receive   = 边的终点落点，本步只打日志
 */
#include "comm.h"
#include <string.h>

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

/* ------------------- 异步路径：RX 环 + 显式泵 --------------------
 *
 * 每个节点一个 RX 环（对应 NIC 的接收描述符环）。环按 node* 注册，
 * 惰性创建——节点不用改结构，comm 层自己记账。
 *
 * 环的经典实现：head == tail 为空；(tail + 1) % SIZE == head 为满
 * （牺牲一个槽换"满/空"判定的无歧义）。
 */
typedef struct {
    interface_t *in_intf;                  /* 从哪个口进来的 */
    unsigned int size;
    char         data[COMM_MAX_PKT_SIZE];  /* 包体拷贝（所有权已转移） */
} rx_slot_t;

typedef struct {
    node_t     *node;
    unsigned    head;                      /* 下一个待收槽 */
    unsigned    tail;                      /* 下一个空槽 */
    rx_slot_t   slot[COMM_RX_RING_SIZE];
} rx_ring_t;

static rx_ring_t rx_rings[MAX_NODES];      /* node* → 环 的注册表 */

/* ring_of —— 查节点的环；没见过就占一个空位注册（惰性创建） */
static rx_ring_t *ring_of(node_t *node)
{
    for (int i = 0; i < MAX_NODES; i++) {
        if (rx_rings[i].node == node)
            return &rx_rings[i];
        if (!rx_rings[i].node) {
            rx_rings[i].node = node;
            rx_rings[i].head = rx_rings[i].tail = 0;
            return &rx_rings[i];
        }
    }
    return NULL;
}

int send_pkt_out_async(const char *pkt, unsigned int pkt_size,
                       interface_t *intf)
{
    if (!pkt || !intf)
        return -1;
    if (pkt_size > COMM_MAX_PKT_SIZE)
        return -1;                         /* 超 MTU：本层不分片 */

    interface_t *remote = intf_remote_end(intf);
    if (!remote)
        return -1;                         /* 空闲口 */

    rx_ring_t *r = ring_of(remote->att_node);
    if (!r)
        return -1;

    unsigned next = (r->tail + 1) % COMM_RX_RING_SIZE;
    if (next == r->head)
        return -1;                         /* 环满：tail drop */

    /* 拷贝入环——异步路径的所有权转移点就这里 */
    rx_slot_t *s = &r->slot[r->tail];
    s->in_intf = remote;
    s->size    = pkt_size;
    memcpy(s->data, pkt, pkt_size);
    r->tail = next;
    return (int)pkt_size;
}

int send_pkt_flood_async(node_t *node, const char *pkt,
                         unsigned int pkt_size)
{
    if (!node || !pkt)
        return -1;

    int sent = 0;
    for (int i = 0; i < MAX_INTF_PER_NODE; i++) {
        interface_t *intf = node->intf[i];
        if (!intf || !intf->link)
            continue;
        if (send_pkt_out_async(pkt, pkt_size, intf) > 0)
            sent++;
    }
    return sent;
}

unsigned int comm_pump(node_t *node)
{
    if (!node)
        return 0;
    rx_ring_t *r = ring_of(node);
    if (!r)
        return 0;

    unsigned n = 0;
    while (r->head != r->tail) {
        rx_slot_t *s = &r->slot[r->head];
        pkt_receive(node, s->in_intf, s->data, s->size);
        r->head = (r->head + 1) % COMM_RX_RING_SIZE;
        n++;
    }
    return n;
}
