# 通用 PLC 工程平台 P2 说明（2026-12）

本文档对应 `platform/` 与 `engineering-station/` 的 P2 收尾版本。

## 1. 库管理

- `libraries`：名称、版本、内容、可见性（`PUBLIC`/`PRIVATE`）、依赖。
- `library_deps`：依赖 `name@version`。
- 编译前校验：
  - 同名库版本冲突；
  - 依赖缺失；
  - 依赖版本不匹配；
  - 失败返回 `400 E_LIB`。
- 命名空间：库 POU 编译为 `Lib__Name`；工程调用 `Lib.Func` 或唯一 `Func` 自动重写。
- `PRIVATE` 库不进入工程可见符号表。

限制：不做版本求解；PRIVATE 库内部依赖同样受可见性约束。

## 2. 认证与 RBAC

- `POST /api/v1/login`：`users` 表 SHA-256 校验；未建用户时兼容 `admin / Nexus@Scada2026`。
- `POST /api/v1/logout`、`POST /api/v1/refresh`。
- Token 有效期 `NEXUS_TOKEN_TTL` 秒（默认 28800）。
- `NEXUS_AUTH=1` 启用 Bearer 中间件：
  - 未登录/过期 → 401；
  - `viewer` 只读；
  - `users`、`license/activate`、`PUT /settings` 仅 `admin`。
- 前端：登录/退出、角色与过期时间显示、401 清理登录态。

默认 `NEXUS_AUTH` 关闭，便于内网开发；生产必须开启。

## 3. 版本与快照

- `project_versions` 保存项目/POU/变量/设备/点表/强制。
- 恢复为**原地覆盖**，恢复前按设置自动快照。
- `settings`：
  - `versionKeep`（默认 20，1–500）
  - `autoSnapshot`（默认 true）
  - `cleanupDays`（默认 0，关闭）
- 版本比较：`GET /projects/{id}/versions/{vid}/diff`（按 POU 内容）。

## 4. 许可

- 机器码：主机名 + 网卡 MAC 的 SHA-256 前 16 位。
- Ed25519 验签：`NEXUS_LICENSE_PUB`（hex 公钥）。
- `GET /api/v1/license`、`POST /api/v1/license/activate`。
- 有效许可按 `limits` 强制项目/设备/点数。
- `NEXUS_ENFORCE_LICENSE=1` 且无有效许可时，默认 3 项目/5 设备/500 点。
- 换机：`POST /api/v1/license/transfer`，本机许可重命名为 `.transferred`。

## 5. 用户与前端

- `GET/POST /users`、`DELETE /users/{id}`（admin）。
- 前端入口：登录/退出、用户、库、版本、设置、许可。
- 平台默认地址 `http://127.0.0.1:8086`。

## 6. 验证

```text
platform/server:   go test -count=1 ./...   PASS
platform/compiler: go test -count=1 ./...   PASS
engineering-station: npm run build          PASS
engineering-station: npm test               7 passed
```

## 7. 已知限制

- 库版本冲突只报错，不做求解；
- 许可无在线激活/吊销列表；
- 用户密码为 SHA-256（未加盐），生产需替换为 Argon2/bcrypt；
- 平台 API 默认不启用鉴权（需 `NEXUS_AUTH=1`）；
- 版本恢复覆盖当前内容，不回滚运行中的控制器程序。

## 8. 运行诊断（P3）

- `GET /api/v1/diagnostics`：版本、运行时长、采集设备/点/有效值、扫描耗时、最近扫描、控制器/Modbus 地址、许可状态。
- 前端「运行诊断」对话框每 3 秒刷新。

## 9. 端到端测试

- `engineering-station/e2e/platform.spec.ts`：登录 → 工程 → 编译 → 下载 → 在线值；
- 运行：`CHROME_BIN=<chromium> npm run test:e2e -- e2e/platform.spec.ts`；
- 依赖平台服务 `:8086`、Vite `:5180`、控制器 `192.168.1.5`；
- CI 只运行 `e2e/login.spec.ts`（无控制器环境）。

## 10. 报警历史（P3）

- `alarm_events`：变量、目标、消息、级别、时间、确认状态。
- 写控制器失败首次发生时落库（去重，恢复后重置）。
- API：
  - `GET /projects/{id}/alarm-events`
  - `POST /alarm-events/{id}/ack`
- 前端报警对话框分「当前」与「历史事件」，支持确认。

## 11. 点历史（P3）

- `point_history`：设备/点/时间/值/质量，默认 5 秒采样（`NEXUS_HISTORY_SEC`）。
- 保留 24 小时，10 分钟清理一次。
- `GET /devices/{id}/history?pointId=&minutes=60`。
- 前端点表「史」查看最近 60 分钟样本与最小/最大值。
