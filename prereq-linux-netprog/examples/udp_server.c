/*
 * udp_server.c —— 最小 UDP 服务器（课程 packet infra 的"收包端"原型）
 *
 * 配套笔记：../01-udp-socket.md
 * 构建（Linux）：gcc -Wall -Wextra -Werror -std=c11 -O2 -o udp_server udp_server.c
 * 运行：./udp_server ，另开终端跑 ./udp_client
 * 抓包：sudo tcpdump -i lo udp port 4000 -X   （包是真字节流，看得见）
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
    /* SOCK_DGRAM = UDP；返回的 fd 就是"这根网线"的句柄 */
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }

    /* bind 把 fd 钉死在 (IP, 端口) 上——不 bind 的 socket 别人找不到 */
    struct sockaddr_in self;
    memset(&self, 0, sizeof self);
    self.sin_family      = AF_INET;
    self.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  /* 127.0.0.1 */
    self.sin_port        = htons(PORT);             /* 端口必须转网络字节序 */
    if (bind(fd, (struct sockaddr *)&self, sizeof self) < 0) {
        perror("bind");
        return 1;
    }
    printf("listening on 127.0.0.1:%d (UDP)\n", PORT);

    /* UDP 无连接：没有 listen/accept，谁 sendto 过来都能收到。
     * recvfrom 额外带回对端地址——回包就靠它 */
    char buf[BUFLEN];
    struct sockaddr_in peer;
    socklen_t plen = sizeof peer;
    ssize_t n = recvfrom(fd, buf, sizeof buf - 1, 0,
                         (struct sockaddr *)&peer, &plen);
    if (n < 0) { perror("recvfrom"); return 1; }
    buf[n] = '\0';

    char peer_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &peer.sin_addr, peer_ip, sizeof peer_ip);
    printf("got %zd bytes from %s:%d: %s\n",
           n, peer_ip, ntohs(peer.sin_port), buf);

    const char *reply = "ACK";
    if (sendto(fd, reply, strlen(reply), 0,
               (struct sockaddr *)&peer, plen) < 0) {
        perror("sendto");
        return 1;
    }
    close(fd);
    return 0;
}
