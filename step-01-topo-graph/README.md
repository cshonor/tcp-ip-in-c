# step-01-topo-graph —— 网络拓扑图（libtopo.a）

TCP/IP 协议栈的第一步不是网络代码，是**数据结构地基**。
本步对应课程的 Generic Graph Construction：`graph.h` / `graph.c` /
`testapp.c` 三件套，让数据结构直接刻画物理世界——
路由器（`node_t`）、接口（`interface_t`，如 `eth0/0`）、
链路（`link_t` = 一对接口 + cost）。

```text
        R0
 eth0/0/  \eth0/4
      /    \
eth0/1/    \eth0/5
    R1------R2
eth0/2    eth0/3
```

## 结构关系

```text
graph_t ──nodes[]──> node_t ──intf[]──> interface_t ──link──> link_t
                     （路由器）            （eth0/x）         （一对接口 + cost）
```

- `interface_t.att_node` 指回所属节点，`intf_remote_end()` 拿到链路对端
- 接口指针存在节点上，接口本体嵌在 `link_t` 里——一次 malloc 一条链路
- 释放时按"intf1 侧归属"规则整条 free，不会 double free

## API 速览

| 函数 | 作用 |
|---|---|
| `create_new_graph(name)` / `destroy_graph` | 建/拆拓扑 |
| `create_graph_node(topo, name)` | 加路由器节点 |
| `create_graph_link(n1, n2, if1, if2, cost)` | 两台设备连线（各占用一个接口槽位） |
| `intf_remote_end` / `get_nbr_node` | 查链路对端接口/节点 |
| `dump_graph` | 打印整张拓扑 |

## 构建与测试

```bash
make            # 产出 build/libtopo.a
make test       # 编译并运行 testapp（建三角拓扑 + 自检 + dump）
```

## 为什么值得单独一步

静态库（`.a`）就是一组 `.o` 的归档（`ar` 打包），链接器按需取用——
这正是后面要面对的"链接"概念的最小实例：头文件给声明、`.a` 给定义、
`-I` 找声明、`-L`/`-l` 找定义。后续 Step 的 ARP 缓存、路由表都挂在
这张拓扑上。
