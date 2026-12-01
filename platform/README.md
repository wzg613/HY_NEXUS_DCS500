# Nexus DCS 通用 PLC 平台（P0）

按 `docs/dcs/22/23/24` 实施，当前处于 **P0 Sprint 0**：

| 模块 | 状态 |
|---|---|
| `compiler/` | ST 词法/语法/AST/IR + 诊断骨架；NSC 后端待实现 |
| `server/` | SQLite 工程模型（Project/POU）、schema v0、仓储测试 |

## 编译器

```bash
cd platform/compiler
go test ./...
```

- `Compile(src)` → `Pou` + `IR` + `Diagnostics`；
- 目标后端接口 `Backend`，P0 实现 `NSCBackend`（现有 VM 字节码）。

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

- 编译器：语义/类型、FB/FC、NSC 后端编码；
- 服务：变量/设备/任务、API、迁移工具；
- 前端：接新 Project API、变量表、错误列表。
