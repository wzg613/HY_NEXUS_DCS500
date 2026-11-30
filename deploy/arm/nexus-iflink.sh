#!/usr/bin/env bash
# NexusScada 接口启停门(2026-10-06):工作站 sudo 为 sudo-rs,不支持命令参数
# 通配符——`ip link set dev * up` 无法进入 sudoers。收敛为 root 侧校验包装:
# 严格校验接口名与动作后执行 ip link set dev <iface> <up|down>。
# 由 install-network-sudoers.sh 安装到 /usr/local/bin/nexus-iflink(root 755),
# sudoers 授予该包装(无参数条目=任意参数,参数由本脚本把守)。
# 用法: nexus-iflink <iface> <up|down>   退出码:0=已执行;2=参数被拒绝。
set -euo pipefail
[[ $# -eq 2 ]] || { echo "ERR: usage: nexus-iflink <iface> <up|down>" >&2; exit 2; }
IFACE="$1"
ACTION="$2"
# IFNAMSIZ-1=15;防参数进 shell/越权路径(本脚本不以 shell 解释参数,双保险)
[[ "$IFACE" =~ ^[A-Za-z0-9._-]{1,15}$ ]] || { echo "ERR: bad iface name" >&2; exit 2; }
case "$ACTION" in
    up|down) ;;
    *) echo "ERR: action must be up or down" >&2; exit 2 ;;
esac
IP=$(command -v ip)
exec "$IP" link set dev "$IFACE" "$ACTION"
