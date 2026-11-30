# Nexus DCS 工程站（独立桌面应用）

独立于 NexusScada 的 DCS 工程站，技术栈：

- Tauri 2（桌面壳）
- React 18 + TypeScript
- Monaco Editor（ST 编辑）
- React Flow（FBD 画布，MVP 为只读演示）

## 当前 MVP

- 登录管理器（地址/账号/密码）
- 项目树（控制器/程序块/设备组态/在线诊断）
- 程序块列表、上传 `.nsc`
- ST 编辑 + 编译
- 编译并下载到控制器（编译 → `.nsc` → 上传 → 激活）
- 激活/回滚
- 点位绑定（48 点）
- 在线值/对账轮询
- 消息面板

## 开发运行

```bash
cd engineering-station
npm install
npm run dev          # http://localhost:5180
```

先启动工程站后端（默认 `http://127.0.0.1:8085`），用 `admin` 登录；后端启动见 `server/README.md`。

## 构建

```bash
npm run build        # 前端 dist
```

Tauri 桌面构建需要 Rust 与系统依赖：

```bash
# 需安装 rustup、webkit2gtk-4.1、libayatana-appindicator3 等
npm run tauri dev
npm run tauri build
```

## 目录

```
src/             React 前端
  components/    项目树/编辑器/检查器/底部面板
  services/      API 客户端
  stores/        会话
src-tauri/       Tauri 壳（Rust）
```

## 已知限制（MVP）

- FBD 画布只读演示，完整编辑下一迭代；
- 项目文件 `.nxdproj` 尚未实现；
- token 仅内存保存，桌面版后续接入系统密钥链；
- 未做自动更新。

## Tauri 桌面构建依赖

### Windows

- Node 20+
- Rust stable（rustup）
- WebView2 Runtime（Win10/11 通常自带）
- Visual Studio Build Tools（C++ 桌面开发）

```bash
npm ci
npm run tauri build
```

产物：`src-tauri/target/release/bundle/msi/*.msi`

### Linux（Ubuntu 22.04+）

```bash
sudo apt-get update
sudo apt-get install -y libwebkit2gtk-4.1-dev libappindicator3-dev \
  librsvg2-dev patchelf build-essential
npm ci
npm run tauri build
```

产物：`src-tauri/target/release/bundle/appimage/*.AppImage`、`deb/*.deb`

> 当前开发机缺少 C 工具链与 webkit2gtk，无法在本机产出安装包；
> 已提供 `.github/workflows/engineering-station-build.yml`，在 CI 的
> Ubuntu/Windows runner 上自动构建 MSI/AppImage/deb。

## 原生文件与快捷键

- `打开`/`保存`：Tauri 下使用系统文件对话框；浏览器开发模式回退为上传/下载；
- `Ctrl+Z` / `Ctrl+Y`：项目结构撤销/重做；FBD 画布内同样支持。
