/*
 * pthread_demo.c —— 收包线程 + CLI 主线程（课程 packet infra 的线程模型）
 *
 * 配套笔记：../03-pthread.md
 * 构建（Linux）：gcc -Wall -Wextra -Werror -std=c11 -O2 -pthread -o pthread_demo pthread_demo.c
 *   ⚠ 必须带 -pthread（编译宏 + 链接库，缺了可能编译过但行为未定义）
 * 运行：./pthread_demo
 *   - 另开终端 echo hi | nc -u 127.0.0.1 4002 → [rx] 线程打印收包
 *   - 输入 stat 看计数，quit 退出
 *
 * 退出难点：recvfrom 阻塞时主线程的 quit 叫不醒它——
 * 所以收包线程用 select 带 200ms 超时轮询退出标志
 * （真实代码常用 eventfd/self-pipe 立即唤醒，见笔记）。
 */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>

#define PORT 4002

/* 跨线程共享变量：不加保护地并发读写 = 数据竞争 = C 标准里的 UB */
static int             g_stop;
static unsigned long   g_rx_count;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;

static int should_stop(void)
{
    pthread_mutex_lock(&g_lock);
    int s = g_stop;
    pthread_mutex_unlock(&g_lock);
    return s;
}

static void *rx_thread(void *arg)
{
    int ufd = *(int *)arg;
    while (!should_stop()) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(ufd, &rfds);
        struct timeval tv;
        tv.tv_sec  = 0;
        tv.tv_usec = 200000;            /* 200ms：周期性回头看 g_stop */
        int r = select(ufd + 1, &rfds, NULL, NULL, &tv);
        if (r <= 0)
            continue;                   /* 超时：无包，回循环头查退出标志 */

        char buf[1500];
        ssize_t n = recvfrom(ufd, buf, sizeof buf - 1, 0, NULL, NULL);
        if (n < 0)
            continue;
        buf[n] = '\0';

        pthread_mutex_lock(&g_lock);
        g_rx_count++;
        unsigned long c = g_rx_count;
        pthread_mutex_unlock(&g_lock);

        printf("[rx-thread] pkt #%lu, %zd bytes: %s\n", c, n, buf);
    }
    return NULL;
}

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

    pthread_t tid;
    if (pthread_create(&tid, NULL, rx_thread, &ufd) != 0) {
        perror("pthread_create");
        return 1;
    }
    printf("udp:%d, commands: stat / quit\n", PORT);

    char line[128];
    for (;;) {
        printf("cli> ");
        fflush(stdout);                 /* 提示符无换行，必须手动冲 */
        if (!fgets(line, sizeof line, stdin))
            break;
        line[strcspn(line, "\n")] = '\0';
        if (strcmp(line, "quit") == 0)
            break;
        if (strcmp(line, "stat") == 0) {
            pthread_mutex_lock(&g_lock);
            printf("rx_count = %lu\n", g_rx_count);
            pthread_mutex_unlock(&g_lock);
        }
    }

    pthread_mutex_lock(&g_lock);
    g_stop = 1;
    pthread_mutex_unlock(&g_lock);
    pthread_join(tid, NULL);            /* 等收包线程走完最后一轮 */
    close(ufd);
    return 0;
}
