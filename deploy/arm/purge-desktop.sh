#!/usr/bin/env bash
# 桌面环境一次性清理脚本(Xfce/lightdm 系,ARM 网关设备用)。
# 用法(root):
#   bash purge-desktop.sh            # 演练:只输出将删除清单与白名单核对
#   CONFIRM=I-KNOW bash purge-desktop.sh   # 真执行
# 护栏:白名单(网络/远程/固件/X 栈/chromium)命中即中止;执行前存 dpkg 清单。
set -uo pipefail

# 确认方式:环境变量 CONFIRM=I-KNOW 或第一个参数 I-KNOW 均可
CONFIRM="${CONFIRM:-${1:-}}"
KEEP_RE='network-manager|wpasupplicant|modemmanager|openssh-server|firmware-|chromium|xserver-xorg|x11-common|xinit|quectel|linux-image'
CAND="lightdm lightdm-gtk-greeter lightdm-gtk-greeter-settings liblightdm-gobject-1-0 \
openbox task-desktop task-xfce-desktop xfce4 xfce4-session xfce4-panel xfce4-settings \
xfce4-appfinder xfce4-power-manager xfce4-power-manager-data xfce4-pulseaudio-plugin \
xfce4-screenshooter xfce4-helpers xfce4-battery-plugin thunar mousepad ristretto xfce4-terminal"

INST=""
for p in $CAND; do
    if dpkg -l "$p" 2>/dev/null | grep -q '^ii'; then
        INST="$INST $p"
    fi
done
if [ -z "$INST" ]; then
    echo "未发现待清理的桌面包"
    exit 0
fi
echo "== 候选:$INST"

SIM="$(apt-get -s purge $INST 2>/dev/null)"
echo "$SIM" | grep -E '^(Remv|Purg)' > /tmp/purge-removals.txt
COUNT=$(wc -l < /tmp/purge-removals.txt)
BAD=$(grep -cE "$KEEP_RE" /tmp/purge-removals.txt || true)
echo "== purge 将删除 $COUNT 个包,白名单命中 $BAD"
echo "$SIM" | grep -E '^(Remv|Purg)' | awk '{print $2}' | tr '\n' ' ' | head -c 2000; echo

AR="$(apt-get -s autoremove --purge 2>/dev/null | grep -E '^(Remv|Purg)')"
AR_N=$(echo "$AR" | grep -c '^[RP]' || true)
AR_BAD=$(echo "$AR" | grep -cE "$KEEP_RE" || true)
echo "== purge 后 autoremove 将再删 $AR_N 个包,白名单命中 $AR_BAD"
echo "$AR" | awk '{print $2}' | tr '\n' ' ' | head -c 2000; echo

if [ "$BAD" != "0" ] || [ "$AR_BAD" != "0" ]; then
    echo "!! 白名单命中,中止。请人工核对上方清单。"
    exit 1
fi
if [ "$CONFIRM" != "I-KNOW" ]; then
    echo "== 演练结束(传 CONFIRM=I-KNOW 执行) =="
    exit 0
fi

dpkg --get-selections > /root/dpkg-selections-backup.txt
echo "已存档包清单: /root/dpkg-selections-backup.txt"
apt-get purge -y $INST
# purge 后会新孤儿出依赖库(xfce 库族/x11-apps/xorg 元包等):
# 基于新状态再模拟一次,白名单核对通过才真删
SIM2="$(apt-get -s autoremove --purge 2>/dev/null | grep -E '^(Remv|Purg)')"
BAD2=$(echo "$SIM2" | grep -cE "$KEEP_RE" || true)
echo "== purge 后 autoremove 二次核对: 白名单命中 $BAD2,共 $(echo "$SIM2" | grep -c '^[RP]') 个包"
echo "$SIM2" | awk '{print $2}' | tr '\n' ' ' | head -c 2000; echo
if [ "$BAD2" != "0" ]; then
    echo "!! autoremove 白名单命中,已跳过,请人工处理"
    exit 1
fi
apt-get autoremove --purge -y
echo "== 桌面清理完成 =="
