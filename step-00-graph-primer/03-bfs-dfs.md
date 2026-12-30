# 03 · BFS / DFS：图的两种走法

```text
        A                BFS（队列）：A → B → C → D → E → F
      ╱   ╲              DFS（栈）  ：A → B → D → E → C → F
     B     C
   ╱ ╲     ║
  D   E    F
```

上一篇解决了"图怎么存"（[02](02-graph-storage.md)），
这篇解决"图怎么走"。BFS 和 DFS 是所有图算法的两个原子操作——
路由泛洪、环检测、拓扑排序、连通分量，全是它俩的变种。
先讲清楚它们各自是什么，再讲实现里的坑。

## 3.1 BFS 是什么：一圈一圈扩散的波前

**广度优先搜索（Breadth-First Search）**：从起点出发，
先访问所有"距离 1"的邻居，再访问所有"距离 2"的邻居……
像水面涟漪，一圈一圈向外扩。

```text
  第 0 圈：A
  第 1 圈：B C          ← A 的邻居
  第 2 圈：D E F        ← B、C 的邻居（A 已访问，跳过）

        A
      ╱   ╲              访问顺序：A → B → C → D → E → F
     B     C
   ╱ ╲     ║
  D   E    F
```

实现只需要一个**队列（FIFO）**：

```
visit(start)；入队 start
while (队列非空) {
    u = 出队
    for (u 的每个邻居 v)
        if (v 未访问) { visit(v)；入队 v }
}
```

队列的 FIFO 性质保证"先入队的（近处）先出队"，
所以遍历严格按距离分层——这是 §3.4 最短跳数性质的来源。

**C 实现**（基于 [02](02-graph-storage.md) 的邻接表 `al_graph_t`）：

```c
/*
 * BFS——队列用定长数组 + 头尾下标，容量 = V（见 §3.3：无重复入队时
 * 队列里最多 V 个顶点，按 V 开数组即可，无需动态扩容）。
 */
static void bfs(const al_graph_t *g, int start,
                void (*visit)(int v, void *ctx), void *ctx)
{
    /* 两块堆内存的分工与配合：
     *   visited —— calloc 开 n 字节，下标即顶点号（0..n-1），
     *               记"谁已访问"；calloc 自动清 0 = 全体未访问，
     *               省掉初始化循环。
     *   queue   —— malloc 开 n 个 int，存"待访问"的顶点号，
     *               先进先出（FIFO）：先到的邻居先被展开，
     *               所以遍历是一层一层向外扩的。
     * 配合方式：visited 回答"要不要进 queue"（没访问过才入队，
     * 入队同时打标记），queue 回答"下一个看谁"。
     * 容量能开 n 的依据：入队时才打标记 ⇒ 每个顶点最多入队一次。 */
    char *visited = calloc(g->n, 1);        /* 教学用字节数组；
                                               生产用位图（§3.3） */
    int  *queue   = malloc(g->n * sizeof *queue);
    int   head = 0, tail = 0;

    visited[start] = 1;                     /* ★ 入队时打标记 */
    queue[tail++]  = start;

    while (head < tail) {
        int u = queue[head++];              /* 出队 */
        visit(u, ctx);
        for (const edge_t *e = g->heads[u]; e; e = e->next) {
            if (!visited[e->to]) {
                visited[e->to] = 1;         /* ★ 入队时打标记 */
                queue[tail++] = e->to;      /* 入队 */
            }
        }
    }
    free(visited);
    free(queue);
}
```

**网络翻译**：ARP 泛洪、OSPF 的 LSA 扩散就是物理世界里的 BFS——
交换机"从收进口以外每个端口转发一次"= 把邻居入队；
"已转发的帧不再转"= visited 标记。

## 3.2 DFS 是什么：一条路走到黑，撞墙再回头

**深度优先搜索（Depth-First Search）**：从起点出发，
沿着一条边走到尽头，走不动了就退回上一个岔路口，
换一条没走过的边继续走到底。像走迷宫的"右手法则"。

```text
        A
      ╱   ╲              访问顺序：A → B → D → E → C → F
     B     C             （到 D 后无路 → 回退 B → 进 E；
   ╱ ╲     ║               E 无路 → 一路退回 A → 进 C → F）
  D   E    F
```

实现只需要一个**栈**——或者用函数调用栈（递归），两者等价：

```
DFS(u):
    visit(u)
    for (u 的每个邻居 v)
        if (v 未访问) DFS(v)        ← 递归 = 隐式压栈
```

**C 实现**（递归版与显式栈版各一份）：

```c
/* 递归版：代码最短，调用栈替你干活。
 * 注意爆栈风险——图很深（如 10⁵ 顶点的链）时递归层数 = 链长，
 * Linux 默认 8 MB 栈扛不住；教学与中等规模图随便用。 */
static void dfs_rec(const al_graph_t *g, int u, char *visited,
                    void (*visit)(int v, void *ctx), void *ctx)
{
    visited[u] = 1;
    visit(u, ctx);
    for (const edge_t *e = g->heads[u]; e; e = e->next)
        if (!visited[e->to])
            dfs_rec(g, e->to, visited, visit, ctx);
}

/* 显式栈版：栈在堆里，深图安全。容量 = E 的保守上界
 * （同一顶点可能多次入栈，与 BFS 的"入队时打标记"不同，
 * 这里标记在出栈时打，所以栈可以比 V 大）。 */
static void dfs_iter(const al_graph_t *g, int start,
                     void (*visit)(int v, void *ctx), void *ctx)
{
    /* 两块堆内存的分工与配合（对照上面 BFS 看，结构一样、语义不同）：
     *   visited —— calloc 开 n 字节，下标即顶点号，记"谁已访问"，
     *               自动清 0 省初始化。角色与 BFS 完全相同。
     *   stack   —— malloc 开 m+1 个 int，存"待访问"的顶点号，
     *               后进先出（LIFO）：最后压入的邻居最先弹出，
     *               所以遍历是沿一条边一路深钻；"回溯"不需要
     *               任何代码——弹栈弹出的天然就是最近一个
     *               没走完的岔路口。
     * 配合方式：visited 回答"弹出来的还要不要处理"（已访问就丢弃），
     * stack 回答"下一个看谁"。
     * 容量必须开 m+1 的依据：压栈前只查不标（标记推迟到出栈时），
     * 同一顶点可被多个邻居重复压栈，压栈总次数以边数 m 为上界——
     * 这与 BFS"入队即标记、队列开 n 就够"形成对照。 */
    char *visited = calloc(g->n, 1);
    int  *stack   = malloc((g->m + 1) * sizeof *stack);
    int   top     = 0;

    stack[top++] = start;
    while (top > 0) {
        int u = stack[--top];               /* 弹栈 */
        if (visited[u]) continue;           /* 已在栈里重复 → 跳过 */
        visited[u] = 1;                     /* ★ 出栈时打标记 */
        visit(u, ctx);
        for (const edge_t *e = g->heads[u]; e; e = e->next)
            if (!visited[e->to])
                stack[top++] = e->to;       /* 压栈 */
    }
    free(visited);
    free(stack);
}
```

**网络翻译**：DFS 是"探测"的模型——traceroute 逐跳深入、
递归解析 DNS、组播树从源向叶子逐层建立状态，都是深度优先。
它走到最深处才发现"此路不通"的特性，
正好是 §3.5 回边检测（找环）的天然探针。

## 3.3 实现的三个硬细节

| 细节 | 要求 | 翻车后果 |
|---|---|---|
| visited 标记 | BFS **入队时打**，不是出队时打 | 同一顶点多次入队，稠密图上队列爆炸成指数级 |
| visited 的存储 | 顶点是连续 int id → **位图**（每顶点 1 bit，10⁶ 顶点 = 125 KB） | bool 数组浪费 8 倍内存；set 慢一个数量级 |
| 队列/栈容量 | BFS 队列上限是 V（无重复入队时） | 数组按 V 开，不能按 E 开 |

注意 DFS 显式栈版和 BFS 的标记时机不同（出栈时打 vs 入队时打），
所以栈容量按 E 开、队列容量按 V 开——
上面的代码注释里各标了一颗 ★，对照着看。

## 3.4 BFS 的最短跳数性质（带证明思路）

**定理**：无权图上，BFS 首次访问顶点 v 时经过的边数 = start 到 v 的最少边数。

证明思路（归纳）：BFS 按"距 start 的边数"分层扩展——第 k 层入队的顶点
距离恰好是 k。队列 FIFO 保证：距离 k 的全部出队后，距离 k+1 的才开始出队；
而一个未访问邻居的距离既不可能 ≤ k（否则已被访问），只能是 k+1。∎

**网络翻译**：ARP 的二层泛洪就是 BFS 的物理实现——
交换机"从收进口以外的端口各转发一次"等价于入队时打 visited；
帧最先到达目标的路径即跳数最少路径。
这也解释了环路为什么必须破（STP）：环让"首次访问"不再终止。

## 3.5 DFS 的副产品：回边与拓扑序

DFS 沿一条道走到黑，天然把边分成树边/回边/前向边/交叉边。
**回边存在 ⇔ 图里有环**——检测二层环路的算法原型。

DAG 上按"完成时间逆序"输出顶点 = **拓扑排序**：
协议栈启动顺序（链路层 → IP → TCP）就是依赖 DAG 的一个拓扑序
（见 [01 §1.6](01-graph-definition.md)）。
"先启动谁"从来不是拍脑袋，是图算出来的。

## 3.6 复杂度口径（对齐 [01 §1.11](01-graph-definition.md)）

BFS/DFS 都是 O(V+E)：每顶点入队一次、每边检查一次。
稀疏图上 ≈ O(V)——**图算法在稀疏图上便宜得反直觉**，
这也是链路状态路由协议敢全网泛洪 LSA 的底气。

---

上一篇：[02 · 存法](02-graph-storage.md) ·
下一篇：[04 · 图 1：路由 = 带权有向图上的最短路](04-routing.md)
