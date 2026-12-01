# Nexus DCS 通用 PLC 平台（P0）

按 `docs/dcs/22/23/24` 实施，当前处于 **P0 Sprint 0**：

| 模块 | 状态 |
|---|---|
| `compiler/` | ST 前端 + IR + IF/类型检查 + FB/FC 内联 + **NSC 后端**（与旧编译器逐字节一致） |
| `server/` | SQLite 工程模型 + Project/POU/编译/变量/符号/引用 API + 测试 |

## 编译器

```bash
cd platform/compiler
go test ./...
```

- `Compile(src)` → `Pou` + `IR` + `Diagnostics`；
- 服务端 `POST /api/v1/compile`、`POST /api/v1/projects/{id}/compile` 调用编译器；
- `NSCBackend.Emit` 输出 NSB1 包，已与 `nexus-stc` 对 3 个样例逐字节一致；
- 真机 `.5` 验证：新编译器包 → 加载/绑定/激活 → `AO0=41` 读出 `AO1=42`；
- FB/FC：`CompileUnit` 做内联/实例展平（P0 受限语义）。

## 工程服务

```bash
cd platform/server
go test ./...
```

- `Open(path)` 打开/初始化 SQLite；
- `CreateProject/GetProject/ListProjects`；
- `CreatePou/ListPous`；
- schema 见 `schema.sql`。

## 下一 Sprint

- 服务：变量/设备/任务 API、迁移工具；
- 前端：接新 Project API、变量表、错误列表；
- `.nxdproj` 导入。
