/*
 * main.c —— 从库里取标准实验拓扑，把控制权交给 CLI
 *
 * 拓扑由库的 build_triangle_topo()（step-02 src/topo.c）构建：
 * 三路由器三角，地址规划见 topo.c 头注释。
 * 后续会从配置文件加载——加载器只是"把文件行翻译成建图 API 调用"。
 */
#include "cli.h"
#include <stdio.h>

int main(void)
{
    graph_t *topo = build_triangle_topo();
    if (!topo) {
        fputs("build topology failed\n", stderr);
        return 1;
    }
    puts("TCP/IP stack playground —— help 查看命令，quit 退出");
    cli_loop(topo, stdin, stdout);
    destroy_graph(topo);
    return 0;
}
