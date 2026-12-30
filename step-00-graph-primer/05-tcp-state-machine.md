# 05 · 图 2：TCP 状态机 = 一张 11 个顶点的有向图（协议栈里"最图"的图）

RFC 793 定义 11 个状态顶点；边 = 事件（收包/发包/超时）。
完整主转移表（主线 + 关键支线）：

```text
CLOSED
  │ 主动 open, 发 SYN                │ 被动 open（listen）
  ▼                                  ▼
SYN_SENT                        LISTEN
  │ 收 SYN+ACK, 发 ACK               │ 收 SYN, 发 SYN+ACK
  ▼                                  ▼
ESTABLISHED ◀──── 收 ACK ──── SYN_RCVD
  │
  ├─ 发 FIN（主动关）─→ FIN_WAIT_1 ─ 收 ACK ─→ FIN_WAIT_2 ─ 收FIN,发ACK ─→ TIME_WAIT ─2MSL─→ CLOSED
  │                        │
  │                        └─ 收 FIN,发ACK ─→ CLOSING ─ 收 ACK ─→ TIME_WAIT
  │
  └─ 收 FIN,发ACK（被动关）─→ CLOSE_WAIT ─ 应用close,发FIN ─→ LAST_ACK ─ 收ACK ─→ CLOSED

同时打开：SYN_SENT ─ 收 SYN,发SYN+ACK ─→ SYN_RCVD（两端都当主动方）
任意状态 ─ 收 RST ─→ CLOSED（LISTEN 例外：RST 被忽略，停在 LISTEN）
```

## 顶点分类

| 顶点类别 | 含义 |
|---|---|
| 握手顶点 | CLOSED / SYN_SENT / LISTEN / SYN_RCVD |
| 数据顶点 | ESTABLISHED（**唯一传数据的顶点**） |
| 挥手顶点 | FIN_WAIT_1/2、CLOSING、CLOSE_WAIT、LAST_ACK、**TIME_WAIT** |

## TIME_WAIT 的 2MSL 是图论+工程的双重必然

1. 最后一个 ACK 可能丢——对方没收到会重传 FIN，
   你若直接 CLOSED，重传的 FIN 砸在一个不存在的连接上；
2. 让本次连接的迟到报文**死在网络里**（MSL=报文最大生存时间），
   否则同名四元组的新连接会收到上一连接的旧数据——
   图论语言：旧边没消失就加同名新边，违反"同一时刻边唯一"的约束。

## debug 方法论（Step 8 反复用）

连接异常第一句问"状态机卡在哪个顶点"——抓包看到的每个 flag 是图上一条边：

- `SYN_SENT` 不动 = SYN 或 SYN+ACK 被丢；
- `FIN_WAIT_2` 挂死 = 对端应用没 close（CLOSE_WAIT 泄漏的镜像）。

`netstat`/`ss` 输出的状态列，就是这张图的顶点名。

---

上一篇：[04 · 图 1：路由](04-routing.md) ·
下一篇：[06 · 图 3：STP = 在连通图上砍边砍出一棵树](06-stp.md)
