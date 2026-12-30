#ifndef COMM_H
#define COMM_H

/*
 * comm.h —— 数据包收发框架：让字节流沿拓扑图的边流动
 *
 * 定位（对应 step-04 README）：
 *   类比 OSI 物理层 + 数据链路层的发送侧。本层不知道包里装的是
 *   什么（没有以太头/IP 头的概念，pkt 是不透明字节串），只保证
 *   "pkt 从出发接口沿 link_t 到达对端接口，对端节点的
 *   pkt_receive 被调用"。
 *
 * 模型：同步调用——send_pkt_out 直接调用对端的 pkt_receive，
 * 返回时对端已处理完这个包。真实网卡是异步的（包在网线上飞时
 * 发送方早返回了），异步化（包队列 + 收包线程）留作将来。
 *
 * 缓冲区归属：调用方拥有 pkt，pkt_receive 承诺只读——
 * 同步模型下无需拷贝，发包方发完可以继续复用/释放缓冲区。
 */

#include "graph.h"
#include <stdio.h>

/*
 * send_pkt_out —— 节点从外出接口 intf 把 pkt（pkt_size 字节）发出去
 *
 * 沿 intf 挂着的 link_t 找到对端接口，调用对端节点的 pkt_receive。
 *
 * @return : 实际发送的字节数（== pkt_size）；失败返回负值：
 *           pkt/intf 为 NULL，或接口空闲（未接线）——
 *           往空气里发包是协议层的 bug，必须暴露
 */
int send_pkt_out(char *pkt, unsigned int pkt_size, interface_t *intf);

/*
 * pkt_receive —— 接口 intf 收到对端发来的 pkt，交给所属节点 node
 *
 * 本步只做一件事：打日志（哪个节点、哪个口、多少字节、从哪来的）。
 * 协议分发（看 EtherType，0806 给 ARP、0800 给 IP）是 Step 5+ 的事。
 *
 * @return : 0 成功，负值失败
 */
int pkt_receive(node_t *node, interface_t *intf,
                char *pkt, unsigned int pkt_size);

/*
 * send_pkt_flood —— 节点把 pkt 从所有已接线的接口各发一份（泛洪）
 *
 * ARP 请求、STP BPDU 都靠它；对应图论里 BFS 的第一圈展开。
 * 只泛到直接邻居（一跳）；跨跳泛洪的防环是协议层的职责。
 *
 * @return : 成功发出的份数（== 已接线接口数）；node/pkt 为 NULL 返回负值
 */
int send_pkt_flood(node_t *node, char *pkt, unsigned int pkt_size);

/*
 * comm_set_log —— 重定向收包日志流（默认 stdout）
 *
 * 测试把它指到 tmpfile 就能断言"包到了对端"；传 NULL 恢复默认。
 * 单线程模型下的测试仪表，不是协议语义的一部分。
 */
void comm_set_log(FILE *out);

/* ------------------- 异步路径：RX 环 + 显式泵 --------------------
 *
 * 同步 API 返回时包已被对端处理完；真实网卡是异步的：发包只是把
 * 帧塞进对端网卡的 RX 环（DMA），对端协议栈什么时候收是它自己的
 * 事。这里用"RX 环 + 显式泵"复现这个语义——**不用线程**：
 *
 *   - send_*_async 只把包【拷贝】进接收节点的 RX 环就返回
 *    （所有权转移，调用方缓冲区立刻可复用——这是与同步路径的
 *     本质区别，异步必须拷贝）；
 *   - comm_pump(node) 把该节点环里积压的包逐个交付 pkt_receive，
 *     对应驱动里 NAPI poll / DPDK rte_eth_rx_burst。
 *
 * 单线程、无锁、时序完全确定——测试可以断言"泵之前没收到，
 * 泵之后收到了"。这正是 DPDK/内核旁路的轮询模型：不要中断，
 * 不要收包线程，应用自己决定什么时候收。
 *
 * 环满直接丢包（tail drop），返回负值——真 NIC 就这么干。
 */
#define COMM_RX_RING_SIZE 64    /* 每节点 RX 环槽数（用一槽判满，可用 63） */
#define COMM_MAX_PKT_SIZE 1518  /* 以太网帧上限（不含 VLAN tag） */

/*
 * send_pkt_out_async —— 异步发包：拷贝进对端 RX 环即返回
 *
 * @return : 入队字节数（== pkt_size）；负值 = 失败
 *          （未接线 / 超 MTU / 对端环满被 tail drop）
 */
int send_pkt_out_async(const char *pkt, unsigned int pkt_size,
                       interface_t *intf);

/* send_pkt_flood_async —— 异步泛洪：每个已接线口各入队一份 */
int send_pkt_flood_async(node_t *node, const char *pkt,
                         unsigned int pkt_size);

/*
 * comm_pump —— 收包泵：把 node 的 RX 环里积压的包逐个交付 pkt_receive
 *
 * @return : 本轮回送的包数（0 = 环空）
 */
unsigned int comm_pump(node_t *node);

#endif /* COMM_H */
