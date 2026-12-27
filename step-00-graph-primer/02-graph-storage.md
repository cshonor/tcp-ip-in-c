# 02 · 存法：三种，第三种是高性能场景的正解（含 C 实现）

图的密度（见 [01 §1.11](01-graph-definition.md)）决定存法。
互联网拓扑是极稀疏图，但"稀疏"不等于"随便存都行"——
三种存法的差距在**缓存行为**上，不在大 O 上。
每种存法都给出可编译的 C 骨架，风格对齐 Step 1。

示例图（三篇共用）：

```text
  v0 ──(1)── v1
  │          │
 (2)        (1)
  │          │
  v3 ──(5)── v2       V = 4, E = 4（无向，按两条有向记录存）
```

## 2.1 邻接矩阵 `adj[N][N]`

| 性质 | 值 |
|---|---|
| 空间 | O(N²)——N=10⁵ 时 int 矩阵 = 40 GB，直接出局 |
| 查边 u→v | O(1)，一次下标 |
| 枚举邻居 | O(N)，扫整行，不管有几个真邻居 |
| 缓存行为 | 查单条边很好（一次访存）；遍历极烂（整行 99.9% 是 0，缓存行全浪费） |

```c
/*
 * 邻接矩阵——直观但烧内存。NO_EDGE 用 0 表示"无边"，
 * 代价是真实边权不能为 0（网络场景权恒为正，可接受）。
 */
#include <string.h>

#define MAXV 8

typedef struct {
    int adj[MAXV][MAXV];   /* adj[u][v] = 边权；0 = 无边 */
    int n;                 /* 顶点数 */
} mat_graph_t;

static void mat_init(mat_graph_t *g, int n)
{
    memset(g->adj, 0, sizeof g->adj);
    g->n = n;
}

/* 无向边：两个方向各写一次（握手定理在这里兑现） */
static void mat_add_edge(mat_graph_t *g, int u, int v, int w)
{
    g->adj[u][v] = w;
    g->adj[v][u] = w;
}

/* 枚举 u 的邻居：O(N)，不管真邻居有几个，整行都得扫 */
static void mat_foreach_nbr(const mat_graph_t *g, int u,
                            void (*visit)(int v, int w, void *ctx),
                            void *ctx)
{
    for (int v = 0; v < g->n; v++)
        if (g->adj[u][v] != 0)
            visit(v, g->adj[u][v], ctx);
}
```

注意 `mat_foreach_nbr` 的循环：N=10⁵、平均度 4 的图上，
每次枚举邻居要白读 99,996 个 0——**这就是"稀疏图上矩阵出局"的代码级原因**。
只在小而稠密的图上用。网络拓扑永远不用它。

## 2.2 邻接表（本仓 Step 1 的选法）

每个顶点挂一条链表，里面是它真实的出边：

```text
v0 → [ (1, w=1) → (3, w=2) → NULL ]
v1 → [ (0, w=1) → (2, w=1) → NULL ]
v2 → [ (1, w=1) → (3, w=5) → NULL ]
v3 → [ (0, w=2) → (2, w=5) → NULL ]
```

| 性质 | 值 |
|---|---|
| 空间 | O(V+E)，只存真实边 |
| 查边 u→v | O(deg(u))，顺链表找 |
| 枚举邻居 | O(deg(u))，链表天然就是邻居列表——**BFS/DFS 的理想输入** |
| 缓存行为 | 指针追逐：每个节点一次堆指针解引用，**访存模式不可预测**，预取器帮不上忙 |

```c
/*
 * 邻接表——教学与原型阶段的正解。
 * 错误约定：指针型返回，失败 NULL，不设 errno，调用方判空。
 */
#include <stdlib.h>

typedef struct edge {
    int         to;      /* 这条边指向谁        */
    int         w;       /* 边权（延迟/代价）   */
    struct edge *next;   /* 同一起点的下一条边  */
} edge_t;

typedef struct {
    edge_t **heads;      /* heads[v] = v 的出边链表头（数组，长度 n） */
    int      n;          /* 顶点数 */
    int      m;          /* 有向记录数（无向图 = 2×物理边数） */
} al_graph_t;

static al_graph_t *al_create(int n)
{
    al_graph_t *g = malloc(sizeof *g);
    if (!g) return NULL;
    g->heads = calloc(n, sizeof *g->heads);  /* calloc：全 NULL = 全空表 */
    if (!g->heads) { free(g); return NULL; }
    g->n = n;
    g->m = 0;
    return g;
}

/*
 * 头插法加一条有向边 u→v。
 * 头插让邻接表顺序 = 加边逆序——教学场景无所谓，
 * 但别在代码里依赖这个顺序（它是实现细节，不是接口承诺）。
 */
static int al_add_directed(al_graph_t *g, int u, int v, int w)
{
    edge_t *e = malloc(sizeof *e);
    if (!e) return -1;
    e->to   = v;
    e->w    = w;
    e->next = g->heads[u];
    g->heads[u] = e;
    g->m++;
    return 0;
}

/* 无向边 = 两条反向记录（见 01 §1.1：一根网线两条方向） */
static int al_add_edge(al_graph_t *g, int u, int v, int w)
{
    if (al_add_directed(g, u, v, w) != 0) return -1;
    if (al_add_directed(g, v, u, w) != 0) return -1;  /* 严格说要回滚，教学从简 */
    return 0;
}

/* 枚举 u 的邻居：O(deg(u))，一个多余的元素都不碰 */
static void al_foreach_nbr(const al_graph_t *g, int u,
                           void (*visit)(int v, int w, void *ctx),
                           void *ctx)
{
    for (const edge_t *e = g->heads[u]; e; e = e->next)
        visit(e->to, e->w, ctx);
}

static void al_destroy(al_graph_t *g)
{
    for (int u = 0; u < g->n; u++) {
        edge_t *e = g->heads[u];
        while (e) { edge_t *next = e->next; free(e); e = next; }
    }
    free(g->heads);
    free(g);
}
```

和矩阵版对着看：同样的示例图，矩阵版 `mat_foreach_nbr` 固定扫 4 个槽位，
邻接表版 `al_foreach_nbr` 只碰真实边——**枚举成本从 O(N) 降到 O(deg)**，
这就是稀疏图的选择。

缺点不回避：每条边一次 `malloc`，节点在堆里**散落分配**，
`e = e->next` 每一步都可能是一次 cache miss（指针追逐，
访存模式不可预测，预取器帮不上忙）。
教学和小规模图无所谓；**性能敏感时这是要被优化掉的第一件事**。

## 2.3 CSR（Compressed Sparse Row）——遍历性能的终局

把邻接表"拍平"成两个紧密数组：

```text
offsets[V+1] = { 0, 2, 4, 6, 8 }     ← 顶点 v 的出边从 offsets[v] 开始
edges[E]     = { 1, 3, 0, 2, 1, 3, 0, 2 }   ← 所有边目标紧密排列
weights[E]   = { 1, 2, 1, 1, 1, 5, 2, 5 }   ← 权重开平行数组（同下标）
                └──v0──┘ └─v1─┘ └─v2─┘ └─v3─┘
```

顶点 v 的邻居 = `edges[offsets[v] .. offsets[v+1])`，一个连续区间。

| 性质 | 值 |
|---|---|
| 空间 | O(V+E)，且**零指针**（省掉每节点 8 字节 next 指针 + malloc 元数据） |
| 枚举邻居 | 连续内存正向扫描——**硬件预取器全自动工作**，这是它拉开数量级差距的原因 |
| 查边 | O(deg)；邻居有序可二分 → O(log deg) |
| 修改 | **极贵**：插一条边要移动后面所有元素。所以叫"压缩"——一次性构建，之后只读 |

> CSR 这个名字来自稀疏矩阵计算：它就是**稀疏矩阵的行压缩存法**
> （稀疏矩阵是"绝大多数元素为 0 的矩阵"，邻接矩阵正是其中之一），
> 图论借过来表示稀疏图。offsets/edges 对应教科书里的
> row_ptr/col_ind，weights 对应 value 数组。

```c
/*
 * CSR——构建期收集，一次性拍平，之后只读。
 * offsets[] 长度 V+1（哨兵设计：第 V 项恒为 E，循环不用特判末尾）。
 */
#include <stdlib.h>
#include <string.h>

typedef struct {
    int *offsets;   /* [V+1] 顶点 v 的出边区间起点          */
    int *edges;     /* [E]   所有出边目标，按顶点紧密排列   */
    int *weights;   /* [E]   与 edges 平行的权重数组        */
    int  n;         /* 顶点数                               */
    int  m;         /* 有向记录数                           */
} csr_graph_t;

/*
 * 从邻接表构建 CSR。两遍扫描：
 *   第 1 遍：数每个顶点的度 → 前缀和出 offsets
 *   第 2 遍：按 offsets 把边填进连续区间
 * 返回 NULL 表示内存失败；成功后 src 可以就地销毁。
 */
static csr_graph_t *csr_build(const al_graph_t *src)
{
    csr_graph_t *g = malloc(sizeof *g);
    if (!g) return NULL;
    g->n = src->n;
    g->m = src->m;

    g->offsets = malloc((g->n + 1) * sizeof *g->offsets);
    g->edges   = malloc(g->m * sizeof *g->edges);
    g->weights = malloc(g->m * sizeof *g->weights);
    if (!g->offsets || !g->edges || !g->weights) {
        free(g->offsets); free(g->edges); free(g->weights);
        free(g);
        return NULL;
    }

    /* 第 1 遍：度数 → 前缀和（offsets[0]=0，offsets[v+1]=offsets[v]+deg(v)） */
    g->offsets[0] = 0;
    for (int u = 0; u < g->n; u++) {
        int deg = 0;
        for (const edge_t *e = src->heads[u]; e; e = e->next)
            deg++;
        g->offsets[u + 1] = g->offsets[u] + deg;
    }

    /* 第 2 遍：fill[v] 游标从 offsets[v] 出发，逐条写入 */
    int *fill = malloc(g->n * sizeof *fill);
    if (!fill) { /* 释放从略 */ return NULL; }
    memcpy(fill, g->offsets, g->n * sizeof *fill);

    for (int u = 0; u < g->n; u++) {
        for (const edge_t *e = src->heads[u]; e; e = e->next) {
            int slot        = fill[u]++;
            g->edges[slot]   = e->to;
            g->weights[slot] = e->w;
        }
    }
    free(fill);
    return g;
}

/*
 * 枚举 u 的邻居：连续区间正向扫描。
 * 没有指针解引用，没有 next——预取器在我们读到一半时
 * 就已经把后面的缓存行拉进来了。
 */
static void csr_foreach_nbr(const csr_graph_t *g, int u,
                            void (*visit)(int v, int w, void *ctx),
                            void *ctx)
{
    for (int i = g->offsets[u]; i < g->offsets[u + 1]; i++)
        visit(g->edges[i], g->weights[i], ctx);
}
```

把 `csr_foreach_nbr` 和 `al_foreach_nbr` 的循环体对着看：
一个是 `i++`（步长恒为 1 的数组下标），一个是 `e = e->next`
（不可预测的堆跳转）——**大 O 完全相同，墙钟时间差一个数量级**，
差距全部来自缓存。

**选型规律**（值得背）：
**构建期用邻接表（好改），运行期转 CSR（好遍历）。**
这是图计算框架（Galois、Ligra）和 HFT 行情拓扑的标准做法：
开盘前把拓扑/路由表拍平，盘中零分配、零指针追逐。
Step 1 的邻接表是教学正解；后面做路由缓存或组播树查找结构时，
会亲眼看到"拍平"的收益。

## 2.4 三种存法一页对照

| | 邻接矩阵 | 邻接表 | CSR |
|---|---|---|---|
| 空间 | O(V²) | O(V+E) | O(V+E)，零指针 |
| 枚举邻居 | O(V)，扫全行 | O(deg)，指针追逐 | O(deg)，连续扫描 |
| 增删边 | O(1) | O(1) 头插 | **极贵**（整体搬移） |
| 缓存友好 | 单查好/遍历烂 | 差 | **极好** |
| 适用 | 小而稠密 | 构建期/教学 | 运行期只读遍历 |

---

上一篇：[01 · 图是什么](01-graph-definition.md) ·
下一篇：[03 · BFS / DFS：不只是"两种走法"](03-bfs-dfs.md)
