/*
 * cli.c —— REPL 循环 + 命令表 + 各命令处理函数
 *
 * 分词不用 strtok_r（POSIX，MSVC 环境没有）也不用 strtok（全局状态），
 * 自己写一个二十行的原地切词——和 ip_parse 同一个哲学：
 * 解析本来就该是自己写得透的东西。
 */
#include "cli.h"
#include "comm.h"
#include <string.h>

/* ------------------------------ 原地切词 ------------------------------ */

/*
 * tokenize —— 按空白把 line 切成 argv（原地写 '\0'）
 *
 * 连续的 ' '/'\t' 视为一个分隔符；返回词数（不超过 max）。
 * line 内容被修改（调用方传入的是自己持有的副本）。
 */
static int tokenize(char *line, char *argv[], int max)
{
    int   argc = 0;
    char *p    = line;
    while (*p && argc < max) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (!*p)
            break;
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t')
            p++;
        if (*p)
            *p++ = '\0';
    }
    return argc;
}

/*
 * copy_bounded —— 有界字符串拷贝（保证 '\0' 收尾，截断不溢出）
 *
 * 不用 strncpy：MSVC 系头文件把它标成 deprecated（-Werror 下编译
 * 不过），而且 strncpy 的"不足 n 字节不补 '\0'"语义本来就是坑。
 */
static void copy_bounded(char *dst, size_t dstsz, const char *src)
{
    size_t i = 0;
    if (dstsz == 0)
        return;
    for (; i + 1 < dstsz && src[i]; i++)
        dst[i] = src[i];
    dst[i] = '\0';
}

/*
 * match_pattern —— 命令模式匹配
 *
 * 模式里的 <尖括号> 词是参数位：匹配任意一个词；
 * 其余词必须与输入逐字相等。模式词数与输入词数必须恰好一致——
 * 这样 "show" 不会误中 "show topology"，"show topology x" 也不会
 * 误中 "show topology"。
 */
static bool match_pattern(const char *pattern, int argc, char *argv[])
{
    char  pbuf[CLI_LINE_MAX];
    char *ptok[CLI_MAX_TOKENS];

    copy_bounded(pbuf, sizeof pbuf, pattern);
    int pargc = tokenize(pbuf, ptok, CLI_MAX_TOKENS);

    if (pargc != argc)
        return false;
    for (int i = 0; i < pargc; i++) {
        if (ptok[i][0] == '<')
            continue;                        /* 参数位：任意词 */
        if (strcmp(ptok[i], argv[i]) != 0)
            return false;
    }
    return true;
}

/* ------------------------------ 小工具 ------------------------------- */

/* want_node —— 查节点，查不到打印人话并返回 NULL */
static node_t *want_node(graph_t *topo, FILE *out, const char *name)
{
    node_t *n = graph_get_node_by_name(topo, name);
    if (!n)
        fprintf(out, "%% 节点 %s 不存在\n", name);
    return n;
}

/* want_intf —— 查接口，查不到打印人话并返回 NULL */
static interface_t *want_intf(node_t *node, FILE *out, const char *if_name)
{
    interface_t *intf = node_get_intf_by_name(node, if_name);
    if (!intf)
        fprintf(out, "%% 节点 %s 上没有接口 %s\n",
                node->node_name, if_name);
    return intf;
}

/* parse_mask —— 严格十进制解析前缀长度（0~32），逐字符校验 */
static bool parse_mask(const char *s, unsigned char *out)
{
    if (!s || !*s)
        return false;
    unsigned v = 0;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9')
            return false;
        v = v * 10 + (unsigned)(*p - '0');
        if (v > 32)
            return false;
    }
    *out = (unsigned char)v;
    return true;
}

/* --------------------------- 命令处理函数 ---------------------------- */

static int cmd_show_topology(graph_t *topo, FILE *out,
                             int argc, char *argv[])
{
    (void)argc; (void)argv;
    dump_graph(topo, out);
    return 0;
}

/* show node <node> —— argv[2] 是节点名 */
static int cmd_show_node(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    dump_node(n, out);
    return 0;
}

/* show node <node> interface <if> —— argv[2] 节点名，argv[4] 接口名 */
static int cmd_show_intf(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[4]);
    if (!intf)
        return 1;
    dump_intf(intf, out);
    return 0;
}

/* config node <node> loopback <ip> */
static int cmd_cfg_loopback(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    if (!node_set_loopback_addr(n, argv[4])) {
        fprintf(out, "%% 回环地址非法：%s\n", argv[4]);
        return 1;
    }
    return 0;
}

/* config node <node> interface <if> ip <ip> <mask> */
static int cmd_cfg_ip(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[4]);
    if (!intf)
        return 1;
    unsigned char mask;
    if (!parse_mask(argv[7], &mask)) {
        fprintf(out, "%% 前缀长度非法：%s（应为 0~32 的十进制数）\n", argv[7]);
        return 1;
    }
    /* 网段冲突/地址非法时库层已向 stderr 打细节，这里给一句总览 */
    if (!intf_set_ip(intf, argv[6], mask)) {
        fprintf(out, "%% 配置被拒绝：%s/%u（地址非法或与对端不同网段）\n",
                argv[6], mask);
        return 1;
    }
    return 0;
}

/* config node <node> interface <if> mac <mac> */
static int cmd_cfg_mac(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[4]);
    if (!intf)
        return 1;
    if (!intf_set_mac(intf, argv[6])) {
        fprintf(out, "%% MAC 地址非法：%s\n", argv[6]);
        return 1;
    }
    return 0;
}

/* config node <node> interface <if> no ip —— no 前缀撤销（Cisco 式） */
static int cmd_cfg_no_ip(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[4]);
    if (!intf)
        return 1;
    intf_unset_ip(intf);
    return 0;
}

/* config node <node> interface <if> no mac —— 模拟"拔网卡" */
static int cmd_cfg_no_mac(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[2]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[4]);
    if (!intf)
        return 1;
    intf_unset_mac(intf);
    return 0;
}

/*
 * ping <node> <if> —— 从指定接口发一个测试包（comm 层验收面板）
 *
 * 这不是 ICMP ping（那是 Step 6 的事）：包里只有一串说明文字，
 * 验收靠对端 pkt_receive 的日志——能看到"包真的到了对端"。
 * 收包日志先引进本命令的输出流（交互=stdout，测试=tmpfile），
 * 命令结束即恢复默认。
 */
static int cmd_ping(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[1]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[2]);
    if (!intf)
        return 1;

    char pkt[64];
    int len = snprintf(pkt, sizeof pkt, "PING %s/%s",
                       n->node_name, intf->if_name);
    comm_set_log(out);
    int rc = send_pkt_out(pkt, (unsigned int)len + 1, intf);
    comm_set_log(NULL);
    if (rc < 0) {
        fprintf(out, "%% 发送失败：%s/%s 未接线\n",
                n->node_name, intf->if_name);
        return 1;
    }
    fprintf(out, "sent %d bytes from %s/%s\n", rc, n->node_name,
            intf->if_name);
    return 0;
}

/* flood <node> —— 节点从所有已接线接口泛洪测试包 */
static int cmd_flood(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[1]);
    if (!n)
        return 1;

    char pkt[64];
    int len = snprintf(pkt, sizeof pkt, "FLOOD %s", n->node_name);
    comm_set_log(out);
    int cnt = send_pkt_flood(n, pkt, (unsigned int)len + 1);
    comm_set_log(NULL);
    if (cnt < 0) {
        fprintf(out, "%% 泛洪失败\n");
        return 1;
    }
    fprintf(out, "flooded to %d neighbor(s)\n", cnt);
    return 0;
}

/*
 * aping <node> <if> —— 异步发包：包只进对端 RX 环，泵之前没人收到
 *
 * 和 ping 对比着玩最能体会同步/异步的区别：
 * ping 打完立即有收包日志；aping 打完只有 queued，
 * 直到对端执行 pump 才出现 received。
 */
static int cmd_aping(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[1]);
    if (!n)
        return 1;
    interface_t *intf = want_intf(n, out, argv[2]);
    if (!intf)
        return 1;

    char pkt[64];
    int len = snprintf(pkt, sizeof pkt, "APING %s/%s",
                       n->node_name, intf->if_name);
    int rc = send_pkt_out_async(pkt, (unsigned int)len + 1, intf);
    if (rc < 0) {
        fprintf(out, "%% 入队失败：未接线 / 超 %d 字节 / 对端环满 tail drop\n",
                COMM_MAX_PKT_SIZE);
        return 1;
    }
    fprintf(out, "queued %d bytes from %s/%s（对端 pump 后才会收）\n",
            rc, n->node_name, intf->if_name);
    return 0;
}

/* pump <node> —— 收包泵：把节点 RX 环里积压的包逐个交付 */
static int cmd_pump(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)argc;
    node_t *n = want_node(topo, out, argv[1]);
    if (!n)
        return 1;

    comm_set_log(out);
    unsigned cnt = comm_pump(n);
    comm_set_log(NULL);
    fprintf(out, "pumped %u packet(s)\n", cnt);
    return 0;
}

static int cmd_quit(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)topo; (void)out; (void)argc; (void)argv;
    return CMD_RET_QUIT;
}

/* ------------------------------ 命令表 ------------------------------- */

/*
 * 加命令 = 表里加一行 + 上面写一个 handler。
 * 匹配按表序进行，第一个命中的模式生效——
 * 长模式（词多的）应写在会被它覆盖的短模式之前
 * （目前各模式词数互不包含，顺序无关）。
 */
static const cmd_t cmd_table[] = {
    { "show topology",
      "show topology —— 打印整张拓扑（含全部地址）",
      cmd_show_topology },
    { "show node <node>",
      "show node <节点名> —— 单节点视图",
      cmd_show_node },
    { "show node <node> interface <if>",
      "show node <节点名> interface <接口名> —— 单接口视图",
      cmd_show_intf },
    { "config node <node> loopback <ip>",
      "config node <节点名> loopback <ip> —— 配回环地址",
      cmd_cfg_loopback },
    { "config node <node> interface <if> ip <ip> <mask>",
      "config node <节点名> interface <接口名> ip <ip> <前缀> —— 配 IP",
      cmd_cfg_ip },
    { "config node <node> interface <if> mac <mac>",
      "config node <节点名> interface <接口名> mac <mac> —— 换 MAC",
      cmd_cfg_mac },
    { "config node <node> interface <if> no ip",
      "config node <节点名> interface <接口名> no ip —— 撤销 IP",
      cmd_cfg_no_ip },
    { "config node <node> interface <if> no mac",
      "config node <节点名> interface <接口名> no mac —— 拔除 MAC",
      cmd_cfg_no_mac },
    { "ping <node> <if>",
      "ping <节点名> <接口名> —— 从指定接口发一个测试包（comm 层，非 ICMP）",
      cmd_ping },
    { "flood <node>",
      "flood <节点名> —— 从所有已接线接口泛洪测试包",
      cmd_flood },
    { "aping <node> <if>",
      "aping <节点名> <接口名> —— 异步发包：进对端 RX 环，pump 后才被收",
      cmd_aping },
    { "pump <node>",
      "pump <节点名> —— 收包泵：交付 RX 环里积压的包",
      cmd_pump },
    { "help", "help —— 本帮助", NULL /* 特殊处理：遍历本表 */ },
    { "quit", "quit —— 退出（EOF/Ctrl-D 同效）", cmd_quit },
};

static int cmd_help(graph_t *topo, FILE *out, int argc, char *argv[])
{
    (void)topo; (void)argc; (void)argv;
    fprintf(out, "可用命令：\n");
    for (size_t i = 0; i < sizeof cmd_table / sizeof cmd_table[0]; i++)
        fprintf(out, "  %s\n", cmd_table[i].usage);
    return 0;
}

/* ------------------------------ 派发 --------------------------------- */

int cli_dispatch(graph_t *topo, FILE *out, const char *line)
{
    if (!line)
        return CLI_RET_OK;

    /* 有界拷贝：调用方的字符串不许动，超长行截断（当未知命令处理） */
    char  buf[CLI_LINE_MAX];
    char *argv[CLI_MAX_TOKENS];
    copy_bounded(buf, sizeof buf, line);

    /* 去掉行尾 \r\n（fgets 会留下） */
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';

    int argc = tokenize(buf, argv, CLI_MAX_TOKENS);
    if (argc == 0 || argv[0][0] == '#')
        return CLI_RET_OK;                      /* 空行 / 注释行 */

    for (size_t i = 0; i < sizeof cmd_table / sizeof cmd_table[0]; i++) {
        if (!match_pattern(cmd_table[i].pattern, argc, argv))
            continue;
        cmd_handler_t h = cmd_table[i].handler ? cmd_table[i].handler
                                               : cmd_help;
        int r = h(topo, out, argc, argv);
        if (r == CMD_RET_QUIT)
            return CLI_RET_QUIT;
        if (r != 0) {
            fprintf(out, "  用法：%s\n", cmd_table[i].usage);
            return CLI_RET_ERR;
        }
        return CLI_RET_OK;
    }

    fprintf(out, "%% 未知命令 \"%s\"，输入 help 查看全部命令\n", argv[0]);
    return CLI_RET_ERR;
}

void cli_loop(graph_t *topo, FILE *in, FILE *out)
{
    char line[CLI_LINE_MAX];
    for (;;) {
        fprintf(out, "tcpip# ");
        fflush(out);                    /* 无换行的提示符必须手动冲 */
        if (!fgets(line, sizeof line, in))
            break;                      /* EOF / Ctrl-D */
        if (cli_dispatch(topo, out, line) == CLI_RET_QUIT)
            break;
    }
    fprintf(out, "bye\n");
}
