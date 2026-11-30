#!/usr/bin/env bash
# NexusScada kiosk 会话：X → 屏幕尺寸稳定 → chromium 全屏运行画面。
# 以 root 运行 X（绕开 logind 暂停 fd），chromium 以 linaro 运行（与
# profile 属主一致）。由 nexus-kiosk.service 拉起，崩溃 systemd 自愈。
set -u

URL="https://127.0.0.1:8082/"
XORG="/usr/lib/xorg/Xorg"          # 直调真实 Xorg，绕过 Xorg.wrap 的控制台检查
CHROME="$(command -v chromium || command -v chromium-browser || true)"
[ -z "$CHROME" ] && { echo "[kiosk] no chromium found"; exit 1; }

# 等 8082 就绪(最长 120s；manager 冷启动含采集加载)
for i in $(seq 1 60); do
    if curl -skf -o /dev/null "$URL"; then break; fi
    sleep 2
done

# 等显示面板：HDMI 未连接时反复拉起 X 会冲击显示路径(厂商内核已两次
# 因此挂死)，改为轮询 HDMI 状态，插入后自动开始 kiosk。
# P1(2026-10-08):X 被杀(部署滚动重启)后 dwhdmi 热插拔状态可能卡在
# disconnected——30s 后强制 status=on 重驱一次时序(实测内核立即恢复
# 720p60 输出)，此后继续轮询等物理插入。
kioskHdmiForced=0
for i in $(seq 1 1500); do
    for c in /sys/class/drm/card*-HDMI-A-1; do
        [ -f "$c/status" ] || continue
        if [ "$(cat "$c/status")" = "connected" ]; then break 2; fi
        if [ "$kioskHdmiForced" = "0" ] && [ "$i" -ge 15 ]; then
            echo on > "$c/status" 2>/dev/null || true
            kioskHdmiForced=1
        fi
    done
    sleep 2
done

# 清理上一轮残留(锁/僵尸实例)
chvt 7 2>/dev/null || true
rm -f /tmp/.X0-lock /tmp/.X11-unix/X0
pkill -9 -x chromium 2>/dev/null || true
pkill -9 -x Xorg 2>/dev/null || true
sleep 1
rm -f /home/linaro/nexus-deploy/kiosk/profile/Singleton*

# X:root 身份直开 DRM;linaro 身份走 video 组。输出进单元 journal。
"$XORG" :0 -ac -novtswitch -sharevts vt7 &
X_PID=$!

# 等 X 就绪(xdpyinfo 可连)
for i in $(seq 1 50); do
    DISPLAY=:0 xdpyinfo >/dev/null 2>&1 && break
    sleep 0.3
done

# 等屏幕尺寸稳定：X 启动初期 Rockchip DRM 会经历回退/过渡尺寸，
# chromium 按启动时刻的屏幕尺寸定窗口——尺寸未稳就启动会得到半屏窗口。
prev=""
cur=""
for i in $(seq 1 60); do
    cur=$(DISPLAY=:0 xrandr 2>/dev/null | awk '/^Screen 0:/{gsub(",","");print $8 "x" $10}')
    if [ -n "$cur" ] && [ "$cur" = "$prev" ]; then
        break
    fi
    prev="$cur"
    sleep 0.5
done
W=${cur%x*}
H=${cur#*x}
W=${W:-1920}
H=${H:-1200}
echo "[kiosk] screen size: ${W}x${H}"

DISPLAY=:0 xset s off -dpms 2>/dev/null || true
DISPLAY=:0 xrandr --fb "${W}x${H}" 2>/dev/null || true

# 浏览器:root 身份降到 linaro 运行(与 profile 属主一致)。
# 显式 window-size/window-position：不依赖 chromium 对过渡期屏幕尺寸的
# 探测，kiosk 窗口严格铺满全屏。
if [ "$(id -u)" = "0" ]; then
    exec runuser -u linaro -- env DISPLAY=:0 \
        "$CHROME" \
        --kiosk --start-fullscreen --window-size="${W},${H}" --window-position=0,0 \
        --noerrdialogs --disable-infobars --disable-session-crashed-bubble \
        --ignore-certificate-errors --no-first-run --no-default-browser-check \
        --remote-debugging-port=9222 \
        --check-for-update-interval=31536000 --overscroll-history-navigation=0 \
        --user-data-dir="/home/linaro/nexus-deploy/kiosk/profile" \
        "$URL"
fi
exec "$CHROME" \
    --kiosk --start-fullscreen --window-size="${W},${H}" --window-position=0,0 \
    --noerrdialogs --disable-infobars --disable-session-crashed-bubble \
    --ignore-certificate-errors --no-first-run --no-default-browser-check \
    --remote-debugging-port=9222 \
    --check-for-update-interval=31536000 --overscroll-history-navigation=0 \
    --user-data-dir="/home/linaro/nexus-deploy/kiosk/profile" \
    "$URL"
