/*
 * test_cli.c —— CLI 验收测试（字符串注入，不经 TTY）
 *
 * 方法：把命令字符串直接喂给 cli_dispatch()，输出重定向到
 * tmpfile 读回比对——交互逻辑（cli_loop）和命令逻辑（dispatch）
 * 分离，所以测试完全不需要终端。
 *
 * 验收（对应 step-03 README 的测试计划）：
 *   1. show topology 含三节点六接口全部地址；
 *   2. show node R0 只含 R0 的接口；
 *   3. show 单接口只含那一条；
 *   4. config 改地址后 show 可见；冲突网段被拒且原状不变；
 *   5. no ip / no mac 后查询回到未配置态；
 *   6. 未知命令 / 坏掩码 / 缺节点接口名 都有明确报错；
 *   7. 空行、注释行、多余空格被忽略；quit 返回退出码。
 */
#include "cli.h"
#include <stdio.h>
#include <string.h>

static int check(const char *name, int cond)
{
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    return cond ? 0 : 1;
}

/*
 * run_cmd —— 喂一条命令，抓输出到 outbuf
 * @return : cli_dispatch 的返回码
 */
static int run_cmd(graph_t *topo, const char *cmd,
                   char *outbuf, size_t outsz)
{
    FILE *f = tmpfile();
    if (!f) {
        outbuf[0] = '\0';
        return -1;
    }
    int rc = cli_dispatch(topo, f, cmd);
    fflush(f);
    rewind(f);
    size_t n = fread(outbuf, 1, outsz - 1, f);
    outbuf[n] = '\0';
    fclose(f);
    return rc;
}

static graph_t *build_topo(void)
{
    graph_t *topo = create_new_graph("CLI Test Triangle");
    node_t *R0 = create_graph_node(topo, "R0");
    node_t *R1 = create_graph_node(topo, "R1");
    node_t *R2 = create_graph_node(topo, "R2");
    create_graph_link(R0, R1, "eth0/0", "eth0/1", 1);
    create_graph_link(R1, R2, "eth0/2", "eth0/3", 1);
    create_graph_link(R0, R2, "eth0/4", "eth0/5", 1);
    node_set_loopback_addr(R0, "122.1.1.1");
    node_set_loopback_addr(R1, "122.1.1.2");
    node_set_loopback_addr(R2, "122.1.1.3");
    struct { node_t *n; const char *ifn, *ip; } cfg[] = {
        { R0, "eth0/0", "10.1.1.1" }, { R1, "eth0/1", "10.1.1.2" },
        { R1, "eth0/2", "20.1.1.1" }, { R2, "eth0/3", "20.1.1.2" },
        { R0, "eth0/4", "30.1.1.1" }, { R2, "eth0/5", "30.1.1.2" },
    };
    for (size_t i = 0; i < sizeof cfg / sizeof cfg[0]; i++)
        intf_set_ip(node_get_intf_by_name(cfg[i].n, cfg[i].ifn),
                    cfg[i].ip, 24);
    return topo;
}

int main(void)
{
    int fails = 0;
    char out[4096];
    int rc;

    graph_t *topo = build_topo();
    if (!topo) {
        puts("build topology failed");
        return 1;
    }
    node_t *R0 = graph_get_node_by_name(topo, "R0");
    interface_t *e00 = node_get_intf_by_name(R0, "eth0/0");

    /* ---- 1. show topology：三节点六接口全在 ---- */
    puts("show:");
    rc = run_cmd(topo, "show topology", out, sizeof out);
    fails += check("show topology rc ok", rc == CLI_RET_OK);
    fails += check("show topology has all nodes",
                   strstr(out, "Node R0") && strstr(out, "Node R1") &&
                   strstr(out, "Node R2"));
    fails += check("show topology has all intfs",
                   strstr(out, "eth0/0") && strstr(out, "eth0/5"));
    fails += check("show topology has addresses",
                   strstr(out, "122.1.1.1") && strstr(out, "10.1.1.1/24"));

    /* ---- 2. show node R0：只含 R0 的接口 ---- */
    rc = run_cmd(topo, "show node R0", out, sizeof out);
    fails += check("show node R0 rc ok", rc == CLI_RET_OK);
    fails += check("show node R0 has own intfs",
                   strstr(out, "eth0/0") && strstr(out, "eth0/4"));
    fails += check("show node R0 not has R1 intfs",
                   !strstr(out, "eth0/2"));

    /* ---- 3. show 单接口 ---- */
    rc = run_cmd(topo, "show node R0 interface eth0/0", out, sizeof out);
    fails += check("show intf rc ok", rc == CLI_RET_OK);
    fails += check("show intf has eth0/0 with ip",
                   strstr(out, "eth0/0") && strstr(out, "10.1.1.1/24"));
    fails += check("show intf not has eth0/4", !strstr(out, "eth0/4"));

    /* ---- 4a. config 改 IP 后 show 可见 ---- */
    puts("config:");
    rc = run_cmd(topo, "config node R0 interface eth0/0 ip 10.1.1.9 24",
                 out, sizeof out);
    fails += check("config ip rc ok", rc == CLI_RET_OK);
    uint32_t got_ip;
    fails += check("config ip took effect in lib",
                   intf_get_ip(e00, &got_ip, NULL) &&
                   got_ip == 0x0A010109u);
    rc = run_cmd(topo, "show node R0 interface eth0/0", out, sizeof out);
    fails += check("show sees new ip", strstr(out, "10.1.1.9/24") != NULL);

    /* ---- 4b. 冲突网段被拒，原状不变 ---- */
    run_cmd(topo, "config node R1 interface eth0/1 ip 10.1.2.9 24",
            out, sizeof out);
    interface_t *e01 = node_get_intf_by_name(
        graph_get_node_by_name(topo, "R1"), "eth0/1");
    fails += check("conflict ip rejected, value kept",
                   intf_get_ip(e01, &got_ip, NULL) &&
                   got_ip == 0x0A010102u);

    /* ---- 4c. 改回环 + 换 MAC ---- */
    rc = run_cmd(topo, "config node R0 loopback 122.1.1.100",
                 out, sizeof out);
    fails += check("config loopback rc ok", rc == CLI_RET_OK);
    fails += check("loopback took effect",
                   node_get_loopback_addr(R0, &got_ip) &&
                   got_ip == 0x7A010164u);
    rc = run_cmd(topo,
                 "config node R0 interface eth0/0 mac aa:bb:cc:dd:ee:ff",
                 out, sizeof out);
    fails += check("config mac rc ok", rc == CLI_RET_OK);
    unsigned char mac[MAC_ADDR_LEN];
    fails += check("mac took effect",
                   intf_get_mac(e00, mac) &&
                   mac[0] == 0xAA && mac[5] == 0xFF);

    /* ---- 5. no ip / no mac 回到未配置态 ---- */
    puts("no (unset):");
    rc = run_cmd(topo, "config node R0 interface eth0/0 no ip",
                 out, sizeof out);
    fails += check("no ip rc ok", rc == CLI_RET_OK);
    fails += check("no ip back to unset", !intf_get_ip(e00, &got_ip, NULL));
    rc = run_cmd(topo, "config node R0 interface eth0/0 no mac",
                 out, sizeof out);
    fails += check("no mac rc ok", rc == CLI_RET_OK);
    fails += check("no mac back to unset", !intf_get_mac(e00, mac));
    rc = run_cmd(topo, "show node R0 interface eth0/0", out, sizeof out);
    fails += check("show sees unassigned",
                   strstr(out, "unassigned") != NULL);

    /* ---- 6. 错误路径 ---- */
    puts("errors:");
    rc = run_cmd(topo, "foobar", out, sizeof out);
    fails += check("unknown cmd -> err + hint",
                   rc == CLI_RET_ERR && strstr(out, "未知命令"));
    rc = run_cmd(topo, "show node R9", out, sizeof out);
    fails += check("missing node -> err + msg",
                   rc == CLI_RET_ERR && strstr(out, "不存在"));
    rc = run_cmd(topo, "show node R0 interface eth9/9", out, sizeof out);
    fails += check("missing intf -> err + msg",
                   rc == CLI_RET_ERR && strstr(out, "没有接口"));
    rc = run_cmd(topo, "config node R0 interface eth0/0 ip 10.1.1.1 33",
                 out, sizeof out);
    fails += check("bad mask 33 -> err",
                   rc == CLI_RET_ERR && strstr(out, "前缀长度非法"));
    rc = run_cmd(topo, "config node R0 interface eth0/0 ip 10.1.1.1 abc",
                 out, sizeof out);
    fails += check("bad mask abc -> err",
                   rc == CLI_RET_ERR && strstr(out, "前缀长度非法"));
    rc = run_cmd(topo, "config node R0 loopback 999.1.1.1", out, sizeof out);
    fails += check("bad loopback -> err",
                   rc == CLI_RET_ERR && strstr(out, "回环地址非法"));
    rc = run_cmd(topo, "show", out, sizeof out);
    fails += check("bare 'show' hits nothing",
                   rc == CLI_RET_ERR && strstr(out, "未知命令"));

    /* ---- 7. 空行 / 注释行 / 多余空格 / help / quit ---- */
    puts("misc:");
    rc = run_cmd(topo, "", out, sizeof out);
    fails += check("empty line ignored", rc == CLI_RET_OK && out[0] == '\0');
    rc = run_cmd(topo, "   \t  ", out, sizeof out);
    fails += check("blank line ignored", rc == CLI_RET_OK && out[0] == '\0');
    rc = run_cmd(topo, "# comment line", out, sizeof out);
    fails += check("comment line ignored",
                   rc == CLI_RET_OK && out[0] == '\0');
    rc = run_cmd(topo, "  show   topology  ", out, sizeof out);
    fails += check("extra spaces tolerated",
                   rc == CLI_RET_OK && strstr(out, "Node R0"));
    rc = run_cmd(topo, "help", out, sizeof out);
    fails += check("help lists commands",
                   rc == CLI_RET_OK && strstr(out, "show topology"));
    rc = run_cmd(topo, "quit", out, sizeof out);
    fails += check("quit returns QUIT", rc == CLI_RET_QUIT);

    destroy_graph(topo);
    if (fails == 0)
        puts("ALL TESTS PASSED");
    return fails ? 1 : 0;
}
