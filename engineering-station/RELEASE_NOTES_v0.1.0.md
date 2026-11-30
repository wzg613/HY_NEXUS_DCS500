# Nexus DCS 工程站 v0.1.0

独立于 NexusScada 的 DCS 桌面工程站（Tauri + React + 轻量 Go 后端）。

## 功能

- 登录工程站后端（默认 `http://127.0.0.1:8085`）
- 项目文件 `.nxdproj`：新建 / 打开 / 保存 / 本地自动保存
- 程序块管理：新增 ST/FBD、重命名、删除、多页签
- ST 编辑（Monaco）：编译、错误行定位
- FBD 编辑：块面板、变量节点、连线、参数、生成 ST、编译下载
- 编译并下载到控制器（编译 → `.nsc` → 上传 → 激活）
- 激活 / 回滚
- 点位绑定（48 点）
- 在线值 / 对账、DI/DO/AI/AO 监视
- 撤销/重做（项目结构与 FBD 画布，Ctrl+Z / Ctrl+Y）

## 安装

- Windows：`Nexus DCS Engineering_0.1.0_x64_en-US.msi`
- Linux：`.AppImage` 或 `.deb`

> 首次运行需可访问工程站后端；控制器通过后端访问。

## 已知限制

- FBD 每块只支持一个主输出；
- 项目文件保存为单文件 JSON；
- 安装包未做代码签名；
- 未接入自动更新。

## 验证

- `tsc -b` / `vite build` 通过
- `vitest` 7 用例通过
- GitHub Actions `dcs-ci` 通过
- Tauri 构建（Ubuntu/Windows）通过

## 版本

`eng-v0.1.0`
