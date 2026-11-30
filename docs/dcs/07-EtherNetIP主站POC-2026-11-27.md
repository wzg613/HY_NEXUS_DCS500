# EtherNet/IP 主站 POC（M4-1 前置）

> 2026-11-27 · 工具：`tools/eip-poc/`（测试工具，不入产品）
> 依赖：EthernetIpCpp v0.3.4（**Apache-2.0**）；OpENer 2.3.0（BSD 风格，独立对端）
> 结论：**Scanner 路径可用**（连接/Class 1 周期 IO/断链重连均通过），**独立栈互操作未通过**。

---

## 1. 目的

在不办理 ODVA 会员的前提下，验证“用 Apache-2.0 的 Scanner 源码能否直接跑起来”，
为 M4-1 的 Controller 选型提供证据（而不是只看 README）。

## 2. 环境与构建

| 项 | 值 |
|---|---|
| Scanner | 开发机 x86_64，g++ 14，C++20 |
| Adapter（主用例） | `.10`（RK3568，Debian 11，g++ 10.2，CMake 3.18） |
| Adapter（独立栈） | OpENer 2.3.0 POSIX，开发机回环 |
| 协议 | EtherNet/IP，Class 1，UDP 2222，RPI 100 ms，timeout ×2 |

构建注记：
- EthernetIpCpp 要求 CMake ≥ 3.20；设备是 3.18，POC 在设备侧把 `cmake_minimum_required`
  临时降到 3.18 后编译通过（本地副本，不改上游）；
- g++ 10.2 能编译该库（C++20 子集够用）。

## 3. 结果

### 3.1 回环（开发机）

```
Connect → Forward Open → 2 s：tx=20 rx=19，produced[0..7] 递增
```

### 3.2 跨机（开发机 Scanner → `.10` Adapter）

```
Connect → Forward Open → UDP 192.168.1.10:2222
2 s：tx=20 rx=19（≈10 Hz）
Adapter 侧：Conns=1，O->T rx=21，T->O tx=21
```

### 3.3 断链与自动重连

时间线（探针 22 s，第 5 s 杀 adapter，第 12 s 拉起）：

```
CONNECT #1
STATUS tx=51 rx=50
NO DATA (rx stuck at 56)
CONNECT FAILED: connect to 192.168.1.10 failed (err 111)   ×13
CONNECT #2
STATUS tx=2 rx=2 conns=2 losses=1 … rx 持续增长
DONE connects=2 losses=1
```

- **检出**：以“发送在涨、接收不动”判定，200 ms 粒度；
- **恢复**：adapter 回来后 500 ms 退避内重连成功，无需人工；
- **中断窗口**：约 7 s（其中 ~6 s 是人为等待 adapter 重启，不是协议开销）。

## 4. 独立栈（OpENer）互操作：**已打通**（跨机，Class 1 周期数据）

### 4.1 两个必须修的库缺陷（已定位并验证）

**(1) Class 1 连接尺寸缺 2 B sequence count**

OpENer 先返回 0x127（O->T 尺寸），修正后 0x128（T->O）。根因：
EthernetIpCpp 只加了 4 B run/idle，**没加 2 B sequence count**。按规范补：

```
ot_conn_size = 4 + 2 + consumed_size
to_conn_size = 2 + produced_size
```

改后 Forward Open 返回成功，`consumed/produced` 用 32/32 即可（不必再手工 +2）。

**(2) Scanner 的 UDP 绑定在临时端口**

库把 T->O 接收 socket 绑到 `0.0.0.0:0`（临时端口），而规范要求 Adapter 发到 **2222**，
所以对严格实现永远收不到数据。改为：

```
udp_transport_->start(IpEndpoint{"0.0.0.0", 2222});
```

### 4.2 实测（Scanner 在 `.10`，OpENer 在开发机 `192.168.1.7`）

```
[probe] CONNECT #1 ... udp=192.168.1.7:2222
STATUS tx=21 rx=20
...
STATUS tx=121 rx=121
DONE connects=1 losses=0
```

- **12 s、121 拍、0 丢包**，Class 1 周期数据双向通；
- 拓扑是真正的跨机（不是同机回环），且对端是**独立实现**（OpENer 2.3.0）；
- 同机回环不通的原因也清楚了：Adapter 与 Scanner 都在 2222 上冲突。

### 4.3 这两处是“库的坑”，不是我们的设计

补丁只打在 `third_party/eipcpp`（不入库），交付/产品化时必须：
- 向上游报 issue/PR，或
- 在 `EipTransport` 适配层补 2 B / 绑定 2222，不依赖上游。

## 5. 对选型的含义

| 问题 | 结论 |
|---|---|
| 不办会员能不能拿到可用的 Scanner 源码？ | **能**：Apache-2.0，编译通过，Class 1 跑通 |
| 能不能直接产品化？ | **不能**：无 EDS/DLR/诊断、单维护者、无 conformance；需自研补齐或买商业栈 |
| 能否绕开 PROFINET 的会员阻塞？ | **可以**用于 POC 与 M4-1；产品认证口径另议（ODVA 会员/测试） |
| 与我们的架构怎么接？ | `IoBus` 适配器：读输入/写输出/诊断/状态；`IoImage`/`ScanLoop`/1oo2 不动 |

## 6. 下一步

1. **修 OpENer 互操作**：补齐 config 数据（10 B）或对齐连接参数；通过后作为“独立栈”证据；
2. **`IoBus` 抽象 + EipAdapter**：把探针逻辑收进适配器（连接/重连/诊断映射）；
3. **EDS 解析**：点位表 → 装配/连接参数（M4-2 的主体工作量）；
4. **产品决策**：自研补齐 vs 商业 Scanner（HMS/Pyramid）；ODVA 会员按“是否贴标/审厂”决定。
