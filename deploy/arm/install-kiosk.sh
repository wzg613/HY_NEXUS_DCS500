#!/usr/bin/env bash
# 安装 kiosk 面板(root 运行): 全屏运行画面 + 本机回环自动登录。
# 前置(调用者放好): $KDIR/{start-kiosk.sh(755), nexus-kiosk.service}
# 用法: install-kiosk.sh <user> <oper_password> [kiosk_username]
#   kiosk_username 默认 admin(2026-11-14 事故:曾硬编码 operator,而用户库只有
#   admin ⇒ 大屏自动登录 401 停登录页。该账户必须存在于 users.json)
set -euo pipefail

USER_NAME="${1:?usage: install-kiosk.sh <user> <oper_password>}"
OPER_PASS="${2:?usage: install-kiosk.sh <user> <oper_password> [kiosk_username]}"
KIOSK_USER="${3:-admin}"
HOME_DIR="/home/${USER_NAME}"
KDIR="$HOME_DIR/nexus-deploy/kiosk"

# chromium/xinit 缺失则安装(Debian main 源)
if ! command -v chromium >/dev/null 2>&1 && ! command -v chromium-browser >/dev/null 2>&1; then
    apt-get install -y -qq chromium
fi
command -v xinit >/dev/null 2>&1 || apt-get install -y -qq xinit

# RTL8822CS WiFi 驱动省电在本板上会挂死(IPS 进省电即整机冻结)——强制关闭
cat > /etc/modprobe.d/rtl8822cs-nexus.conf <<'EOF'
options RTL8822CS rtw_ips_mode=0 rtw_power_mgnt=0
EOF

install -d -m 755 -o "$USER_NAME" -g "$USER_NAME" "$KDIR"
install -d -m 700 -o "$USER_NAME" -g "$USER_NAME" "$KDIR/profile"
chown "$USER_NAME:$USER_NAME" "$KDIR/start-kiosk.sh" "$KDIR/nexus-kiosk.service"
chmod 755 "$KDIR/start-kiosk.sh"

# 凭据(root:0600,仅 8082 实例经 systemd 读取;只注入回环来源页面)
ENV_FILE="$KDIR/kiosk.env"
if [ ! -f "$ENV_FILE" ]; then
    printf 'NEXUS_RUNTIME_AUTH=%s\n' "$(printf '%s:%s' "$KIOSK_USER" "$OPER_PASS" | base64 -w0)" > "$ENV_FILE"
    chmod 600 "$ENV_FILE"; chown root:root "$ENV_FILE"
    echo "kiosk.env created (user=$KIOSK_USER)"
fi

DROPDIR="/etc/systemd/system/nexus-static@8082.service.d"
mkdir -p "$DROPDIR"
cat > "$DROPDIR/kiosk-auth.conf" <<EOF
[Service]
EnvironmentFile=$KDIR/kiosk.env
EOF

cp "$KDIR/nexus-kiosk.service" /etc/systemd/system/nexus-kiosk.service
systemctl daemon-reload
systemctl disable lightdm 2>/dev/null || true
systemctl set-default multi-user.target
systemctl enable nexus-kiosk.service
systemctl restart "nexus-static@8082.service"
echo "kiosk installed (multi-user default; lightdm disabled; 8082 restarted)"
