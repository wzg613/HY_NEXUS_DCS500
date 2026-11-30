#!/usr/bin/env bash
# 安装 WireGuard 管理 sudoers 白名单(镜像 install-network-sudoers.sh 范式)。
# 白名单按 manager 实际调用逐条精确到 argv:
#   wg show wg0 / wg-quick up wg0 / wg-quick down wg0
#   nexus-wg-conf-write(conf 校验写入门)/ cat 同文件
#   内核支持探测: ip link add wg-probe type wireguard / ip link del wg-probe
# 不授予 wg/wg-quick 任意参数——wg-quick up <任意conf> 可经 PostUp 以 root
# 执行任意命令,wg show wg0 private-key 可直读接口私钥。
#
# P1(2026-10-05 审计):曾直接授予 `tee /etc/wireguard/wg0.conf`——服务用户
# 可绕过 manager 字段校验写入 PostUp=<任意命令> 再 `wg-quick up wg0` 以 root
# 执行(写 conf + up = 完整提权链)。conf 写入改为 root 侧校验包装
# nexus-wg-conf-write(剥钩子行 + 原子落盘 + 0600,manager 回退链兼容旧设备)。
# 用法: root 运行 install-wg-sudoers.sh <user>
set -euo pipefail

if [[ $# -lt 1 ]]; then
    echo "usage: $0 <user>" >&2
    exit 1
fi
USER_NAME="$1"

WG=$(command -v wg) || { echo "ERR: wg not found" >&2; exit 1; }
WQ=$(command -v wg-quick) || { echo "ERR: wg-quick not found" >&2; exit 1; }
CAT=$(command -v cat)
IP=$(command -v ip)

# 安装 conf 校验写入门(root:root 0755;与脚本同目录取件)
SELF_DIR=$(cd "$(dirname "$0")" && pwd)
install -m 755 "${SELF_DIR}/nexus-wg-conf-write.sh" /usr/local/bin/nexus-wg-conf-write

# sudoers 命令列表必须逗号分隔;每条精确到完整 argv
ENTRIES="$WG show wg0"
ENTRIES+=", $WQ up wg0, $WQ down wg0"
ENTRIES+=", /usr/local/bin/nexus-wg-conf-write, $CAT /etc/wireguard/wg0.conf"
ENTRIES+=", $IP link add wg-probe type wireguard, $IP link del wg-probe"

# 预建 conf 文件(0600 root):新建文件权限会随 root umask 变 0644(内含
# 全部私钥)。空内容不影响后端 exists 判定(按内容非空)。
install -d -m 700 /etc/wireguard
[ -f /etc/wireguard/wg0.conf ] || install -m 600 /dev/null /etc/wireguard/wg0.conf

TMP=$(mktemp)
printf '%s ALL=(root) NOPASSWD: %s\n' "$USER_NAME" "$ENTRIES" > "$TMP"
chmod 440 "$TMP"
if ! visudo -cf "$TMP" >/dev/null; then
    rm -f "$TMP"
    echo "sudoers validation failed" >&2
    exit 1
fi
install -m 440 "$TMP" /etc/sudoers.d/nexus-wireguard
rm -f "$TMP"
echo "wg-sudoers-ok: $ENTRIES"
