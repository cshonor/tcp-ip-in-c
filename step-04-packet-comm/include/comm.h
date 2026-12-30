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

#endif /* COMM_H */
