/*
 * graph.c —— 邻接表图实现
 *
 * 内存布局：
 *   graph_t 里一个动态数组 vertices[]，每个顶点挂一条邻接链表（edge 节点）。
 *   顶点 id 就是数组下标，找顶点 O(1)；枚举邻居顺链表走。
 */
#include "graph.h"
#include <stdlib.h>
#include <string.h>

typedef struct edge {
    int              to;
    int              weight;
    struct edge     *next;
} edge_t;

typedef struct {
    edge_t *head;      /* 邻接链表头，NULL = 无出边 */
} vertex_t;

struct graph {
    vertex_t *vertices;
    int       n;          /* 顶点数 */
    int       cap;        /* vertices 数组容量 */
    int       directed;
    int       nedges;     /* 无向图按一条计 */
};

static int add_edge_oneway(graph_t *g, int from, int to, int weight)
{
    edge_t *e = malloc(sizeof *e);
    if (!e)
        return -1;
    e->to     = to;
    e->weight = weight;
    e->next   = g->vertices[from].head;
    g->vertices[from].head = e;
    return 0;
}

graph_t *graph_create(int directed)
{
    graph_t *g = calloc(1, sizeof *g);
    if (!g)
        return NULL;
    g->directed = !!directed;
    return g;
}

void graph_destroy(graph_t *g)
{
    if (!g)
        return;
    for (int i = 0; i < g->n; i++) {
        edge_t *e = g->vertices[i].head;
        while (e) {
            edge_t *next = e->next;
            free(e);
            e = next;
        }
    }
    free(g->vertices);
    free(g);
}

int graph_add_vertex(graph_t *g)
{
    if (!g)
        return -1;
    if (g->n == g->cap) {
        int newcap = g->cap ? g->cap * 2 : 8;
        vertex_t *nv = realloc(g->vertices, (size_t)newcap * sizeof *nv);
        if (!nv)
            return -1;
        memset(nv + g->cap, 0, (size_t)(newcap - g->cap) * sizeof *nv);
        g->vertices = nv;
        g->cap = newcap;
    }
    return g->n++;
}

int graph_add_edge(graph_t *g, int from, int to, int weight)
{
    if (!g || from < 0 || from >= g->n || to < 0 || to >= g->n)
        return -1;
    if (add_edge_oneway(g, from, to, weight) < 0)
        return -1;
    if (!g->directed && add_edge_oneway(g, to, from, weight) < 0)
        return -1;
    g->nedges++;
    return 0;
}

int graph_vertex_count(const graph_t *g) { return g ? g->n : -1; }
int graph_edge_count(const graph_t *g)   { return g ? g->nedges : -1; }

void graph_bfs(const graph_t *g, int start, graph_visit_fn visit, void *ctx)
{
    if (!g || !visit || start < 0 || start >= g->n || g->n == 0)
        return;

    char *visited = calloc((size_t)g->n, 1);
    int  *queue   = malloc((size_t)g->n * sizeof *queue);
    if (!visited || !queue) {
        free(visited);
        free(queue);
        return;
    }

    int qhead = 0, qtail = 0;
    visited[start] = 1;
    queue[qtail++] = start;

    while (qhead < qtail) {
        int v = queue[qhead++];
        visit(v, ctx);
        for (edge_t *e = g->vertices[v].head; e; e = e->next) {
            if (!visited[e->to]) {
                visited[e->to] = 1;
                queue[qtail++] = e->to;
            }
        }
    }

    free(visited);
    free(queue);
}

static void dfs_visit(const graph_t *g, int v, char *visited,
                      graph_visit_fn visit, void *ctx)
{
    visited[v] = 1;
    visit(v, ctx);
    for (edge_t *e = g->vertices[v].head; e; e = e->next)
        if (!visited[e->to])
            dfs_visit(g, e->to, visited, visit, ctx);
}

void graph_dfs(const graph_t *g, int start, graph_visit_fn visit, void *ctx)
{
    if (!g || !visit || start < 0 || start >= g->n || g->n == 0)
        return;
    char *visited = calloc((size_t)g->n, 1);
    if (!visited)
        return;
    dfs_visit(g, start, visited, visit, ctx);
    free(visited);
}
