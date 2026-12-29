/*
 * testapp.c —— Step 2 验收测试：拓扑 + 网络属性
 *
 * 拓扑沿用 Step 1 的三路由器三角：
 *
 *            R0
 *     eth0/0/  \eth0/4
 *          /    \
 *   eth0/1/      \eth0/5
 *        R1------R2
 *    eth0/2    eth0/3
 *
 * 地址规划（每条链路一个 /24 网段，回环 122.1.1.x/32）：
 *   节点   回环          链路            网段
 *   R0    122.1.1.1     R0-R1 链路     10.1.1.0/24   (.1 / .2)
 *   R1    122.1.1.2     R1-R2 链路     20.1.1.0/24   (.1 / .2)
 *   R2    122.1.1.3     R0-R2 链路     30.1.1.0/24   (.1 / .2)
 *   MAC   按接口名编号：eth0/0 → 00:11:22:33:44:50，eth0/1 → :51，……
 *
 * 验收（对应 step-02 README 验收计划）：
 *   1. 三个回环 + 六个接口地址配齐，dump 输出含 Loopback/MAC/IP；
 *   2. 未配置时查询 API 返回 false，dump 显示 unassigned（不打印 0.0.0.0）；
 *      例外：MAC 在链路创建时自动"烧录"（0x02 本地管理位 + FNV 散列，
 *      模拟网卡出厂），可用 intf_set_mac 覆盖、intf_unset_mac 拔除；
 *   3. ip_network_addr / ip_broadcast_addr 位运算结果对拍；
 *   4. intf_same_subnet 同链路 true、跨链路 false；
 *   5. 网段冲突时 intf_set_ip 拒绝且不破坏原配置；
 *   6. 非法地址串（越界段/缺段/坏 MAC）一律解析失败；
 *   7. 按名字寻址接口（node_get_intf_by_name）；
 *   8. GET 快捷宏与 getter 读到同一份字段；
 *   9. unset 系列：回到未配置态、互不影响、重复调安全。
 */
#include "graph.h"
#include <stdio.h>
#include <string.h>

/*
 * check —— 打印并累计一条断言结果
 * @return : 0 = 通过，1 = 失败（供 fails 计数器累加）
 */
static int check(const char *name, int cond)
{
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    return cond ? 0 : 1;
}

/* find_intf —— 库函数 node_get_intf_by_name 的本地别名（少打几个字） */
static interface_t *find_intf(const node_t *n, const char *if_name)
{
    return node_get_intf_by_name(n, if_name);
}

/*
 * expect_ip —— 解析 exp 并断言接口实际 IP/掩码与其一致
 *
 * 用 ip_parse 把期望值先转成 uint32_t 再比，测试代码里只写
 * 人读的点分十进制，避免手算十六进制出错。
 */
static int expect_ip(const char *name, const interface_t *intf,
                     const char *exp_ip, unsigned char exp_mask)
{
    uint32_t want = 0, got = 0;
    unsigned char got_mask = 0;
    int ok = ip_parse(exp_ip, &want) &&
             intf_get_ip(intf, &got, &got_mask) &&
             got == want && got_mask == exp_mask;
    return check(name, ok);
}

/* build_first_topology —— 建三角拓扑（地址未配置态） */
static graph_t *build_first_topology(void)
{
    graph_t *topo = create_new_graph("Minimal 3-Router Triangle");

    node_t *R0 = create_graph_node(topo, "R0");
    node_t *R1 = create_graph_node(topo, "R1");
    node_t *R2 = create_graph_node(topo, "R2");

    create_graph_link(R0, R1, "eth0/0", "eth0/1", 1);
    create_graph_link(R1, R2, "eth0/2", "eth0/3", 1);
    create_graph_link(R0, R2, "eth0/4", "eth0/5", 1);

    return topo;
}

/* configure_addrs —— 给三个回环 + 六个接口配齐地址 */
static void configure_addrs(node_t *R0, node_t *R1, node_t *R2)
{
    node_set_loopback_addr(R0, "122.1.1.1");
    node_set_loopback_addr(R1, "122.1.1.2");
    node_set_loopback_addr(R2, "122.1.1.3");

    struct { node_t *n; const char *ifn, *mac, *ip; } cfg[] = {
        { R0, "eth0/0", "00:11:22:33:44:50", "10.1.1.1" },
        { R1, "eth0/1", "00:11:22:33:44:51", "10.1.1.2" },
        { R1, "eth0/2", "00:11:22:33:44:52", "20.1.1.1" },
        { R2, "eth0/3", "00:11:22:33:44:53", "20.1.1.2" },
        { R0, "eth0/4", "00:11:22:33:44:54", "30.1.1.1" },
        { R2, "eth0/5", "00:11:22:33:44:55", "30.1.1.2" },
    };
    for (size_t i = 0; i < sizeof cfg / sizeof cfg[0]; i++) {
        intf_set_mac(find_intf(cfg[i].n, cfg[i].ifn), cfg[i].mac);
        intf_set_ip(find_intf(cfg[i].n, cfg[i].ifn), cfg[i].ip, 24);
    }
}

int main(void)
{
    int fails = 0;

    graph_t *topo = build_first_topology();
    if (!topo) {
        puts("create_new_graph failed");
        return 1;
    }
    node_t *R0 = topo->nodes[0];
    node_t *R1 = topo->nodes[1];
    node_t *R2 = topo->nodes[2];
    interface_t *e00 = find_intf(R0, "eth0/0");
    interface_t *e01 = find_intf(R1, "eth0/1");
    interface_t *e02 = find_intf(R1, "eth0/2");

    /* ---- 验收 2a：未配置态——IP/回环没配，MAC 已自动烧录 ---- */
    puts("unconfigured state:");
    uint32_t tmp_ip;
    unsigned char tmp_mac[MAC_ADDR_LEN];
    fails += check("unset loopback -> get returns false",
                   !node_get_loopback_addr(R0, &tmp_ip));
    fails += check("unset ip -> get returns false",
                   !intf_get_ip(e00, &tmp_ip, NULL));
    /* MAC 由 create_graph_link 自动"烧录"（模拟网卡出厂） */
    fails += check("auto mac assigned at link creation",
                   intf_get_mac(e00, tmp_mac));
    fails += check("auto mac is locally administered (02:...)",
                   tmp_mac[0] == 0x02);
    /* 六个接口的自动 MAC 必须互不相同 */
    unsigned char macs[6][MAC_ADDR_LEN];
    int idx = 0;
    for (int ni = 0; ni < topo->node_count; ni++)
        for (int ii = 0; ii < topo->nodes[ni]->intf_count; ii++)
            intf_get_mac(topo->nodes[ni]->intf[ii], macs[idx++]);
    int dup = 0;
    for (int i = 0; i < idx && !dup; i++)
        for (int j = i + 1; j < idx && !dup; j++)
            dup = (memcmp(macs[i], macs[j], MAC_ADDR_LEN) == 0);
    fails += check("auto macs are pairwise distinct", !dup);
    puts("dump before config (expect auto MAC, unassigned IP):");
    dump_graph(topo, stdout);

    /* ---- 验收 1：配齐三个回环 + 六个接口地址 ---- */
    configure_addrs(R0, R1, R2);

    puts("configured state:");
    uint32_t lb;
    fails += check("R0 loopback == 122.1.1.1",
                   node_get_loopback_addr(R0, &lb) && lb == 0x7A010101u);
    fails += check("R2 loopback == 122.1.1.3",
                   node_get_loopback_addr(R2, &lb) && lb == 0x7A010103u);
    fails += expect_ip("R0 eth0/0 == 10.1.1.1/24", e00, "10.1.1.1", 24);
    fails += expect_ip("R1 eth0/1 == 10.1.1.2/24", e01, "10.1.1.2", 24);
    fails += expect_ip("R1 eth0/2 == 20.1.1.1/24", e02, "20.1.1.1", 24);
    unsigned char mac[MAC_ADDR_LEN];
    fails += check("R0 eth0/0 mac == 00:11:22:33:44:50",
                   intf_get_mac(e00, mac) &&
                   mac[0] == 0x00 && mac[1] == 0x11 && mac[2] == 0x22 &&
                   mac[3] == 0x33 && mac[4] == 0x44 && mac[5] == 0x50);
    puts("dump after config:");
    dump_graph(topo, stdout);

    /* ---- 验收 3：网段/广播地址位运算对拍 ---- */
    puts("subnet math:");
    uint32_t ip;
    fails += check("parse 192.168.1.130", ip_parse("192.168.1.130", &ip));
    fails += check("network(192.168.1.130/24) == 192.168.1.0",
                   ip_network_addr(ip, 24) == 0xC0A80100u);
    fails += check("broadcast(192.168.1.130/24) == 192.168.1.255",
                   ip_broadcast_addr(ip, 24) == 0xC0A801FFu);
    fails += check("network(192.168.1.130/32) == itself",
                   ip_network_addr(ip, 32) == 0xC0A80182u);
    fails += check("network(any/0) == 0.0.0.0",
                   ip_network_addr(ip, 0) == 0u);

    /* ---- 验收 4：同网段判定 ---- */
    puts("same subnet:");
    fails += check("link ends (eth0/0, eth0/1) same subnet",
                   intf_same_subnet(e00, e01));
    fails += check("cross link (eth0/0, eth0/2) not same subnet",
                   !intf_same_subnet(e00, e02));

    /* ---- 验收 5：网段冲突拒绝，且原配置不被破坏 ---- */
    puts("conflict reject:");
    fails += check("set eth0/1 to 10.1.2.9/24 (clash) rejected",
                   !intf_set_ip(e01, "10.1.2.9", 24));
    fails += expect_ip("eth0/1 keeps 10.1.1.2/24", e01, "10.1.1.2", 24);

    /* ---- 验收 6：非法输入一律失败 ---- */
    puts("bad input reject:");
    fails += check("ip 256.1.1.1 rejected", !ip_parse("256.1.1.1", &tmp_ip));
    fails += check("ip 1.2.3 rejected (missing octet)",
                   !ip_parse("1.2.3", &tmp_ip));
    fails += check("ip 1.2.3.4.5 rejected (extra octet)",
                   !ip_parse("1.2.3.4.5", &tmp_ip));
    fails += check("ip 1.2.3. rejected (empty octet)",
                   !ip_parse("1.2.3.", &tmp_ip));
    fails += check("mask 33 rejected", !intf_set_ip(e00, "10.1.1.1", 33));
    fails += check("mac 00:11:22:33:44 rejected (short)",
                   !intf_set_mac(e00, "00:11:22:33:44"));
    fails += check("mac 00:11:22:33:44:gg rejected (bad hex)",
                   !intf_set_mac(e00, "00:11:22:33:44:gg"));
    fails += expect_ip("eth0/0 still 10.1.1.1/24", e00, "10.1.1.1", 24);

    /* ---- 验收 7：按名字寻址接口（node_get_intf_by_name） ---- */
    puts("lookup by name:");
    fails += check("node_get_intf_by_name(R0, eth0/4) hits",
                   node_get_intf_by_name(R0, "eth0/4") != NULL);
    fails += check("node_get_intf_by_name(R0, eth9/9) misses",
                   node_get_intf_by_name(R0, "eth9/9") == NULL);

    /* ---- 验收 8：GET 快捷宏与 getter 读到同一份字段 ---- */
    puts("raw-access macros:");
    fails += check("INTF_IP(e00) == 10.1.1.1",
                   INTF_IP(e00) == 0x0A010101u);
    fails += check("INTF_MASK(e00) == 24", INTF_MASK(e00) == 24);
    fails += check("INTF_MAC(e00)[5] == 0x50", INTF_MAC(e00)[5] == 0x50);
    fails += check("NODE_LB_ADDR(R0) == 122.1.1.1",
                   NODE_LB_ADDR(R0) == 0x7A010101u);

    /* ---- 验收 9：unset 后回到未配置态，且不影响其他属性 ---- */
    puts("unset:");
    intf_unset_ip(e00);
    fails += check("after unset ip -> get returns false",
                   !intf_get_ip(e00, &tmp_ip, NULL));
    fails += check("unset ip does not touch mac",
                   intf_get_mac(e00, tmp_mac) && tmp_mac[5] == 0x50);
    intf_unset_mac(e00);
    fails += check("after unset mac -> get returns false",
                   !intf_get_mac(e00, tmp_mac));
    node_unset_loopback_addr(R0);
    fails += check("after unset loopback -> get returns false",
                   !node_get_loopback_addr(R0, &tmp_ip));
    fails += check("double unset is a safe no-op",
                   (intf_unset_ip(e00), !intf_get_ip(e00, &tmp_ip, NULL)));

    destroy_graph(topo);

    if (fails == 0)
        puts("ALL TESTS PASSED");
    return fails ? 1 : 0;
}
