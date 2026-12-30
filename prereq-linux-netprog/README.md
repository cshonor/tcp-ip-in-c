# prereq-linux-netprog —— 课程 #4 的系统编程三前置

> 课程的 Packet Exchange Infra（#5）用**真 UDP socket 当网线**：
> 接口 = localhost 的一个 UDP 端口，`send_pkt_out` = 真 `sendto()`。
> 所以课程在 #4 开头列了三个前置：UDP socket、select、C 多线程。
> 本仓 step-04 用函数调用 + RX 环达到了同样的语义（可移植、时序确定），
> 但这三件套本身是系统编程的硬通货（TLPI 56-61 / 63 / 29-33 章），
> 也是将来 TUN/TAP 上真机、wireshark 抓真包的必经之路。
> 这三篇就是补齐它们。

| 篇 | 内容 | 在课程 infra 里的角色 | TLPI 对照 |
|---|---|---|---|
| [01](01-udp-socket.md) | UDP socket：sendto/recvfrom | 接口 = UDP 端口对，发包 = 真 sendto | ch 56-61 |
| [02](02-select.md) | select：一个线程等多个 fd | CLI(stdin) 与 N 个收包 socket 同时监听 | ch 63 |
| [03](03-pthread.md) | pthread：收包线程 + CLI 主线程 | 包真正"异步"到达 | ch 29-33 |

## 与本仓 step-04 的对照

| 课程做法（真 socket） | 本仓做法（函数调用） | 各自赢在哪 |
|---|---|---|
| sendto() 走内核协议栈 | `intf_remote_end()` + 直接调用 | 课程：wireshark 抓真包、与真协议栈互通；本仓：Windows 可编可测、零依赖 |
| select 等多路 fd | `comm_pump()` 显式收包 | 本仓：时序完全确定，测试可断言"泵前没收到" |
| pthread 收包线程 | 单线程 REPL，无线程 | 本仓：无锁、无数据竞争、无线程调度噪声 |

两条路不是对错，是**仿真精度 vs 可测性/可移植性**的取舍。
本仓先走可测的路，socket 化留作上真机（TUN/TAP）时的后端替换。

## 示例代码（examples/）

| 文件 | 演示 | 构建（Linux） |
|---|---|---|
| `udp_server.c` / `udp_client.c` | 最小 UDP 一问一答 | `gcc -Wall -Wextra -Werror -std=c11 -O2 -o udp_server udp_server.c` |
| `select_demo.c` | 单线程同时等 stdin + UDP | 同上 |
| `pthread_demo.c` | 收包线程 + CLI 主线程 | 同上 + **`-pthread`**（不能省） |

四个示例已在 Linux gcc 13.3 上以 `-Wall -Wextra -Werror` 核验编译零告警
（经 Compiler Explorer，本机 Windows 无 POSIX 环境）。
真机运行：任意 Linux / Raspberry Pi 5；跑起来后用
`sudo tcpdump -i lo udp port 400X -X` 能看到真包。
