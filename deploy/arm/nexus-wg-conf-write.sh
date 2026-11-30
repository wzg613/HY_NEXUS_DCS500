#!/usr/bin/env bash
# NexusScada WireGuard conf 校验写入门(2026-10-05 审计 P1)。
#
# 背景:sudoers 若直接授予 `tee /etc/wireguard/wg0.conf`,服务用户可以绕过
# manager 的字段校验,直接写入 PostUp=<任意命令> 再 `wg-quick up wg0`——
# wg-quick 会以 root 执行钩子,构成完整 root 提权链。conf 写入必须经本
# root 侧包装:钩子行白名单 + 临时文件原子落盘 + 0600。
#
# 钩子白名单:manager 唯二合法钩子是"局域网转发"开关的两条固定常量
# (ip_forward + MASQUERADE,见 wireguard.go wgPostUp/wgPreDown),逐字节
# 精确匹配;其余 PreUp/PostUp/PreDown/PostDown 一律拒绝。
#
# 由 install-wg-sudoers.sh 安装到 /usr/local/bin/nexus-wg-conf-write
# (root:root 0755);sudoers 白名单授予该脚本而非 tee。
# 用法: conf 内容从 stdin 读入。退出码:0=已写入;2=内容被拒绝。
set -euo pipefail

CONF=/etc/wireguard/wg0.conf
POSTUP_OK='PostUp = sysctl -w net.ipv4.ip_forward=1; iptables -t nat -A POSTROUTING -s 10.8.0.0/24 -j MASQUERADE'
PREDOWN_OK='PreDown = sysctl -w net.ipv4.ip_forward=0; iptables -t nat -D POSTROUTING -s 10.8.0.0/24 -j MASQUERADE'

install -d -m 700 /etc/wireguard
TMP=$(mktemp /etc/wireguard/.wg0.conf.XXXXXX)
trap 'rm -f "$TMP"' EXIT
cat > "$TMP"
# 拒绝路径:awk exit 2 → set -e 中止,trap 清理临时文件。
awk -v ok1="$POSTUP_OK" -v ok2="$PREDOWN_OK" '
    tolower($0) ~ /^[[:space:]]*(preup|postup|predown|postdown)[[:space:]]*=/ {
        line = $0
        sub(/^[[:space:]]+/, "", line)
        if (line != ok1 && line != ok2) {
            printf "ERR: hook line not allowed: %s\n", line > "/dev/stderr"
            exit 2
        }
    }' "$TMP"
chmod 600 "$TMP"
mv -f "$TMP" "$CONF"
trap - EXIT
echo wg-conf-write-ok
