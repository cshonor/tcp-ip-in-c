/*
 * select_demo.c —— 一个线程同时等 stdin 和 UDP socket
 *                 （课程"CLI + 收包"单进程模型的原型）
 *
 * 配套笔记：../02-select.md
 * 构建（Linux）：gcc -Wall -Wextra -Werror -std=c11 -O2 -o select_demo select_demo.c
 * 运行：./select_demo ，然后：
 *   - 直接敲一行字回车     → 看到 stdin 就绪
 *   - 另开终端 echo hi | nc -u 127.0.0.1 4001 → 看到 udp 就绪
 *   - 输入 quit 退出
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>

#define PORT 4001

int main(void)
{
    int ufd = socket(AF_INET, SOCK_DGRAM, 0);
    if (ufd < 0) { perror("socket"); return 1; }

    struct sockaddr_in self;
    memset(&self, 0, sizeof self);
    self.sin_family      = AF_INET;
    self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    self.sin_port        = htons(PORT);
    if (bind(ufd, (struct sockaddr *)&self, sizeof self) < 0) {
        perror("bind");
        return 1;
    }
    printf("select demo: watching stdin + udp:%d, 'quit' to exit\n", PORT);

    for (;;) {
        /* fd_set 是 fd 的位图：select 返回后会被改写成"就绪集"，
         * 所以每轮必须重新 FD_ZERO + FD_SET */
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        FD_SET(ufd, &rfds);
        int nfds = ufd + 1; /* 参数 1 = 集合里最大 fd + 1（历史遗留设计） */

        int r = select(nfds, &rfds, NULL, NULL, NULL); /* NULL = 无限等 */
        if (r < 0) { perror("select"); return 1; }

        if (FD_ISSET(STDIN_FILENO, &rfds)) {
            char line[128];
            if (!fgets(line, sizeof line, stdin))
                break;                      /* EOF */
            line[strcspn(line, "\n")] = '\0';
            printf("stdin ready: %s\n", line);
            if (strcmp(line, "quit") == 0)
                break;
        }
        if (FD_ISSET(ufd, &rfds)) {
            char buf[1500];
            ssize_t n = recvfrom(ufd, buf, sizeof buf - 1, 0, NULL, NULL);
            if (n >= 0) {
                buf[n] = '\0';
                printf("udp ready: %zd bytes: %s\n", n, buf);
            }
        }
    }
    close(ufd);
    return 0;
}
