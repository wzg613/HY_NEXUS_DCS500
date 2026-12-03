#!/usr/bin/env bash
# 升级实验室控制器二进制（需 SSH 免密/交互认证；不在脚本内保存口令）。
# 用法: upgrade-controller.sh <host> <user> <local-binary>
set -euo pipefail
HOST="${1:?host}"; USER="${2:?user}"; BIN="${3:?binary}"
[[ -f "$BIN" ]] || { echo "binary not found: $BIN" >&2; exit 1; }
TS=$(date +%Y%m%d%H%M%S)
TMP=/tmp/nexus-ctrl-prog.new
scp "$BIN" "$USER@$HOST:$TMP"
ssh "$USER@$HOST" "set -e; sudo cp -a /opt/nexus/bin/nexus-ctrl-prog /opt/nexus/bin/nexus-ctrl-prog.bak-$TS; sudo install -m 755 $TMP /opt/nexus/bin/nexus-ctrl-prog; sudo systemctl restart nexus-ctrl-prog; rm -f $TMP; systemctl is-active nexus-ctrl-prog; echo backup=nexus-ctrl-prog.bak-$TS"
