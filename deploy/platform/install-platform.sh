#!/usr/bin/env bash
# 安装平台服务（需要 root）。不会写入控制器密钥/口令。
set -euo pipefail
if [[ $EUID -ne 0 ]]; then echo "需要 root" >&2; exit 1; fi
SRC="$(cd "$(dirname "$0")/../.." && pwd)/platform/server"
DEST=/opt/nexus/platform
install -d -o nexus -g nexus "$DEST"
install -d "$DEST/.bin"
install -m 755 "$SRC/.bin/server" "$DEST/.bin/server"
install -m 755 "$SRC/run-platform.sh" "$DEST/run-platform.sh"
if [[ ! -f /etc/nexus/platform.env ]]; then
  install -d -m 750 /etc/nexus
  cat > /etc/nexus/platform.env <<ENV
NEXUS_HTTP_ADDR=:8086
NEXUS_CTRL_URL=http://127.0.0.1:8099
NEXUS_CTRL_MODBUS=127.0.0.1:1502
NEXUS_DB=/var/lib/nexus/platform/platform.db
NEXUS_NSC_VAR_META=1
ENV
  chmod 640 /etc/nexus/platform.env
fi
install -m 644 "$(dirname "$0")/nexus-platform.service" /etc/systemd/system/nexus-platform.service
systemctl daemon-reload
systemctl enable --now nexus-platform
systemctl --no-pager status nexus-platform
