# step-03-cli —— 命令行接口（CLI）：拓扑的操作台

> Step 1/2 建好了库（拓扑 + 网络属性），但"看拓扑长什么样"只能靠
> 测试程序里写死的一次 `dump_graph()`。Step 3 给库装上**操作台**：
> 一个交互式命令行，`show topology` 敲下去，整网连地址一起打出来。
> 后面每加一个协议（ARP/ICMP/...），CLI 就是它的验收面板和调试入口。
> **已实现**：`make run` 起交互台，`make test` 跑 37 项字符串注入测试。

## 为什么协议栈项目要单独一步做 CLI

真实网络设备的灵魂一半是 CLI——Cisco IOS、华为 VRP、Juniper Junos，
运维和排障全在命令行里完成。对我们这个学习项目，CLI 的价值更直接：

| 没有 CLI | 有 CLI |
|---|---|
| 改一个地址要改代码重编译 | `config node R0 interface eth0/0 ip 10.1.1.9 24` 立即生效 |
| 看状态只能跑测试程序 | `show topology` 随敲随看 |
| 协议调试用 printf 满天飞 | `show arp table`（Step 5）是标准的、可复现的观察口 |

而且 CLI 是**库的第一个真实用户**——它会立刻暴露 API 设计的毛病
（比如现在 `dump_graph` 只能整图打，CLI 想要 `show node R0` 就得
给库里补 `dump_node`）。这正是"吃自己的狗粮"。

## 设计决策（写代码前定死）

### 1. 不用现成 libcli，命令解析自己写

课程用了 libcli（命令树库）。我们不用，理由和 `ip_parse` 不用
`inet_pton` 一样：**按空白切词 + 逐词匹配命令表**是几十行就能写透
的东西，而且后面解析报文字段全是同款手法。命令多了真需要命令树
（补全、层级模式）时再升级，结构上是平替。

### 2. 命令处理函数与 TTY 解耦（可测试性）

```c
/* 每条命令一个处理函数：不碰 stdin/stdout 全局，输入输出全走参数 */
typedef int (*cmd_handler_t)(graph_t *topo, FILE *out,
                             int argc, char *argv[]);
```

REPL 循环只负责读行、切词、查表、调用——**测试代码可以绕过 TTY**，
直接把命令字符串喂给同一个派发函数，输出重定向到内存流比对。
交互逻辑和命令逻辑完全分离，这是 CLI 能进自动化测试的前提。

### 3. 命令表驱动，不写巨型 if-else

```c
typedef struct {
    const char   *pattern;    /* "show" "topology" 逐词匹配，NULL 结尾 */
    const char   *usage;      /* help 里显示的一行说明 */
    cmd_handler_t handler;
} cmd_t;
```

加命令 = 表里加一行 + 写一个处理函数。模式里的参数位（如节点名）
用占位标记（`<name>`），匹配时收进 argv。

### 4. CLI 只走公开 API，不拆结构体

铁律：**CLI 需要的能力如果库里没有，就往库里加 API，不在 CLI 里
私访结构体字段。** 本步预计要补的 API：

- `dump_node(const node_t *node, FILE *out)`——单节点视图
  （`show node R0` 需要；顺手把 `dump_graph` 的 FILE* 参数化，
  现在写死 stdout 也不利于测试）。

### 5. 拓扑从哪来

本步沿用 Step 2 测试里的三路由器三角，**在代码里建好后交给 CLI**。
从配置文件加载拓扑（`topo.txt`）留作将来——加载器本身只是
"把文件行翻译成建图 API 调用"，不紧急。

## 命令集（本步范围）

```text
show topology                                  ← 核心：整图+全部地址
show node <节点名>                              ← 单节点视图
show node <节点名> interface <接口名>           ← 单接口视图

config node <节点名> loopback <ip>                      ← 配回环
config node <节点名> interface <接口名> ip <ip> <mask>  ← 配 IP
config node <节点名> interface <接口名> mac <mac>       ← 换 MAC
config node <节点名> interface <接口名> no ip           ← 撤 IP（no 前缀）
config node <节点名> interface <接口名> no mac          ← 拔 MAC

help        ← 列出全部命令（遍历命令表打印 usage）
quit        ← 退出（EOF/Ctrl-D 同效）
```

设计说明：

- **`no` 前缀**抄 Cisco 的作业：`no ip` 撤销配置，正好对上我们的
  `intf_unset_ip()`——set/unset 两族 API 在 CLI 层有了自然的语法；
- 参数校验全在库层（`intf_set_ip` 的网段冲突检查、解析失败拒绝），
  CLI 只负责把 false 翻译成一行人话错误提示——**错误处理不重复造**；
- `show` 是只读路径，`config` 是写路径，权限模式（enable/configure
  terminal 那套层级）本步不做，命令多了再分层。

## REPL 循环骨架

```text
循环 {
    打印提示符 "tcpip# "
    fgets 读一行；EOF → 退出
    按空白切成 argv（忽略空行和以 '#' 开头的注释行）
    查命令表：
        命中 → handler(topo, stdout, argc, argv)，非零返回打印用法
        未命中 → "% Unknown command"，提示 help
}
```

行编辑本步只要 `fgets`（退格靠终端自己处理）；history/Tab 补全
属于"将来上了 readline 自然有"，不自己造。

## 测试计划（不走 TTY）

派发函数对字符串工作，所以测试就是"喂命令 → 抓输出 → 比对"：

1. `show topology` 在建好的三角上输出含三个节点、六个接口、
   全部地址（与 Step 2 dump 样例逐行一致）；
2. `show node R0` 只含 R0 的两个接口；
3. `config ... ip` 后 `show` 能看到新地址；配一个冲突网段被拒，
   输出含"拒绝"，拓扑原状不变（复用库层检查）；
4. `config ... no ip` 后查询接口 IP 回到未配置态；
5. 未知命令 / 缺参数 / 参数个数错误，都有明确报错且不崩；
6. 注释行、空行、多余空格被正确忽略。

## 文件组织

**本目录是完整独立的项目**——打开 step-03 就能看到全部代码，
不跨目录引用 step-02。库的源码（graph/net/topo）自 step-02
原样继承到本目录，CLI 层是新增部分：

```text
include/graph.h include/net.h   拓扑库头文件（自 step-02 继承）
include/cli.h                   命令表结构与派发接口（cli_dispatch 一行进一行出）
src/graph.c src/net.c src/topo.c  拓扑库实现（继承；topo.c 提供
                                  build_triangle_topo() 标准实验拓扑）
src/cli.c                       REPL 循环 + 命令表 + 各 handler
src/main.c                      build_triangle_topo() → cli_loop(topo)
                                （十几行的壳）
tests/test_cli.c                字符串喂入测试（不经 TTY）
```

每个 Step 都是上一步的完整快照 + 本步的增量：往命令表里挂
自己的命令（`show arp`、`ping`……），协议代码和 CLI 各自演进。

## 验收

1. `show topology` 输出与 Step 2 的 dump 样例逐行一致；
2. 全部 config 命令改了地址后 `show` 可见，且非法输入被库层拒绝、
   CLI 报错可读；
3. 上述 6 组字符串测试全过；
4. 真终端里手敲一遍无崩溃（空行/乱敲/超长行都试过）。

## 明确不做（本步边界）

- 不加载拓扑文件、不做权限模式（enable/config 分层）；
- 不做 Tab 补全/history（fgets 够用）；
- 不做任何协议命令（Step 4 的 `ping`/`flood` 只是 comm 层测试包触发器，真协议命令 `show arp` 等是 Step 5+ 的事）；
- CLI 不并发：单线程 REPL，协议收包线程是后面的事。
