#ifndef CLI_H
#define CLI_H

/*
 * cli.h —— 命令行接口：拓扑的操作台
 *
 * 核心设计（对应 step-03 README 的决策 2/3/4）：
 *
 * 1. 与 TTY 解耦：命令处理函数不碰 stdin/stdout 全局，
 *    输入输出全走参数——测试把命令字符串直接喂给
 *    cli_dispatch()，输出重定向到 tmpfile 比对。
 *
 * 2. 命令表驱动：每条命令 = 一个匹配模式 + 一个处理函数，
 *    加命令就是表里加一行。模式里的 <尖括号> 是参数位，
 *    匹配任意一个非空白词并收进 argv；其余词必须逐字相等。
 *
 * 3. CLI 只走公开 API（graph.h 里那套），不私拆结构体。
 */

#include "graph.h"
#include <stdio.h>

/* cli_dispatch 返回值 */
enum {
    CLI_RET_OK   = 0,   /* 命令已执行（handler 内的业务错误已自行打印） */
    CLI_RET_ERR  = 1,   /* 未知命令 / 用法错误（已打印提示） */
    CLI_RET_QUIT = 2    /* quit：请求退出 REPL */
};

#define CLI_LINE_MAX   256    /* 单行命令最大长度（含 '\0'） */
#define CLI_MAX_TOKENS 16     /* 一行最多切出多少个词 */

/*
 * cmd_handler_t —— 命令处理函数
 *
 * @topo : 操作的拓扑（库句柄，只走公开 API）
 * @out  : 输出流（交互时是 stdout，测试时是 tmpfile）
 * @argc/argv : 整行切词结果，argv[0] 是命令首词
 * @return : 0 = 成功；
 *           非 0 = 失败（handler 应先自行打印人话错误，
 *                  cli_dispatch 会补打该命令的 usage）；
 *           CMD_RET_QUIT = 请求退出（仅 quit 命令用）
 */
typedef int (*cmd_handler_t)(graph_t *topo, FILE *out,
                             int argc, char *argv[]);

/* handler 专用返回码：请求退出 REPL（映射为对外的 CLI_RET_QUIT） */
#define CMD_RET_QUIT  (-1)

typedef struct {
    const char   *pattern;    /* "config node <node> interface <if> no ip" */
    const char   *usage;      /* help 里显示的一行说明 */
    cmd_handler_t handler;
} cmd_t;

/*
 * cli_dispatch —— 把一行命令字符串派发给匹配的 handler
 *
 * 空行、纯空白行、'#' 开头的注释行直接忽略（返回 CLI_RET_OK，无输出）。
 * line 内容不被修改（内部有界拷贝后切词）。
 *
 * @return : CLI_RET_OK / CLI_RET_ERR / CLI_RET_QUIT
 */
int cli_dispatch(graph_t *topo, FILE *out, const char *line);

/*
 * cli_loop —— REPL 主循环：打印提示符、读行、派发，直到 quit/EOF
 *
 * @in : 输入流（交互时是 stdin；想喂脚本也可以传文件）
 * @out: 输出流（交互时是 stdout）
 */
void cli_loop(graph_t *topo, FILE *in, FILE *out);

#endif /* CLI_H */
