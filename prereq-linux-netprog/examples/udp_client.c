/*
 * udp_client.c —— 最小 UDP 客户端：发一个数据报，等一个回复
 *
 * 配套笔记：../01-udp-socket.md
 * 构建（Linux）：gcc -Wall -Wextra -Werror -std=c11 -O2 -o udp_client udp_client.c
 * 运行：先起 ./udp_server ，再 ./udp_client
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

#define PORT   4000
#define BUFLEN 1500

int main(void)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }

    /* 客户端不用 bind——内核自动分配临时端口（ephemeral port） */
    struct sockaddr_in dst;
    memset(&dst, 0, sizeof dst);
    dst.sin_family = AF_INET;
    dst.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    dst.sin_port = htons(PORT);

    /* UDP 每次发送都要带对端地址（无连接，socket 不记"对方是谁"） */
    const char *msg = "hello udp";
    if (sendto(fd, msg, strlen(msg), 0,
               (struct sockaddr *)&dst, sizeof dst) < 0) {
        perror("sendto");
        return 1;
    }

    /* 不关心对端地址：recvfrom 后两个参数传 NULL */
    char buf[BUFLEN];
    ssize_t n = recvfrom(fd, buf, sizeof buf - 1, 0, NULL, NULL);
    if (n < 0) { perror("recvfrom"); return 1; }
    buf[n] = '\0';
    printf("reply: %s\n", buf);

    close(fd);
    return 0;
}
