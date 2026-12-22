/*
 * test_graph.c —— libgraph 冒烟测试
 *
 * 建一张 5 顶点的有向图：
 *     0 -> 1, 0 -> 2, 1 -> 3, 2 -> 3, 3 -> 4
 * 验证：
 *   1. 顶点数/边数正确
 *   2. BFS 从 0 出发恰好访问 5 个顶点，且 0 最先、4 最后
 *   3. DFS 恰好访问 5 个顶点
 */
#include "graph.h"
#include <stdio.h>
#include <string.h>

static int order[8];
static int nseen;

static void record(int v, void *ctx)
{
    (void)ctx;
    if (nseen < (int)(sizeof order / sizeof order[0]))
        order[nseen++] = v;
}

static int check(const char *name, int cond)
{
    printf("  [%s] %s\n", cond ? "PASS" : "FAIL", name);
    return cond ? 0 : 1;
}

int main(void)
{
    int fails = 0;

    graph_t *g = graph_create(1);   /* 有向图 */
    if (!g) {
        puts("graph_create failed");
        return 1;
    }

    for (int i = 0; i < 5; i++)
        graph_add_vertex(g);
    graph_add_edge(g, 0, 1, 1);
    graph_add_edge(g, 0, 2, 1);
    graph_add_edge(g, 1, 3, 1);
    graph_add_edge(g, 2, 3, 1);
    graph_add_edge(g, 3, 4, 1);

    puts("graph basics:");
    fails += check("vertex count == 5", graph_vertex_count(g) == 5);
    fails += check("edge count == 5",   graph_edge_count(g) == 5);
    fails += check("invalid edge rejected", graph_add_edge(g, 0, 99, 1) == -1);

    puts("bfs from 0:");
    nseen = 0;
    memset(order, -1, sizeof order);
    graph_bfs(g, 0, record, NULL);
    printf("  visit order:");
    for (int i = 0; i < nseen; i++)
        printf(" %d", order[i]);
    putchar('\n');
    fails += check("visited all 5",  nseen == 5);
    fails += check("0 first",        order[0] == 0);
    fails += check("4 last",         order[nseen - 1] == 4);

    puts("dfs from 0:");
    nseen = 0;
    memset(order, -1, sizeof order);
    graph_dfs(g, 0, record, NULL);
    printf("  visit order:");
    for (int i = 0; i < nseen; i++)
        printf(" %d", order[i]);
    putchar('\n');
    fails += check("visited all 5",  nseen == 5);
    fails += check("0 first",        order[0] == 0);

    /* 无向图：加 0-1 一条边后，从 1 应能遍历回 0 */
    puts("undirected graph:");
    graph_t *ug = graph_create(0);
    graph_add_vertex(ug);
    graph_add_vertex(ug);
    graph_add_edge(ug, 0, 1, 1);
    fails += check("one edge counted once", graph_edge_count(ug) == 1);
    nseen = 0;
    graph_bfs(ug, 1, record, NULL);
    fails += check("1 reaches 0", nseen == 2);
    graph_destroy(ug);

    graph_destroy(g);

    if (fails == 0)
        puts("ALL TESTS PASSED");
    return fails ? 1 : 0;
}
