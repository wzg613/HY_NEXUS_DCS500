# 工程站无显示环境启动测试（2026-12-01）

## 环境

主机无 `DISPLAY`、无 Wayland、无 Xvfb，且无 root/sudo。

## 无 root 安装 Xvfb

```bash
apt-get download xvfb
dpkg-deb -x xvfb_*.deb .xorg
```

## 启动

```bash
Xvfb :99 -screen 0 1440x900x24 -nolisten tcp &
mkdir -p apphome/.local/share apphome/.config apphome/.cache
HOME=$PWD/apphome \
XDG_DATA_HOME=$PWD/apphome/.local/share \
XDG_CONFIG_HOME=$PWD/apphome/.config \
XDG_CACHE_HOME=$PWD/apphome/.cache \
DISPLAY=:99 \
WEBKIT_DISABLE_COMPOSITING_MODE=1 \
WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1 \
./squashfs-root/AppRun
```

关键点：

- Tauri 首次启动需要写 `$HOME/.local/share`，必须把 `HOME/XDG_*` 指向可写目录；
- 否则报 `Failed to setup app: 只读文件系统`；
- Xvfb 无 DRI3，出现 `libEGL warning` 属正常。

## 截图

```bash
DISPLAY=:99 xwd -root -out shot.xwd
# 用 Python 解析 XWD（107 字节头 + 调色板 + BGRX）转 PNG
```

结果：应用窗口成功显示登录页，见 `engineering-headless-launch.png`。

## 结果

- AppImage 解包/依赖完整；
- Xvfb 下成功启动；
- 登录页渲染正常（默认后端 `http://127.0.0.1:8085`）。

## 登录与工作区

用 Playwright + headless Chrome 对同一前端执行登录（后台 8085）：

- 地址 `http://127.0.0.1:5180`
- 账号 `admin / Nexus@Scada2026`
- 结果：进入工作区，项目树/ST 编辑器/在线状态正常

截图：`engineering-workspace.png`

期间修复：`ApiClient.programs()` 未解包后端 `{data:{...}}`，导致登录后
ProjectTree 读取 `managerPrograms.length` 崩溃。
