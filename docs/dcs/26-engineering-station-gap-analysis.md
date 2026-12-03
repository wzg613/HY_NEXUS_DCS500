# 工程站与 TIA Portal / CODESYS 差距分析与规划（2026-12）

## 1. 结论

当前工程站是“能跑通下载链路的原型”，不是“可对外销售的通用 PLC 工程平台”。

与博图/CODESYS 的差距不在配色，而在四层：

1. **对象模型**：缺少设备/硬件/任务/全局标签/实例 DB/库命名空间等 IEC 对象；
2. **编辑体验**：单页式布局、无多标签/停靠/属性面板/交叉引用/编译导航；
3. **在线调试**：无监视表、强制、断点、在线修改、诊断缓冲区；
4. **工程化能力**：无硬件目录、现场总线组态、团队协作、插件/设备描述。

按当前 2~3 人投入，做到“可用的 CODESYS 子集”约 6~9 个月；做到博图级完整度需要数人年，不应作为近期目标。

## 2. 当前界面实况

截图：`docs/dcs/engineering-platform-current.png`

现状：

- 顶部品牌 + 返回 + 登录框（开发态痕迹）；
- 单行 20+ 个同权重按钮，无分组、无图标、无上下文禁用；
- 左侧 220px 平铺列表：项目、设备、POU，无层级、无图标、无状态；
- 中间单个 Monaco 编辑器，白底与深色主题冲突，无标签页、无分屏、无大纲；
- 右侧变量表拥挤，列被裁切，无横向滚动/冻结列；
- 底部“诊断”固定面板，无编译消息、无跳转；
- 无属性面板、无状态栏、无快捷键、无右键菜单、无拖拽。

## 3. 对标拆解

### 3.1 TIA Portal（博图）

- Portal/Project 双视图；项目树：设备→PLC→程序块/工艺对象/变量/监控；
- 硬件组态机架、网络视图、IO 映射；
- OB/FB/FC/DB、全局 DB、实例 DB、工艺对象；
- SCL/LAD/FBD/GRAPH；声明与代码分离；
- 交叉引用、调用树、编译消息、在线/离线比较；
- 监视表、强制表、断点、诊断缓冲区；
- 多窗口停靠、属性检查器、Ribbon、上下文菜单。

### 3.2 CODESYS

- 设备树：PLC→应用→任务/库/POU/可视化；
- 声明区 + 实现区双编辑器；
- 符号配置、库管理器（命名空间/版本）、设备库（EDS）；
- 在线登录/下载/在线修改、断点、监视、Trace；
- 编译消息窗口双击跳转；
- 插件化编辑器与设备描述。

### 3.3 差距矩阵

| 维度 | 博图/CODESYS | 当前 | 差距等级 |
|---|---|---|---|
| 项目对象模型 | 设备/应用/任务/DB/全局标签 | 项目/POU/变量/设备 | 高 |
| 硬件组态 | 机架/模块/网络/IO 映射 | 仅 IP:端口点表 | 高 |
| 编程语言 | LAD/FBD/ST/SCL/GRAPH | ST + 简化 FBD | 高 |
| 编辑器 | 多标签/分屏/声明实现分离 | 单 Monaco | 高 |
| 变量/符号 | 全局/局部/符号表/交叉引用 | 局部变量表 | 高 |
| 编译诊断 | 消息窗口+跳转+增量 | 底部只读文本 | 中 |
| 在线调试 | 监视/强制/断点/在线修改 | 只读在线值 | 高 |
| 库管理 | 命名空间/版本求解/依赖 | 名称+版本+源码拼接 | 中 |
| 版本/团队 | 版本比较/多用户/权限 | 快照/恢复/单用户 | 中 |
| UI 框架 | 停靠/命令/Ribbon | 单页原型 | 高 |
| 设备/协议 | EDS/ESI/GSD/现场总线 | Modbus TCP 点表 | 高 |

## 4. 根因

1. 后端对象模型过薄：只有 POU/变量/设备/点表，没有任务、全局标签、实例 DB、IO 映射；
2. 前端是“页面”而非“工作台”：没有 dock/tab/command/selection 总线；
3. 编译器是子集：数组/结构体/定时器/计数器/FB 实例保持不完整；
4. 在线层只有轮询值，没有会话、订阅、强制、断点、诊断缓冲；
5. 无设备描述包机制，协议扩展靠硬编码；
6. 工程化功能（库解析、交叉引用、增量编译）缺失。

## 5. 目标信息架构

```
项目
├─ 设备
│  └─ PLC_1 (CPU)
│     ├─ 硬件组态（机架/模块）
│     ├─ IO 映射
│     ├─ 程序
│     │  ├─ Main [OB]
│     │  ├─ FB_Motor [FB] + 实例 DB
│     │  └─ FC_Scale [FC]
│     ├─ 全局标签
│     ├─ 任务配置
│     └─ 在线与诊断
├─ 库
├─ 版本
└─ 用户/权限
```

工作台：

- 左：项目树（图标/状态/右键/拖拽）；
- 中：多标签编辑器（ST/FBD/LAD/硬件/标签表）；
- 右：属性检查器 + 变量/符号；
- 下：编译消息/诊断/监视/强制；
- 顶：分组命令栏（文件/编辑/视图/在线/工具）；
- 底：连接状态/扫描周期/用户/许可。

## 6. 分阶段规划

### Phase 0：工作台骨架（2–3 周）

- 引入 dock/tab 布局（dockview/golden-layout）；
- 项目树层级、图标、状态徽标、右键菜单；
- 命令栏分组，移除头部登录框；
- 属性检查器、状态栏、可拖拽分隔条；
- Monaco 深色主题 + 多标签 + 未保存标记；
- 编译消息可双击跳转；
- 验收：所有面板可调整、编辑器多开、无整页刷新。

### Phase 1：IEC 对象模型（4–6 周）

- 后端：Device/Application/Task/GlobalTags/InstanceDB/IO Mapping；
- POU 增加 OB/FB/FC/DB 类型与实例关系；
- 全局标签表、符号表、任务周期配置；
- 树与属性面板绑定新模型；
- 验收：新建 PLC→任务→FB+实例 DB→全局标签→下载。

### Phase 2：编辑生产力（4–6 周）

- 声明区/实现区分离；自动补全、签名帮助、错误波浪线；
- 交叉引用索引、跳转定义、重命名、项目级搜索；
- 大纲、书签、代码折叠；
- FBD/LAD 与 ST 双向转换的可靠子集；
- 增量编译与符号数据库；
- 验收：10 个 POU 工程可导航/重构/编译。

### Phase 3：在线调试（4–6 周）

- 在线/离线状态、下载前比较；
- 监视表、强制表、趋势；
- 断点/单步（VM 支持前提下）；
- 诊断缓冲区、扫描周期/抖动；
- 在线修改（online change）；
- 验收：不断机修改常数/强制 IO/看诊断。

### Phase 4：硬件与现场总线（6–8 周）

- 设备目录、机架/模块、IO 映射；
- Modbus RTU/TCP、EtherNet/IP；
- EDS/ESI/GSD 导入（先 EDS）；
- 网络视图；
- 验收：两种协议各一台设备组态到采集。

### Phase 5：团队与产品化（6–8 周）

- PostgreSQL、多用户、锁/合并、审计；
- 库命名空间/版本求解/依赖图；
- 许可在线签发/吊销、角色；
- 安装包签名、自动更新、Windows 验收；
- 验收：两人同时编辑不同 POU，合并无冲突。

### Phase 6：打磨（持续）

- 大工程性能（1000 POU/10 万标签）；
- 撤销/重做全覆盖、崩溃恢复；
- i18n、高 DPI、无障碍、快捷键方案；
- 插件 SDK。

## 7. 投入与优先级

- 2 前端 + 1 后端 + 1 编译器：Phase 0–3 约 4–6 个月，可达到“可演示、可试用”；
- 先做 Phase 0/1，否则后续功能会继续堆在原型上；
- 不建议先做 LAD/GRAPH 全量，先把对象模型和在线调试做扎实。

## 8. 近期两周具体任务

1. 工作台布局重构（dock + tabs + status bar）；
2. 项目树层级化 + 图标 + 右键；
3. 变量表全宽/滚动/冻结列 + 属性面板；
4. 编译消息列表与跳转；
5. 深色 Monaco + 未保存标记；
6. 截图基线 + Playwright 视觉回归。

## 9. 验收指标

- 新建项目→下载：≤ 12 次点击、≤ 3 分钟；
- 任意对象 2 次点击内可达；
- 编译错误 1 次双击定位；
- 在线值/强制/诊断在同一工作台完成；
- 100 POU 工程打开 ≤ 3 秒。

## 10. 风险

- 直接仿博图会陷入功能黑洞；应锁定“通用 PLC 子集”；
- 对象模型返工会导致前端重写，Phase 1 必须先定协议；
- 在线修改依赖 VM/编译器能力，需提前评估；
- 设备描述格式（EDS/ESI）差异大，先做一个协议闭环。

## 11. Phase 0 进展（2026-12-03）

已落地：

- 工作台三段式布局：左项目树 / 中多标签编辑器 / 右属性与变量检查器；
- 可拖拽调整左/右面板宽度；
- 分组命令栏：项目 / 编辑 / 构建 / 管理；
- 层级项目树：项目→设备/POU，图标、协议/类型徽标、右键编辑设备；
- 多 POU 标签页、关闭、未保存圆点（按 POU 跟踪）；
- 底部“编译消息 / 诊断 / 在线值”分页面板，消息双击定位；
- 状态栏：控制器在线、刷新周期、当前项目/POU、未保存、角色/本地模式、版本、API；
- Monaco 深色主题；
- 登录移入模态框，不再占据命令栏。

截图：`engineering-workbench-phase0.png`

验证：

```text
tsc -b PASS
vitest 7 passed
platform E2E 1 passed（登录→工程→编译→下载→在线值）
```

下一阶段（Phase 1）：IEC 对象模型（设备/任务/全局标签/实例 DB/IO 映射）。

### Phase 0 补充（同日）

- 左/右/底面板可折叠，宽度与折叠状态持久化到 localStorage；
- POU 右键菜单：打开/重命名/删除（新增 `DELETE /api/v1/pous/{id}`）；
- 设备右键菜单：编辑/点表/删除；项目右键：打开/导出/版本；
- Ctrl+S 保存当前 POU；
- 新增 `e2e/workbench.spec.ts`：布局、折叠、属性、右键菜单回归。

## 12. Phase 1 进展（2026-12-03）

已完成：

- 数据模型：`tasks`（循环/事件、周期、优先级、绑定程序、启用）、`global_tags`（类型、地址、设备点绑定、注释、只读、保持）、POU `instance_of`；
- API：任务/标签 CRUD，POU 实例 DB 字段；
- 导出/导入/版本快照包含任务、全局标签、实例关系；
- 前端项目树新增“任务 / 全局标签”，支持新建/编辑/删除；
- 新建 POU 支持 `INSTANCE_DB` 并选择 FUNCTION_BLOCK；
- 截图：`engineering-phase1-iec.png`。

验证：

```text
server go test PASS（tasks/tags/instance DB）
tsc/build PASS
login/workbench E2E PASS
platform E2E 下载项受控制器离线阻塞（非代码问题）
```

未完成：全局标签注入编译、FB 实例运行语义、IO 映射可视化、任务调度下发。

### Phase 1 补充：编译与 IO 映射

- `CompileProjectWithGlobals`：全局标签注入工程 POU，ST 可直接引用；服务端编译/下载自动注入；
- 编译器仍以变量实例方式内联 FB（`m : Motor; m();`），实例 DB 目前为模型/持久化层；
- 新增 `GET /projects/{id}/io-map`，解析 `dev:<device>:<point>` 为设备/点名称；
- 前端「IO 映射」对话框可把全局标签绑定到设备点；
- 截图：`engineering-phase1-iomap.png`。

验证：

```text
compiler go test PASS（global tags / FB instance）
server go test PASS
tsc/build PASS
login/workbench E2E PASS
```

### Phase 1 补充：实例 DB 编译与校验

- 编译器 `CompileProjectWithModel` 接收实例 DB 声明，自动注入 PROGRAM 变量并按 FB 内联展开；
- 服务端编译/下载从 `INSTANCE_DB + instance_of` 生成实例声明，INSTANCE_DB 不参与源码解析；
- 校验：
  - instance DB 必须指向同项目 FUNCTION_BLOCK；
  - 任务：周期 1–60000ms、优先级≥1、程序必须为 PROGRAM；
  - 全局标签绑定设备点需同项目、类型兼容、一个点不可重复映射。
- 编译单元测试：`TestInstanceDBExpansion`。

## 13. Phase 2 进展（2026-12-03）

- 新增底部“交叉引用”页：显示符号、POU:行、代码片段；
- 变量表每行“⌕”与命令栏“引用”触发查询；
- 点击/双击引用跳转到对应 POU 行；
- 后端复用 `GET /projects/{id}/references?name=`；
- 截图：`engineering-phase2-xref.png`。

验证：tsc/build PASS；login/platform/workbench E2E 3 passed。

### Phase 2 补充：声明/实现分离与补全

- 编辑器分为“实现/声明”视图：
  - 实现区只显示语句，隐藏 VAR 块；
  - 声明区只读展示 `header + VAR..END_VAR`，由变量表生成；
  - 编辑实现时用 `joinPouBody` 还原完整 POU；
- 新增 `src/model/stBody.ts` 与 2 个单测（拆分/还原）；
- Monaco 注册 ST 关键字/变量补全，编译诊断以 marker 标注多行；
- 截图：`engineering-phase2-decl.png`。

验证：vitest 9 passed；tsc/build；login/platform/workbench E2E 3 passed。

### Phase 2 补充：项目符号搜索与重命名

- `GET /projects/{id}/search?q=`：变量/POU/标签/代码行，最多 200 条；
- `POST /projects/{id}/rename`：支持 POU 与全局标签重命名，按词边界替换所有 POU 代码；
- 前端「搜索」对话框：结果显示位置、打开跳转、POU/标签重命名；
- E2E 增加搜索用例。

### Phase 2 补充：变量重命名与编译消息导航

- `POST /projects/{id}/rename` 增加 `variable`：
  - 同 POU 重名校验；
  - 词边界替换声明与引用；
  - 同步 `variables.name` 与 POU checksum；
- 前端搜索结果中的变量也可重命名；
- 编译消息面板增加错误/警告计数与“上一条/下一条”导航。

### Phase 2 补充：编译结果缓存

- 编译前计算工程内容签名（POU 名称/类型/实例关系/正文、标签、库）；
- 签名未变直接复用上次编译 JSON，响应头 `X-Compile-Cache: hit`；
- 任一内容变化即 miss 并重编；
- 单测覆盖 miss→hit→内容变更→miss。
- 说明：这是**工程级结果缓存**，不是按 POU 的局部重编；编译器仍一次解析全工程。

### Phase 2 补充：FBD/ST 一致性

- 将既有 `FbdToST` 转换器移植到平台服务端；
- 语言为 FBD 的 POU 编译/下载前自动转换 ST，转换错误返回 `E_FBD`；
- 平台编辑器对 FBD POU 显示 React Flow FBD 画布（复用 FbdEditor），
  新建 POU 可选 ST/FBD；
- 单测覆盖 FBD 图→ST→编译器 IR。
- 说明：FBD 图保存为 JSON 字符串；编译器只接受转换后的 ST。

### Phase 2 补充：强制重编

- `POST /projects/{id}/compile?force=1` 绕过缓存强制重编；
- 前端提供「重编 / 强制重编」入口；
- 单测覆盖 force=1 时缓存 miss。

### Phase 2 补充：按 POU 增量编译

- 编译器新增 `CompileProjectSelected`：解析全工程，但只为选中 POU 生成 IR/包；
- 服务端维护每 POU 内容签名与结果缓存：
  - 全局签名（标签/库）变化 → 全量；
  - 仅变更 POU → 只重编变更 POU；
  - 自动加入引用变更 POU 的调用者闭包；
- 响应头 `X-Compile-Selected` 显示本次编译 POU 数；
- 单测：首次 selected=2，修改 B 后 selected=1；
- `force=1` 仍强制全量。

## 14. P0 工作台对齐 CODESYS（2026-12-03）

参考 CODESYS 截图调整：

- 声明表移至中央上方：类别 / 名称 / 地址·绑定 / 数据类型 / 初值 / 保持 / 注释 / 目标 / 值；
- 声明表高度可拖拽、可折叠；
- 右侧改为「工具箱 / 属性」：
  - 工具箱提供基本指令、位逻辑、运算、功能分组并可插入编辑器；
  - 属性显示项目/POU/任务/标签；
- 代码区位于声明表下方，多标签/底部面板/状态栏保留；
- 右侧默认宽度收窄至 360，声明表最小宽度 700；
- 截图：`engineering-codesys-layout.png`。

验证：tsc/build PASS；login/platform/workbench E2E 3 passed。

### P0 对齐补充

- 声明表类别列使用短标签 IN/OUT/IN-OUT/VAR；
- 工具箱分组可折叠，支持搜索过滤；
- FBD POU：隐藏画布内指令条，右侧工具箱分组（位逻辑/比较/运算/定时计数/变量）直接向画布添加块；
- E2E 增加工具箱插入断言。

### 左侧项目树对齐 CODESYS

- 层级改为：项目 → 设备 →（点表/IO 映射/属性）→ PLC 逻辑 → 程序/任务/全局标签 → 库/版本；
- 项目可独立展开，设备可展开子节点；
- 设备行移除协议徽标，协议放入子节点；
- POU/任务/标签移除右侧类型徽标，减少截断；
- 左栏默认宽度 280；
- 截图：`engineering-codesys-layout.png`。

### 工具箱拖拽与常量列

- 工具箱条目支持拖拽到编辑区：
  - ST：拖入 Monaco 光标处插入片段；
  - FBD：拖入画布添加功能块；
- 声明表新增「常量」列，变量模型/API 持久化 `constant`；
- 后端单测覆盖常量持久化。

### 左侧树错位修复

- 根因：`.list li` 的 `display:flex` 使项目行与子树左右并排；
- 修复：`.tree-projects > li { display:block }`，项目行 `width:100%`；
- 结果：项目行与设备/程序/任务按层级上下排列，选中条覆盖整行。

### 工具箱树形 / 特性列 / 硬件模块

- 工具箱改为树形节点：基本指令→选择/循环/跳转，支持分组折叠、搜索、拖拽；
- 声明表新增「特性」列（RETAIN/CONST/DEV/TGT）与「常量」列；
- 数据类型改为可输入 + 候选（含 ARRAY 示例），允许数组/结构体文本；
- ST 工具箱增加“程序段注释”；
- 新增 `device_modules` 表与 API：
  `GET/POST /devices/{id}/modules`、`PUT/DELETE /device-modules/{id}`；
- 设备树子节点“机架/模块”打开硬件模块对话框（插槽/名称/类型）。
- 单测：常量持久化、设备模块 CRUD。

### FBD 网络注释

- FBD 文档增加可选 `notes`（id/text/x/y）；
- 画布支持 note 节点，属性栏可编辑文本；
- 右侧工具箱“程序段 → 插入网络注释”；
- 转换器忽略 notes，不影响 FBD→ST 编译。

### 硬件模块参数与导入导出

- 机架/模块对话框支持编辑参数 JSON（校验合法性）；
- 项目导出/导入包含 `modules`；
- 版本快照/恢复复用导出结构，包含模块；
- 单测：导出→导入后模块参数保持。

### 模块与 IO 点关联

- `device_points.module_id` 关联模块；
- 点表新增「模块」列，可新增/切换所属模块；
- 创建/更新点时校验模块属于该设备；
- 导出/导入重映射模块 ID，点保持关联；
- 单测覆盖“点→模块”往返。

### 模块参数模板与硬件配置导出

- 模块模板：CPU/DI16/DO16/AI8/AO8/COMM，定义允许参数与类型；
- 创建/更新模块校验参数键与类型，未知参数拒绝；
- `GET /module-templates` 返回模板；
- `GET /projects/{id}/hardware-config` 导出 `nexus.dcs.hardware/1`：
  设备/模块/点；
- 硬件对话框显示模板提示并可下载硬件配置 JSON。

### 编译器 ARRAY（常量下标）

- 词法：识别 `..`，数字不在 `..` 处吞点；
- 声明：`ARRAY[low..high] OF TYPE`；
- 表达式/赋值：`a[0]`、`a[2] := ...`；
- 降低：数组展开为 `a_0..a_n` 标量，保持 NSC/VM 变量布局兼容；
- 限制：仅常量下标；动态下标报 `E_ARRAY_INDEX`，越界报 `E_ARRAY_RANGE`；
- 单测：常量下标 IR、动态下标拒绝；平台 API 编译 `Arr` IR=6。

### Phase 3 监视表骨架

- 底部新增「监视表」页；
- 从当前 POU 变量选择加入，localStorage 持久化；
- 显示名称/类型/位置/值/质量，随在线轮询刷新；
- 当前值来源为 IO 绑定在线值；内部变量强制/在线修改待控制器协议支持。

### 编译器 FOR + 数组

- 支持 `FOR i := 0 TO 2 DO ... END_FOR`；
- 常量边界在解析后展开（最多 256 次），循环变量替换为常量；
- 数组 `a[i]` 展开为 `a_0..a_n`，无需 VM 索引指令；
- 非常量边界报 `E_FOR`；
- 单测：FOR 写数组 3 次；API `ArrLoop` IR=6。

### Phase 3 监视表写值/强制

- 监视表对 `dev:device:point` 绑定变量提供写值/强制/取消；
- 复用设备点写/强制 API；
- 内部变量仍只读，等待控制器变量协议。

### 数组动态下标（无需 VM 改动）

- `a[i]` 运行时下标通过选择链实现：
  - 先求值下标/值到临时变量；
  - 对每个常量下标生成 `IF idx = k THEN 读/写 a_k`；
  - 读表达式结果写入临时变量后加载；
- 无需新增 VM 指令，兼容现有 NSC；
- 单测与 API `DynArr` IR=47 验证；
- 限制：单个数组最多 65 个元素使用动态下标。

### 诊断事件缓冲

- 新增 `event_log` 表；
- 编译/下载写入事件（info/error）；
- `GET /projects/{id}/events`；
- 运行诊断对话框显示事件缓冲（时间/类型/级别/消息）；
- 单测覆盖事件写入/读取。

### NSC v3 变量元数据与控制器 vars API

- NSC v3：payload 追加变量表（名称/类型/scope/index），保留 v1/v2 解析；
- 编译器默认仍发 v1/v2，`NEXUS_NSC_VAR_META=1` 时发 v3；
- 控制器解析 v3，Program 保存变量元数据；
- `GET /ctrl/program/vars`：活动程序变量、值、可写、强制状态；
- `POST /ctrl/program/vars`：按名写值/强制/取消强制；
- 强制值在每次扫描 Halt 前覆盖局部变量；
- 平台代理 `/api/v1/ctrl/vars`，监视表内部变量可写/强制；
- C++ 单测 Ctrl23、Go/平台代理实测通过。

注意：实验室控制器仍为旧二进制，使用 v3 变量功能前需：
1. 部署新 `nexus-ctrl-prog`；
2. 平台服务设置 `NEXUS_NSC_VAR_META=1` 后重新下载。

### 实验室部署（2026-12-03）

- 控制器 `dcs-a0266f7`（aarch64）升级新 `nexus-ctrl-prog`：
  - 备份 `/opt/nexus/bin/nexus-ctrl-prog.bak-20261203065416`；
  - 服务重启后旧程序恢复，active id 正常；
- 平台服务以 `NEXUS_NSC_VAR_META=1` 运行；
- demo 重新下载为 v3 包（active id 40）；
- `GET /api/v1/ctrl/vars` 返回：
  - 输入 x/z、输出 y 只读；
  - 内部变量 count/Start 可写；
- 实测强制 `count=5`、取消强制成功；
- 修正变量表 index 按 scope 编号（输入/输出/局部分别从 0）。

### 平台环境持久化与强制保持

- 平台新增 `run-platform.sh`：启动时加载同目录 `.env`；
- `.env.example` 提供 `NEXUS_NSC_VAR_META=1` 等模板，`.env` 不入库；
- 控制器持久化：
  - `vars.txt` 保存活动程序变量元数据；
  - `forces.txt` 保存强制变量/值；
  - 启动/激活时恢复元数据与强制；
- 实测控制器重启后 `count=7` 仍为 forced；
- C++ 新增 Ctrl24 覆盖 Store 重启恢复。

### 调试暂停/单步与下载前比较

- 控制器新增 `/ctrl/program/debug`：
  - GET：paused/scans；
  - POST action=pause/resume/step；
  - 暂停时扫描线程不执行程序、输出保持；
  - step 执行一次扫描后自动暂停；
- 平台代理 `/api/v1/ctrl/debug`，监视表提供暂停/继续/单步；
- `POST /download?preview=1` 只编译不下载，返回新包 IO/大小与控制器活动槽；
- 前端「比较」显示新包与当前活动程序 IO；
- 实测 scans 暂停不增长，step +1；
- 说明：指令级断点尚未实现，当前单步为“单扫描”。

### 指令级断点/单步

- Program 保存 PC/栈/扫描状态：
  - 暂停保留 PC 与栈，恢复从断点继续；
  - 每次 Exec 可执行一条指令后暂停；
  - 断点 PC 最多 64 个，命中暂停；
  - Resume 跳过当前断点一次；
- `/ctrl/program/debug`：
  - GET 增加 pc/breakpoints；
  - POST action=break pc=.. enabled=..；
- 平台监视表显示 PC/断点，支持设置/清除；
- 实测：断点 PC2 命中 paused，step 后 PC 2→3，清除后恢复扫描。
- 在线修改：仍使用 load+activate 事务式切换；输入/输出点数变化由控制器拒绝，旧程序继续运行。

### 源码行映射 / 代码 CRC / 断点持久化

- 编译器 AST/IR 记录语句行号；
- 平台编译结果 `lines[]` 提供 PC→源码行；
- 断点 UI 改为按源码行设置，映射到 PC；
- 控制器 Slot 增加代码 CRC，`/ctrl/program/state` 返回；
- 下载前比较显示新包 CRC 与活动槽 CRC（相同/不同）；
- `breakpoints.txt` 按程序 ID 持久化，重启恢复；
- 实测：断点 PC0 → 重启控制器后仍存在；
- 多 POU/任务级调试未实现：控制器当前只有单个活动 PROGRAM，无任务调度器。
