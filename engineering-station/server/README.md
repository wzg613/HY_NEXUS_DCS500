# Nexus DCS 工程站后端

轻量 Go 服务，替代 NexusScada 管理器，提供工程站所需接口：

- `POST /api/v1/auth/login`
- `GET/POST/DELETE /api/v1/ctrl/programs*`
- `POST /api/v1/ctrl/compile`
- `POST /api/v1/ctrl/fbd/compile`
- `POST /api/v1/ctrl/programs/activate|rollback`
- `PUT /api/v1/ctrl/programs/{id}/bindings`
- `GET /api/v1/ctrl/io`
- `GET /api/v1/ctrl/reconcile`

## 运行

```bash
go build -o bin/eng-server .
NEXUS_STC=/path/to/nexus-stc \
NEXUS_CTRL_URL=http://127.0.0.1:8099 \
NEXUS_CTRL_MODBUS=127.0.0.1:1502 \
NEXUS_HTTP_ADDR=:8085 \
./bin/eng-server
```

环境变量：

| 变量 | 默认 |
|---|---|
| `NEXUS_HTTP_ADDR` | `:8085` |
| `NEXUS_CTRL_URL` | `http://127.0.0.1:8099` |
| `NEXUS_CTRL_MODBUS` | `127.0.0.1:1502` |
| `NEXUS_STC` | `nexus-stc` |
| `NEXUS_PROGRAMS_PATH` | `ctrl-programs.json` |
| `NEXUS_ADMIN_USER/PASS` | `admin` / `Nexus@Scada2026` |
| `NEXUS_AUTH_DISABLED` | 未设置 |

## 验证

```text
登录 / 编译 / IO 读取通过；
上传 .nsc → 绑定 AO0→AO1 → 激活 → 写 AO0=41 → 读 AO1=42 通过。
```
