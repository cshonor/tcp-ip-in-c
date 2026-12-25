# step-01-topo-graph —— 网络拓扑图（libtopo.a）

TCP/IP 协议栈的第一步不是网络代码，是**数据结构地基**。
本步对应课程的 Generic Graph Construction：`graph.h` / `graph.c` /
`testapp.c` 三件套，让数据结构直接刻画物理世界——
路由器（`node_t`）、接口（`interface_t`，如 `eth0/0`）、
链路（`link_t` = 一对接口 + cost）。

![最小三路由器三角拓扑](images/topology.png)

## 知识点 1：数据结构建模 —— 物理世界 → C 结构体

| 物理概念 | C 结构体 | 关键字段 |
|---|---|---|
| 整张拓扑 | `graph_t` | `nodes[]` + `node_count` |
| 路由器 | `node_t` | `node_name`、`intf[]` + `intf_count` |
| 接口（eth0/x） | `interface_t` | `if_name`、`att_node`、`link` |
| 物理链路 | `link_t` | `intf1`、`intf2`（按值嵌入）+ `cost` |

四个结构体互相引用（`interface_t` 里有 `node_t *`，`link_t` 里嵌
`interface_t`），所以头文件顶部需要**前置声明**
`typedef struct node node_t;` 打破循环依赖。

## 知识点 2：内存所有权 —— 接口本体嵌在链路里

![四结构体关系](images/structs.png)

- `graph_t.nodes[]` / `node_t.intf[]` 只存**指针**，不拥有本体
- 接口本体**按值嵌入** `link_t`（`intf1`/`intf2`）——一次 malloc 一条链路，
  两端接口随之而生
- 释放时按"intf1 侧归属"规则整条 free，接口跟着链路一起释放，
  不会 double free，也没有悬空接口

这是系统 C 编程的核心套路：**所有权唯一，其余地方只放指针**。

## 知识点 3：指针互指 —— 双向导航

- `interface_t.att_node`：从接口回指所属节点（图里虚线）
- `interface_t.link`：从接口找到挂着的链路
- 组合起来就能导航整张图：
  - `intf_remote_end(intf)` → 链路对端接口
  - `get_nbr_node(intf)` → 对端接口的 `att_node` = 邻居路由器

后续 ARP 解析、路由查找都是在这张图上做这种导航。

## 知识点 4：静态库与链接

静态库（`.a`）就是一组 `.o` 的归档（`ar` 打包），链接器按需取用：

```text
graph.c ──gcc -c──▶ graph.o ──ar rcs──▶ libtopo.a ─┐
                                                    ├─gcc -Iinclude -Lbuild -ltopo──▶ testapp
testapp.c ──gcc -c──▶ testapp.o ────────────────────┘
```

- 头文件给**声明**（`-I` 找），`.a` 给**定义**（`-L`/`-l` 找）
- 链接发生在**编译期**，产物拷进可执行文件，运行时不再需要 `.a`
- 这正是后面要面对的"链接"概念的最小实例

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

## 图片

配图由脚本生成后保存在 `images/`（PNG），README 相对路径引用：

- `images/topology.png` —— testapp 构建的三角拓扑
- `images/structs.png` —— 四个结构体的指针/嵌入关系

后续每个 step 目录同样自带 `README.md` + `images/`。
