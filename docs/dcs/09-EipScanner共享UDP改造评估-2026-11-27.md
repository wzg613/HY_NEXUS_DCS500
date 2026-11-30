# 方案 A 评估：EipScanner 共享 UDP 端点改造

> 2026-11-27 · 对象：EthernetIpCpp v0.3.4（Apache-2.0，`third_party/eipcpp`）
> 前置：[08 多连接阻塞](08-IoBus抽象与建设路径决策-2026-11-27.md)
> 结论：**可行，3–5 人日**；改造点集中在 UDP 端点归属与路由键，TCP/Forward Open 不动。

---

## 1. 现状（代码事实）

| 位置 | 行为 | 问题 |
|---|---|---|
| `eip_scanner.cpp:68-71` | 每个 `EipScanner::connect()` 新建 `EipUdpTransport` 并 `bind(0.0.0.0:2222)` | 同进程第 2 个 Scanner **bind 失败** |
| `eip_scanner.cpp:518-529` | `register_udp_route(connId, handler)` 存在 **Scanner 实例内** | 路由表无法跨设备共享 |
| `eip_scanner.cpp:531-542` | `on_udp_message_dispatch` 按 `connection_id` 查本地表 | 不同设备 connection ID 可能相同，无法仅按 ID 路由 |
| `scanner_connection.cpp` | 持有 `EipUdpTransport&` 发/收 | 与 Scanner 生命周期绑定 |
| `eip_scanner.cpp:375` | `ScannerConnection(*this, *udp_transport_, …)` | 同上 |

真实 DCS：**一个网关对 N 台 I/O 设备**，所有设备按规范把 T->O 发到网关 `:2222`。
必须“一个 UDP 端点 + 多 TCP 会话 + 按 (对端 IP, connection ID) 解复用”。

## 2. 目标结构

```
            ┌─────────────── 进程级 EipUdpHub ───────────────┐
            │  UdpSocket(0.0.0.0:2222)  rx 线程               │
            │  routes: (peer_ip, conn_id) -> handler          │
            └───────▲───────────────────────────┬────────────┘
                    │ register/send             │ dispatch
     ┌──────────────┴──────────┐     ┌──────────┴───────────┐
     │ EipScanner(设备 A)       │     │ EipScanner(设备 B)    │
     │  TCP 会话 + session      │     │  TCP 会话 + session   │
     └─────────────────────────┘     └──────────────────────┘
```

- **Hub 单例**（进程内），惰性启动、引用计数归零时 stop；
- 每个 `EipScanner` 仍一台设备一条 TCP 会话（RegisterSession/Forward Open 不变）；
- `ScannerConnection` 通过 Hub 发送 O->T（源端口即 2222）与注册 T->O 路由；
- 路由键：`(peer IPv4, connection_id)`；同时引入**进程级 connection ID 分配器**避免同一对端冲突。

## 3. 改动清单

| # | 文件 | 改动 | 估行 |
|---|---|---|---|
| 1 | 新增 `eip_udp_hub.{hpp,cpp}` | socket 生命周期、路由表、rx 线程、send、引用计数 | ~260 |
| 2 | `eip_scanner.hpp/.cpp` | 删除 `udp_transport_` 成员；connect 只建 TCP；forward_open 时 `hub->Register(peer, tto_id, handler)`；disconnect 注销 | ~80（净删 40） |
| 3 | `scanner_connection.hpp/.cpp` | `EipUdpTransport&` → `EipUdpHub&`；send/register 改走 Hub | ~50 |
| 4 | `CMakeLists.txt` | 加源文件、测试目标 | ~5 |
| 5 | 测试 | Hub 路由单测（2 对端同 ID）、10 设备聚合、故障注入 | ~250 |
| 6 | 兼容层 | 保留“单设备模式”：`EipScanner::Options{udp_port=2222, shared_hub=true}`，默认共享 | ~40 |

**合计 ≈ 600–700 行（含测试）**，其中新增代码 ~400 行。

## 4. 关键设计点

1. **路由键**：只用 `connection_id` 不够（不同设备可撞）；用 `(peer_ip, conn_id)`。
   同一对端多连接时 connection ID 由本端分配，加全局原子计数器即可。
2. **生命周期**：Hub 路由表用 `shared_mutex`；dispatch 持共享锁调用 handler，
   `Unregister` 持独占锁——沿用库现有“回调期间不可析构”的约定。
3. **源端口**：Hub socket 即 2222，O->T 从 2222 发出，符合规范（对端常校验源端口）。
4. **端口配置**：`Options.udp_port` 可改（测试/多实例同机）；默认 2222。
5. **单设备兼容**：`shared_hub=false` 时退回“每 Scanner 一个 socket”（现有行为），
   便于跑库自带 253 个用例，降低回归风险。
6. **不做**：TCP 会话复用、Forward Open 语义、CIP Safety、Large Forward Open。

## 5. 风险与缓解

| 风险 | 等级 | 缓解 |
|---|---|---|
| 上游分叉、后续合并困难 | 中 | 改动集中在新文件 + 3 处调用；补丁化（同 `patches/`），并向上游提 PR |
| 路由键/ID 冲突 | 中 | `(peer,id)` + 全局分配器；单测覆盖“同 ID 两设备” |
| 线程安全回归（回调析构） | 中 | 复用现有 shared_mutex 约定；TSan 跑 10 设备用例 |
| 库自带 253 用例假设“每 Scanner 一 socket” | 低 | `shared_hub=false` 兼容模式跑原用例 |
| 10 设备 × 10 Hz 的 dispatch 争用 | 低 | 单线程 100 pkt/s 量级，远低于上限；必要时按对端分片 |

## 6. 测试计划

1. **Hub 单测**：两个假对端、相同 connection ID → 各自收到；注销后不再投递；
2. **双设备**：两个 echo_module（不同端口/进程）→ 两连接同时 Up，rx 独立增长；
3. **10 设备**：10 × 100 点，60 s，检查 `connects=10`、总 rx≈tx、任一台掉线只影响该段；
4. **1 h**：10 × 100 点长稳，`dropped=0`、`losses=0`；
5. **故障注入**：杀一个 adapter → 该段 Bad/CommError，其余正常；重启后自动恢复。

## 7. 工作量与排期

| 阶段 | 人日 |
|---|---|
| Hub + Scanner/Connection 改造 | 2 |
| 兼容模式 + 库自带用例回归 | 0.5 |
| 双设备/10 设备联调 | 1 |
| 1 h 长稳 + 文档 | 0.5 |
| **合计** | **3–5** |

## 8. 决策建议

- **选 A 的条件**：M4 还有 ≥ 2 周、产品要继续用 Apache-2.0、不急于认证；
- **转 B 的条件**：客户要求 SLA/认证，或 A 的联调超过 1 周仍不稳；
- **C（一进程一连接）只用于过渡验证**，不作为产品形态（N 个进程 × N 份 socket/内存）。

**建议：先做 A 的 Hub 原型（0.5 天）验证“两设备同 ID 不串包”，再决定是否全量投入。**

---

## 9. 原型验证结果（2026-11-27，已跑通）

代码：`tools/eip-poc/src/hub_proto.cpp`（测试工具，独立可执行，不依赖被测库）。

| 验证项 | 结果 |
|---|---|
| 两个对端（127.0.0.2 / .3）、**相同 connection ID**，各收各的 | ✅ PASS |
| 注销后不再投递 | ✅ PASS |
| Hub 从 2222 发出，对端看到源端口 = 2222 | ✅ PASS |
| **10 个对端、相同 conn ID、各 10 条**，无串包/无丢失 | ✅ PASS |

```
[proto] same-conn-id isolation: PASS (A='from-A' B='from-B')
[proto] unregister stops delivery: PASS
[proto] hub source port 2222: PASS (src=2222)
[proto] 10 peers same conn-id: PASS
[proto] RESULT: PASS
```

原型已经回答了两个关键问题：

1. **`(peer_ip, conn_id)` 作路由键可行**——同 ID 不同对端不会串；
2. **单 socket 从 2222 发送**满足“源端口 = 2222”，且注销语义可控。

**结论：方案 A 技术上成立，建议进入全量改造（3–5 人日）。**
原型未覆盖：CIP 帧解析、与 `ScannerConnection` 的生命周期联动、TSan/长稳——
这三项在全量改造的测试计划（§6）里。

---

## 10. A2 落地结果（2026-11-27，已接入库，单/双设备回归通过）

实现方式：`EipUdpTransport` 增加**共享端点模式**（`EIP_SHARED_HUB=1`），
进程内只 bind 一次 2222；按 `(对端 IP, connection_id)` 路由到各自 transport。
`ScannerConnection::start/close` 负责注册/注销；`send_io_data` 走共享 socket。
未开启时完全保持旧行为（兼容库自带用例）。

| 场景 | 结果 |
|---|---|
| 单设备（OpENer 32 B / 8 点，`EIP_SHARED_HUB=1`） | ✅ 60 s：`cycles=599 rx=601 tx=601 dropped=0 latched=599 q=Good` |
| **双设备**（`.10` + `.6` 各一台 echo_module，同一 Hub） | ✅ 45 s：`connects=2 rx=900 tx=902 losses=0 readFailures=0 dropped=0 latched=450` |

- 两台设备**各自一条 TCP 会话**，共用同一个 2222 UDP 端点；
- 按对端 IP 区分路由，`connection ID` 相同也不串；
- 修正点：多设备时 TCP 端口不能按连接递增（`baseTcp + i/hosts`），已写进网关工具。

补丁固化：`tools/eip-poc/patches/0002-shared-udp-hub.patch`，fetch 脚本按序应用。

**A2 结论：共享 Hub 接入后单/双设备行为正确，可进入 10 设备与 1 h 长稳。**

---

## 11. 10 设备 × 100 点（2026-11-27，已通过）

拓扑：10 台 echo_module（400 B 装配 / 100 点），5 台在 `.10`（TCP 45000–45004）、
5 台在 `.6`；网关在开发机，`EIP_SHARED_HUB=1`，一个 2222 端点，10 条 TCP 会话。

```
60 s：cycles=600  rx=6005  tx=6016  connects=10
      losses=0  readFailures=0  writeFailures=0  dropped=0  latched=600  q=Good
```

- 总输入 1000 点（10 × 100），10 Hz；
- `rx≈tx≈10×cycles`，无丢帧、无连接丢失；
- 另一处必要修正：**connection ID 必须进程级分配**（`g_conn_serial`），
  否则同主机多设备的 T->O ID 会撞、Hub 无法区分；已固化为
  `patches/0003-global-conn-serial.patch`。

**1 h 长稳（10 × 100）：通过**

```
cycles=35950  rx=360000  tx=360010  connects=10
losses=0  readFailures=0  writeFailures=0  dropped=0  latched=35950
```

`rx = 10 连接 × 10 Hz × 3600 s ≈ 360000`，与预期一致。

---

## 12. 5000 点 = 50 条连接（2026-11-27，5 min 冒烟通过）

拓扑：50 台 echo_module（400 B / 100 点），25 台在 `.10`、25 台在 `.6`，
端口 45000–45024；网关在开发机，`EIP_SHARED_HUB=1`，**一个 2222 端点 +
50 条 TCP 会话**。

```
300 s：cycles=2990  rx=150029  tx=150078  connects=50
      losses=0  readFailures=0  writeFailures=0  dropped=0  latched=2990
```

资源占用（实测）：

| 侧 | CPU | 内存 |
|---|---|---|
| 网关（50 连接 + 5000 点） | **2.9%** | **6.3 MB** |
| 每台设备（25 个 adapter） | ~18% | ~34 MB |

结论：**5000 点（10 Hz）在“50 条连接 × 100 点”下可跑**，资源远低于限制。

### 12.1 5000 点 × 1 h（2026-11-28 00:37 收）：通过

```
cycles=35880  rx=1800062  tx=1800112  connects=50
losses=0  readFailures=0  writeFailures=0  dropped=0  latched=35880
```

`rx = 50 × 10 Hz × 3600 s = 1,800,000`，实测 1,800,062，零丢帧。

---

## 13. 50 连接同时掉线/恢复（2026-11-28，通过，但抓到一个真 bug）

### 13.1 第一次注入：暴露出“陈旧数据被当成有效”

t≈55 s 杀掉全部 50 个 adapter，网关表现：

```
rx 冻结在 29035，tx 继续涨到 100104，losses=0，q=Good
```

根因：`ScannerConnection::is_open()` 仍为 true，`get_produced_data()` 一直返回最后一帧，
`EipAdapter::ReadInputs()` 因此永远成功——**上层看到的是永不更新的“好数据”**。
这是比丢帧更危险的故障模式。

修复：

- `EipTransport` 增加 `Healthy()`（默认 true）；
- `EipAdapter::Poll()` 在 Up 时检查 `Healthy()`，不健康即 `Drop()`（计入 losses）；
- 网关的 `CppTransport` 用“接收计数 1.5 s 不推进”判死；
- 新增用例 `Ctrl07.StaleDataTriggersReconnect`（Ctrl07 6/6）。

### 13.2 重跑：50 条同时掉线 → 全部检出 → 自动恢复

```
t≈55 s  杀掉 50 个 adapter
t≈70 s  q=Bad/NotConnected，rx=0，tx=0
t≈90 s  重启 50 个 adapter
t≈136 s rx 恢复 ~500 pkt/s，q=Good
结束：cycles=1977  rx=61135  tx=61185  connects=100  losses=50
      readFailures=0  writeFailures=0  dropped=0
```

- `connects=100` = 首次 50 + 重连 50；
- `losses=50` = 50 条连接全部被检出；
- 恢复后数据继续，无丢帧、无坏帧进入 IoImage；
- 退避 500 ms，50 条同时重连未出现风暴（CPU 仍低）。

**结论：5000 点 + 50 连接在“全部掉线/恢复”下可检出并可恢复；
`Healthy()` 判活必须保留，否则会把旧值当新值。**

---

## 14. 端到端：总线 → IoImage → ScanLoop → 输出（2026-11-28，通过）

工具：`tools/eip-poc/src/loop_main.cpp`（`eip_loop`）——共享 Hub + MultiEipAdapter +
ScanLoop，总线线程 100 ms 发布输入/取输出，扫描线程执行直通程序 `out=in*2+1`。

| 规模 | 时长 | 扫描拍 | 结果 |
|---|---|---|---|
| 1000 点（10 连接） | 120 s | 1250 | `scanFaults=0 latchFailures=2 execMax=53µs p99=48µs connects=10 losses=0` |
| **5000 点（50 连接）** | 150 s | 1550 | `scanFaults=0 latchFailures=5 commitDropped=2 execMax=201µs p99=151µs connects=50 losses=0 rx=77473 tx=77523` |
| **5000 点（50 连接）** | **1 h** | 36050 | `scanFaults=0 latchFailures=94(0.26%) commitDropped=91 execMax=203µs p99=126µs connects=50 losses=0 read/writeFailures=0 rx=1802515 tx=1802565` |

- 5000 点扫描 p99 **151 µs**、最大 **201 µs**，相对 100 ms 周期余量约 500×；
- `latchFailures` 是总线发布与扫描锁存的相位竞争（2/1250、5/1550），
  不是数据错误；`commitDropped` 是输出槽被 I/O 线程占满（2 拍）；
- 50 条连接零丢失、零读写失败。

判据对照（1 h）：

| 指标 | 通过线 | 实测 | 结果 |
|---|---|---|---|
| `scanFaults` | 0 | 0 | ✅ |
| `connects` | 50 | 50 | ✅ |
| `losses` | 0 | 0 | ✅ |
| `readFailures` / `writeFailures` | 0 | 0 / 0 | ✅ |
| `cycles` | ≈ 36000 | 36050 | ✅ |
| `execUsP99` | ≤ 5 ms | **126 µs** | ✅ |
| `latchFailures` | ≤ 0.5% | **0.26%**（94/36050） | ✅ |

`rx = 1,802,515 ≈ 50 × 10 Hz × 3600 s`，零丢帧。

**结论：M4-2 的端到端路径（第三方 I/O → 网关 → 控制循环 → 输出）在 5000 点规模下
连续 1 h 稳定运行，扫描 p99 126 µs、最大 203 µs，相对 100 ms 周期余量约 800×。**

---

## 15. 故障注入补充（2026-11-28，应用层）

设备上没有 `netem`/`iptables`（内核无 `sch_netem`，镜像无 iptables/nft），
无法做内核级丢包/延迟；改用**应用层注入**（`EIP_DROP_PCT`）模拟丢包，结果：

| 注入 | 读次数 | readFailures | losses | published |
|---|---|---|---|---|
| 0% | 4500 | 0 | 0 | 450 |
| 1% | 4500 | 49（1.09%） | 0 | 450 |
| 10% | 4500 | 441（9.8%） | 0 | 450 |

- 丢包被逐连接计入 `readFailures`，该段标 `Bad/CommError`，其余连接继续；
- `losses=0`：孤立丢包没有触发 1.5 s 判死（符合预期，判死针对“持续静默”）；
- **内核级 netem（1% 丢包、50 ms 延迟）仍未验证**，需要一台支持 `sch_netem`
  的主机，或硬件到货后在现场交换机上做。

> 已把“I/O 硬件到货后按表验收”的清单落到
> [11-M4-4-IOP验收清单](11-M4-4-IOP验收清单-2026-11-28.md)。

---

## 16. 10 ms 周期可行性（2026-11-28，60 s 冒烟通过）

`eip_loop` 支持 `cycleMs` 参数，RPI 同步改为 `cycleMs × 1000`；当前内核为
**非 PREEMPT_RT**（5.10.160），仍按 100 Hz 直接压测：

| 规模 | 时长 | 结果 |
|---|---|---|
| 1000 点（10 连接） | 60 s | `cycles=6050 scanFaults=0 latchFailures=66(1.1%) execMax=63µs p99=43µs connects=10 losses=0 rx=60523` |
| **5000 点（50 连接）** | 60 s | `cycles=6050 scanFaults=0 latchFailures=147(2.4%) execMax=187µs p99=142µs connects=50 losses=0 rx=302953` |

- 5000 点 @ 100 Hz：`rx ≈ 5,000 pkt/s`，零丢帧、零读写失败；
- 扫描 p99 **142 µs**、最大 187 µs，相对 10 ms 周期余量约 **70×**；
- `latchFailures` 升到 2.4%（100 ms 时 0.26%），是总线发布与扫描锁存的相位竞争变密，
  不是数据错误；**调优方向**：把总线发布相对扫描相位错开半个周期。

### 16.1 相位调优：不是错开相位，而是**总线快于扫描**

三种配置（5000 点、10 ms 扫描、60 s）：

| 总线周期 | `latchFailures` | `commitDropped` | 结论 |
|---|---|---|---|
| 10 ms（与扫描同频） | 147（2.4%） | 144 | 同频竞争，失败率高 |
| 20 ms（慢于扫描） | 3064（50%） | 3061 | 扫描等不到新帧，更差 |
| **5 ms（快于扫描 2×）** | **1（0.02%）** | **0** | **正解** |

原因：`IoImage` 的发布/锁存是“三槽状态机”，同频时两条线程偶尔撞槽；
总线跑 2× 后总有新鲜帧，锁存几乎不失败。

**结论（有边界）**：10 ms 周期在 5000 点、非 RT 内核上 60 s 通过
（总线 5 ms、扫描 10 ms，p99 132 µs、latchFailures 1）。

### 16.2 10 ms × 1 h（2026-11-28 13:24 收）：通过，但最大抖动要盯

```
cycles=360050  scanFaults=0  latchFailures=1(0.0003%)  commitDropped=0
execUsMax=3191  execUsP99=128  connects=50  losses=0  read/writeFailures=0
rx=18002848  tx=18002902
```

| 指标 | 通过线 | 实测 | 结果 |
|---|---|---|---|
| `scanFaults` | 0 | 0 | ✅ |
| `losses` | 0 | 0 | ✅ |
| `cycles` | ≈ 360,000 | 360,050 | ✅ |
| `execUsP99` | ≤ 5 ms | **128 µs** | ✅ |
| `latchFailures` | ≤ 0.5% | **0.0003%**（1 拍） | ✅ |
| `commitDropped` | 0 | 0 | ✅ |
| `execUsMax` | < 10 ms | **3,191 µs** | ⚠️ 余量仅 3× |

`execUsMax=3.19 ms` 是 1 h 内的单次尖峰（p99 只有 128 µs），出现在非 RT 内核上，
**说明 10 ms 档的尾延迟不能只看 p99**；若要对外承诺 10 ms，必须：
1. 换 PREEMPT_RT 内核复测；
2. 或把周期放宽到 20/50 ms，或用 CPU 隔离把尖峰压下去。

**结论：10 ms × 1 h 在 5000 点、非 RT 内核上功能通过（零丢帧、零故障），
但最大执行尖峰 3.19 ms 需要 RT 内核验证后才能作为产品承诺。**

---

## 17. 重连抖动复测（2026-11-28，50 连接同时掉线）

配置：50 连接、`reconnectMs=500`、`reconnectJitterMs=500`；t≈30 s 杀掉全部，
t≈63 s 重启。

```
t=60s  q=Bad/NotConnected，rx=0，tx=0
t=65s  rx=88    （首个重连成功）
t=66s  rx=373
t=67s  q=Good  （全部恢复）
结束：connects=100 losses=50 dropped=0 readFailures=0
```

- 50 条全部检出（`losses=50`），恢复后 `connects=100`；
- 从重启到全部恢复约 **4 s**（500 ms 基数 + 0–500 ms 抖动，未出现集中风暴）；
- 抖动没有拉长恢复时间，但把重连尝试摊开，降低了“同一毫秒 50 条一起握手”的风险。

## 18. PREEMPT_RT 预检（2026-11-28）

| 项 | 结果 |
|---|---|
| 当前内核 | `5.10.160 #5 SMP`，**非 RT** |
| `/boot/config-*` | 不存在，无法确认内核配置 |
| apt 候选 | `linux-image-rt-arm64 5.10.262-1` **可安装**（当前未装） |

**补充核查（同日）**：`.10` 实际是**厂商 BSP 镜像**——`/boot` 下只有 `grub/`，
`dpkg -l` 无任何 `linux-image`，内核模块在 `/lib/modules/5.10.160`（含厂商
`8852be/bcmdhd` 等）。apt 的 `linux-image-rt-arm64` 还 **404 拿不到**
（`mirrors.ustc.edu.cn` 缺包）。也就是说：**装 Debian RT 包也接不上厂商启动链和
网卡模块**，RT 需要厂商提供 RT 内核或自行交叉编译。

**结论**：RT 不能靠 apt 一步到位；`.10` 是远程机、无串口回退。建议：
1. 先在 **`.10` 或备用机**上做一次受控安装 + 重启验证（需现场可恢复手段）；
2. 装好后用 `eip_loop` 复测 10 ms × 1 h，重点看 `execUsMax` 是否从 3.19 ms 降下来；
3. 未完成前，10 ms 只能表述为“非 RT 内核功能验证通过”，不作产品承诺。

---

## 19. 10000 点 / 100 连接（2026-11-28，5 min 冒烟通过）

拓扑：100 台 echo_module（400 B / 100 点），50 台 `.10` + 50 台 `.6`，
端口 45000–45049；网关共享 Hub，100 条 TCP 会话。

```
300 s：cycles=2982  rx=300192  tx=300292  connects=100
      losses=0  readFailures=0  writeFailures=0  dropped=0
```

资源（实测）：

| 侧 | CPU | 内存 |
|---|---|---|
| 网关（100 连接 / 10000 点） | **5.7%** | **8.0 MB** |
| 每台设备（50 个 adapter） | ~35% | ~69 MB |

- `rx ≈ 100 连接 × 10 Hz × 300 s ≈ 300,000`，零丢帧；
- 资源仍线性、无拐点；10000 点在 10 Hz 下可行。
