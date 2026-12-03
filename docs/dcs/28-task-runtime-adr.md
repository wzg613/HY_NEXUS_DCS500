# ADR-028 控制器多任务运行时

状态：草案（阶段 1 第 1 项）
日期：2026-12-03

## 背景

当前控制器 `nexus-ctrl-prog` 只有一个活动 PROGRAM，扫描线程固定 100 ms 执行一次。
平台已有任务模型（周期/事件/优先级/程序），但控制器没有任务调度器，导致：

- 多 POU 只能编译成一个 PROGRAM；
- 无法按任务设置周期/优先级；
- 调试只能针对单程序；
- 任务超时/看门狗无定义。

## 目标

1. 支持多个周期任务，每任务绑定一个已下载 PROGRAM 包；
2. 每任务独立扫描周期、优先级、看门狗；
3. 单任务暂停/断点不影响其他任务；
4. 保持单程序模式兼容；
5. 任务状态/调试可观测。

## 非目标（本阶段）

- 抢占式多任务；
- 分布式冗余；
- 1oo2 表决；
- EtherNet/IP 任务同步。

## 任务模型

```cpp
struct TaskConfig {
  std::string id;          // task-...
  std::string name;
  uint32_t periodMs;       // >= 10
  uint32_t priority;       // 0..31, 数值越小越高
  uint32_t watchdogMs;     // 0 = 关闭
  bool enabled;
};
```

每任务持有：

- `Program`（代码/局部变量/强制/断点/调试状态）；
- 输入/输出绑定；
- 上次执行时间、下次到期、执行计数、超时计数、状态。

## 调度器

- **单扫描线程、非抢占**：按 `nextDueMs` 选择最早到期任务执行；
- 同一拍内按优先级排序；
- 任务执行超过 `watchdogMs` 或周期预算：
  - 记录 `overrun`；
  - 该任务进入 `fault`，输出保持安全值（0）；
  - 其他任务继续。
- 空闲时休眠到最近到期时间，避免忙等。

## 兼容模式

- 若任务表为空：
  - 继续使用现有单活动程序路径；
  - `/ctrl/program/*` 保持原语义。
- 存在任务时：
  - `/ctrl/program/*` 指向默认任务或返回 `E_TASKS`；
  - 新 API 使用 `/ctrl/tasks/*`。

## API

```text
GET  /ctrl/tasks                 任务列表/状态
PUT  /ctrl/tasks/{id}            创建/更新任务配置
DELETE /ctrl/tasks/{id}
POST /ctrl/tasks/{id}/load       加载 .nsc 到该任务
POST /ctrl/tasks/{id}/activate
POST /ctrl/tasks/{id}/debug      pause/resume/step/break
GET  /ctrl/tasks/{id}/debug
```

## 调试隔离

- 每任务独立 `paused/pc/breakpoints`；
- 暂停只跳过该任务；
- 断点 PC 按任务程序独立；
- 强制变量按任务程序独立；
- 全局事件记录任务 ID。

## 持久化

- `tasks.txt`：任务配置；
- 每任务程序包/局部变量/强制/断点按任务 ID 命名；
- 重启恢复任务表与状态。

## 失败与安全

- 任务超时 → 该任务输出置安全值并标记 fault；
- 加载/激活失败 → 旧任务程序继续运行；
- 任务配置非法 → 拒绝创建；
- 单任务故障不影响调度线程。

## 验收

1. 两个 50 ms/100 ms 任务并行，计数符合周期；
2. 暂停任务 A，任务 B 继续；
3. 任务 A 断点命中，任务 B 不受影响；
4. 人为超时触发 fault，输出安全值；
5. 重启后任务表/程序/断点恢复；
6. 单程序模式回归测试通过。
