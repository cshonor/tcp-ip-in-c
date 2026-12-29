/*
 * net.c —— 网络属性实现：地址解析/格式化、网段运算、配置与查询
 *
 * 存储约定（graph.h 的设计决策）：
 *   IP 存 uint32_t，第一个点分十进制段在最高字节——192.168.1.1 存为
 *   0xC0A80101。这个值就是大端（网络字节序）排列：掩码、网段、比较
 *   都直接在值上做位运算；将来填报文头时按 4 字节大端写出即可。
 *
 * 解析全部手写，不用 inet_pton / sscanf：
 *   点分十进制和冒号十六进制的解析是纯位运算+状态判断的练习，
 *   后面解析报文字段（以太头、IP 头）全是同款手法。
 */
#include "graph.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ------------------------- 地址解析与格式化 ---------------------------- */

/*
 * ip_parse —— 点分十进制串 → uint32_t
 *
 * 状态机很朴素：读四段，每段是 1~3 位十进制数字、值不超过 255，
 * 段间恰好一个 '.'，串必须在第四段后立即结束。
 * 拒绝的情形举例："1.2.3"（少段）、"1.2.3.4.5"（多段）、
 * "01.2.3.4"（本实现允许前导零，值合法即可）、
 * "256.1.1.1"（越界）、"1.2.3."（空段）、" 1.2.3.4"（前导空白）。
 */
bool ip_parse(const char *str, uint32_t *out)
{
    if (!str || !out)
        return false;

    uint32_t   ip = 0;
    const char *p = str;
    for (int i = 0; i < 4; i++) {
        if (!isdigit((unsigned char)*p))
            return false;                 /* 空段或非法字符 */
        unsigned int v = 0;
        while (isdigit((unsigned char)*p)) {
            v = v * 10 + (unsigned int)(*p - '0');
            if (v > 255)
                return false;             /* 段值越界 */
            p++;
        }
        ip = (ip << 8) | v;               /* 先读的段放高字节 */
        if (i < 3) {
            if (*p != '.')
                return false;             /* 段间必须是 '.' */
            p++;
        }
    }
    if (*p != '\0')
        return false;                     /* 四段后还有残余字符 */
    *out = ip;
    return true;
}

/*
 * ip_format —— uint32_t → 点分十进制串
 *
 * 取字节用移位而不是联合体/指针强转：结果与机器字节序无关，
 * 大端小端机器上输出一致。
 */
void ip_format(uint32_t ip, char *buf, size_t bufsz)
{
    snprintf(buf, bufsz, "%u.%u.%u.%u",
             (ip >> 24) & 0xFF, (ip >> 16) & 0xFF,
             (ip >> 8) & 0xFF, ip & 0xFF);
}

/* hex_val —— 单个十六进制字符转数值，非法返回 -1 */
static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/*
 * mac_parse —— "aa:bb:cc:dd:ee:ff" → 6 字节数组
 *
 * 严格要求每组恰好两位十六进制、组间恰好一个 ':'——对齐真实网卡
 * 显示格式，宽松格式（单数字、短横线分隔）留给将来需要时再加。
 */
static bool mac_parse(const char *str, unsigned char mac[MAC_ADDR_LEN])
{
    if (!str || !mac)
        return false;

    const char *p = str;
    for (int i = 0; i < MAC_ADDR_LEN; i++) {
        int hi = hex_val(p[0]);
        int lo = hex_val(p[1]);
        if (hi < 0 || lo < 0)
            return false;
        mac[i] = (unsigned char)(hi * 16 + lo);
        p += 2;
        if (i < MAC_ADDR_LEN - 1) {
            if (*p != ':')
                return false;
            p++;
        }
    }
    return *p == '\0';
}

/* mac_format —— 6 字节数组 → "aa:bb:cc:dd:ee:ff"（统一小写） */
void mac_format(const unsigned char mac[MAC_ADDR_LEN], char *buf, size_t bufsz)
{
    snprintf(buf, bufsz, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

/* ------------------------------ 网段运算 ------------------------------ */

/*
 * mask2ulong —— 前缀长度 → 掩码值
 *
 * mask 位高位置 1：24 → 0xFFFFFF00。
 * mask == 0 时单独处理：0xFFFFFFFF << 32 在 C 里是未定义行为
 * （移位量不能大于等于类型位宽），必须绕开。
 */
static uint32_t mask2ulong(unsigned char mask)
{
    return mask == 0 ? 0u : (0xFFFFFFFFu << (32 - mask));
}

/* ip_network_addr —— 网段号 = ip & 掩码（主机位清零） */
uint32_t ip_network_addr(uint32_t ip, unsigned char mask)
{
    return ip & mask2ulong(mask);
}

/* ip_broadcast_addr —— 定向广播地址 = 网段号 | 主机位全 1 */
uint32_t ip_broadcast_addr(uint32_t ip, unsigned char mask)
{
    return ip | ~mask2ulong(mask);
}

/* --------------------------- 配置 API（建图期） ------------------------ */

/*
 * node_set_loopback_addr —— 配置节点回环地址
 *
 * 先解析成功再落字段：解析失败时原配置不被破坏（不留半配置态）。
 */
bool node_set_loopback_addr(node_t *node, const char *ip)
{
    uint32_t addr;
    if (!node || !ip_parse(ip, &addr))
        return false;
    node->node_net_props.lb_addr        = addr;
    node->node_net_props.is_lb_addr_set = true;
    return true;
}

/* intf_set_mac —— 配置接口 MAC，同样先解析后落字段 */
bool intf_set_mac(interface_t *intf, const char *mac)
{
    unsigned char addr[MAC_ADDR_LEN];
    if (!intf || !mac_parse(mac, addr))
        return false;
    memcpy(intf->intf_net_props.mac_addr, addr, MAC_ADDR_LEN);
    intf->intf_net_props.is_mac_set = true;
    return true;
}

/*
 * intf_set_ip —— 配置接口 IP 与前缀长度
 *
 * 网段一致性检查：同一根链路两端必须在同一网段，否则三层不可达
 * （就像真实网线上两端配了不同网段，ARP 请求都不知道往哪发）。
 * 若对端已配 IP 且与本端不同网段，拒绝本次配置并向 stderr 告警，
 * 原配置不变。对端未配时无法检查，先行放行——等对端配置时再由
 * 对端的 intf_set_ip 检查。
 */
bool intf_set_ip(interface_t *intf, const char *ip, unsigned char mask)
{
    uint32_t addr;
    if (!intf || mask > 32 || !ip_parse(ip, &addr))
        return false;

    const interface_t *remote = intf_remote_end(intf);
    if (remote && remote->intf_net_props.is_ipaddr_set) {
        const intf_net_props_t *r = &remote->intf_net_props;
        if (r->mask != mask ||
            ip_network_addr(addr, mask) != ip_network_addr(r->ip_addr, r->mask)) {
            char local_buf[16], remote_buf[16];
            ip_format(addr, local_buf, sizeof local_buf);
            ip_format(r->ip_addr, remote_buf, sizeof remote_buf);
            fprintf(stderr,
                    "intf_set_ip: %s 配 %s/%u 与对端 %s 的 %s/%u 不同网段，拒绝\n",
                    intf->if_name, local_buf, mask,
                    remote->if_name, remote_buf, r->mask);
            return false;
        }
    }

    intf->intf_net_props.ip_addr       = addr;
    intf->intf_net_props.mask          = mask;
    intf->intf_net_props.is_ipaddr_set = true;
    return true;
}

/* --------------------------- 撤销配置（unset） ------------------------- */

/*
 * unset 只清标志位、不动字段值——字段从此"无意义"而不是"归零"，
 * 语义和 init 区分开：init 是"从未配置过"，unset 是"配置被撤销了"。
 * 对调用方可见的行为完全一致（getter 一律返回 false），
 * 但保留旧值让重配同类地址时少一次解析（直接复用字段也行）。
 */
void node_unset_loopback_addr(node_t *node)
{
    if (node)
        node->node_net_props.is_lb_addr_set = false;
}

void intf_unset_mac(interface_t *intf)
{
    if (intf)
        intf->intf_net_props.is_mac_set = false;
}

void intf_unset_ip(interface_t *intf)
{
    if (intf)
        intf->intf_net_props.is_ipaddr_set = false;
}

/* --------------------------- 查询 API（协议代码用） -------------------- */

/*
 * node_get_loopback_addr —— 查询回环地址
 *
 * "未配置"和"配成 0.0.0.0"靠 is_lb_addr_set 区分：只查标志，
 * 不看值。未配置时返回 false 且不写 *out。
 */
bool node_get_loopback_addr(const node_t *node, uint32_t *out)
{
    if (!node || !out || !node->node_net_props.is_lb_addr_set)
        return false;
    *out = node->node_net_props.lb_addr;
    return true;
}

/* intf_get_ip —— 查询接口 IP/前缀长度，输出参数可为 NULL 表示不关心 */
bool intf_get_ip(const interface_t *intf, uint32_t *ip_out,
                 unsigned char *mask_out)
{
    if (!intf || !intf->intf_net_props.is_ipaddr_set)
        return false;
    if (ip_out)
        *ip_out = intf->intf_net_props.ip_addr;
    if (mask_out)
        *mask_out = intf->intf_net_props.mask;
    return true;
}

/* intf_get_mac —— 查询接口 MAC */
bool intf_get_mac(const interface_t *intf, unsigned char mac_out[MAC_ADDR_LEN])
{
    if (!intf || !mac_out || !intf->intf_net_props.is_mac_set)
        return false;
    memcpy(mac_out, intf->intf_net_props.mac_addr, MAC_ADDR_LEN);
    return true;
}

/*
 * intf_same_subnet —— 两接口是否在同一网段
 *
 * 三点全部满足才算同网段：
 *   1. 双方都配了 IP（"不知道"不算同网段）；
 *   2. 前缀长度一致（10.1.1.1/24 与 10.1.1.2/25 不算——对掩码理解
 *      不同，广播域划分就不同）；
 *   3. 网段号相同。
 * 这正是将来 ARP 要回答的第一个问题："目标 IP 和我在同一网段吗？
 * 在就直接 ARP 它，不在就 ARP 网关。"
 */
bool intf_same_subnet(const interface_t *a, const interface_t *b)
{
    if (!a || !b)
        return false;
    const intf_net_props_t *pa = &a->intf_net_props;
    const intf_net_props_t *pb = &b->intf_net_props;
    if (!pa->is_ipaddr_set || !pb->is_ipaddr_set)
        return false;
    if (pa->mask != pb->mask)
        return false;
    return ip_network_addr(pa->ip_addr, pa->mask) ==
           ip_network_addr(pb->ip_addr, pb->mask);
}
