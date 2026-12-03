# 发布与升级 Runbook

## 平台服务

```bash
sudo deploy/platform/install-platform.sh
cat /etc/nexus/platform.env   # 现场地址/变量元数据开关
systemctl status nexus-platform
journalctl -u nexus-platform -f
```

- 环境文件权限 640；
- 不要把口令/私钥写入仓库或环境文件；
- 控制器地址、DB 路径按现场修改。

## 控制器升级

```bash
# 1. 本机构建 aarch64
cmake --build build/ctrl-arm-runtime --target nexus-ctrl-prog -j4
# 2. 升级（交互输入 SSH 口令；脚本不保存）
deploy/ctrl/upgrade-controller.sh 192.168.1.5 linaro \
  build/ctrl-arm-runtime/ctrl/nexus-ctrl-prog
```

升级脚本会：

1. 备份为 `nexus-ctrl-prog.bak-<时间>`；
2. 替换二进制；
3. 重启服务；
4. 输出 `active` 与备份名。

## 回滚

```bash
ssh <user>@<host>
sudo install -m 755 /opt/nexus/bin/nexus-ctrl-prog.bak-<时间> /opt/nexus/bin/nexus-ctrl-prog
sudo systemctl restart nexus-ctrl-prog
```

## 平台回滚

工程站「回滚」按钮或：

```bash
curl -X POST http://<platform>:8086/api/v1/projects/<id>/rollback
```

## 发布检查

- [ ] `go test ./...`（platform/server）
- [ ] `nexus_ctrl_tests` 全绿
- [ ] `npm run build`、E2E
- [ ] 控制器 `systemctl status`
- [ ] `/ctrl/program/state`、`/ctrl/tasks` 正常
- [ ] 下载前比较差异符合预期
- [ ] 回滚演练成功
- [ ] 备份文件保留

## 控制器回滚演练（2026-12-03）

```text
备份 20261203073100 → 安装 → restart → active
恢复当前二进制 → restart → active
/ctrl/program/state、/ctrl/tasks 正常
```

## 72h Soak

```bash
mkdir -p .artifacts/soak
python3 deploy/soak/soak_controller.py --duration-hours 72 \
  --out .artifacts/soak/soak-controller.csv
```

记录：时间、HTTP 延迟、活动程序、任务数、执行总数、fault、暂停、错误。

并发验证：

```text
MainTask 100ms
SoakTask  50ms
executions 比例约 1:2，fault=0
```

## 工程站 Web UI（用户级安装）

```bash
cd engineering-station && npm run build
deploy/platform/install-engineering.sh
```

- 安装到 `~/.local/opt/nexus-engineering`；
- 端口 5180；
- 写入 `~/.config/autostart` 与用户 systemd 单元；
- 不依赖 root。

## .7 当前安装（2026-12-03）

```text
~/.local/opt/nexus-platform/{.bin/server,run-platform.sh,.env}
~/.local/opt/nexus-engineering/{dist,run-web.sh}
~/.local/var/nexus-platform/platform.db
~/.config/systemd/user/nexus-platform.service
~/.config/systemd/user/nexus-engineering.service
~/.config/autostart/nexus-platform.desktop
~/.config/autostart/nexus-engineering.desktop
```

当前由受管进程运行（用户 bus 不可用）：
- 平台 `:8086`
- 工程站 `:5180`
