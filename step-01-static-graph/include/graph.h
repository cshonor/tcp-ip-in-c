#ifndef GRAPH_H
#define GRAPH_H

/*
 * graph.h —— 静态图库（邻接表实现）
 *
 * 顶点用整数 id（0, 1, 2, ...）标识，边有权（默认 1）。
 * 支持有向/无向图，提供 BFS / DFS 遍历（访问顺序由回调交给调用者）。
 *
 * 所有函数出错返回 -1（或 NULL），成功返回 0 / 非负值。
 */

typedef struct graph graph_t;

/* 遍历回调：v 是当前访问到的顶点 id，ctx 是调用者透传的上下文指针 */
typedef void (*graph_visit_fn)(int v, void *ctx);

/* 创建/销毁。directed 非 0 = 有向图，0 = 无向图（加边自动加反向边） */
graph_t *graph_create(int directed);
void     graph_destroy(graph_t *g);

/* 加一个顶点，返回它的 id（从 0 开始递增）；失败返回 -1 */
int graph_add_vertex(graph_t *g);

/* 加边 from -> to（无向图自动补反向边），权为 weight；失败返回 -1 */
int graph_add_edge(graph_t *g, int from, int to, int weight);

int graph_vertex_count(const graph_t *g);
int graph_edge_count(const graph_t *g);   /* 无向图按一条边计 */

/* 从 start 出发广度/深度优先遍历，对每个顶点恰好调用一次 visit */
void graph_bfs(const graph_t *g, int start, graph_visit_fn visit, void *ctx);
void graph_dfs(const graph_t *g, int start, graph_visit_fn visit, void *ctx);

#endif /* GRAPH_H */
