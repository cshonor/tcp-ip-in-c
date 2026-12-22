# step-01-static-graph —— 静态图库（libgraph.a）

TCP/IP 协议栈的第一步不是网络代码，是**数据结构地基**：
路由表、连接跟踪、拓扑抽象，本质都是图。本目录把图做成一个
**静态库**（`libgraph.a`），后续 Step 直接 `-lgraph` 链接复用。

## 内容

```text
include/graph.h    对外 API（头文件即文档）
src/graph.c        邻接表实现
tests/test_graph.c 冒烟测试（建图 / BFS / DFS / 无向图反向可达）
Makefile           打静态库 + 跑测试
```

## API 速览

| 函数 | 作用 |
|---|---|
| `graph_create(directed)` / `graph_destroy` | 创建/销毁；`directed=0` 为无向图（自动补反向边） |
| `graph_add_vertex` | 加顶点，返回从 0 递增的 id |
| `graph_add_edge(g, from, to, weight)` | 加边（带权，默认传 1） |
| `graph_bfs` / `graph_dfs` | 从某顶点遍历，回调里拿到访问顺序 |

## 构建与测试

```bash
make            # 产出 build/libgraph.a（cc + ar，Linux 原生工具链）
make test       # 编译并运行冒烟测试
```

本目录按 Linux 环境构建（gcc/clang + ar 均可，`make CC=clang` 可切换）。
历史 Windows 笔记（clang + llvm-ar）：`CC ?=` 会被 make 内置默认值 `cc`
顶住，要用 `=`；clang 的 MSVC 驱动模式下 `-lgraph` 会去找 `graph.lib`，
需直接给 `.a` 文件路径链接。

## 链接进后续 Step

```makefile
CFLAGS += -I../step-01-static-graph/include
LDFLAGS += -L../step-01-static-graph/build -lgraph
```

## 为什么值得单独一步

静态库（`.a`）就是一组 `.o` 的归档（`ar` 打包），链接器按需取用——
这正是后面要面对的"链接"概念的最小实例：头文件给声明、`.a` 给定义、
`-I` 找声明、`-L`/`-l` 找定义。和 stm32-rtos 里手写链接脚本那条线接得上。
