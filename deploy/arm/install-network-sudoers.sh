#!/usr/bin/env bash
# 安装 NexusScada 网络管理所需的最小 sudoers 白名单(仅限指定用户)。
# 用法(以 root 运行): install-network-sudoers.sh <user>
#
# P1(2026-10-05 审计收敛):白名单按 manager 实际的 sudo 调用逐条精确到 argv:
#   nmcli …                网络管理面子命令形态过多,保留命令级
#   mmcli -m any -J        调制解调器状态(唯一 sudo 形态)
#   pkill -f quectel-CM    4G 拨号进程停止(此前命令级可杀任意 root 进程)
#   接口启停:root 校验包装 nexus-iflink(严格校验 iface+up|down)
# 移除条目:pgrep / quectel-CM 直启——manager 对两者都不经 sudo。
#
# P1(2026-10-06 现场修正):接口启停的直写条目 `ip link set dev * up/down`
# 含参数通配符——工作站 sudo 为 sudo-rs 0.2.x,通配符参数非法,曾致整份
# 白名单被 visudo 拒收。安装器按宿主能力自适应:先试"直写条目+包装"双形
# (经典 sudo,设备现用);visudo 拒收(sudo-rs)则降级为仅包装条目。
set -euo pipefail

USER_NAME="${1:?usage: install-network-sudoers.sh <user>}"

# 安装接口启停门(root:root 0755;与脚本同目录取件)
SELF_DIR=$(cd "$(dirname "$0")" && pwd)
install -m 755 "${SELF_DIR}/nexus-iflink.sh" /usr/local/bin/nexus-iflink

p() { command -v "$1"; }
NMCLI=$(p nmcli)
IP=$(p ip)
PKILL=$(p pkill)
MMCLI=$(command -v mmcli || true)

ENTRIES="$NMCLI"
if [ -n "$MMCLI" ]; then
    ENTRIES="$ENTRIES, $MMCLI -m any -J"
fi
if [ -n "$PKILL" ]; then
    ENTRIES="$ENTRIES, $PKILL -f quectel-CM"
fi
ENTRIES="$ENTRIES, /usr/local/bin/nexus-iflink"

FILE=/etc/sudoers.d/nexus-network
write_sudoers() { # $1=含直写通配符条目(1)或仅包装(0)
    local extra=""
    if [ "$1" = "1" ] && [ -n "$IP" ]; then
        extra=", $IP link set dev * up, $IP link set dev * down"
    fi
    printf '%s ALL=(root) NOPASSWD: %s%s\n' "$USER_NAME" "$ENTRIES" "$extra" > "$FILE"
}
install_sudoers() {
    chmod 440 "$FILE"
    if visudo -cf "$FILE" >/dev/null; then
        return 0
    fi
    rm -f "$FILE"
    return 1
}

# 形态一:直写+包装(经典 sudo);形态二:仅包装(sudo-rs,参数通配符非法)。
if write_sudoers 1 && install_sudoers; then
    echo "sudoers installed (direct-iflink form): $FILE"
elif write_sudoers 0 && install_sudoers; then
    echo "sudoers installed (wrapper-only form, sudo-rs): $FILE"
else
    echo "sudoers validation failed; $FILE removed" >&2
    exit 1
fi
echo "entries: $(cat "$FILE")"
