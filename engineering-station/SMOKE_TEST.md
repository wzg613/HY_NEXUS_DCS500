# 安装包冒烟测试清单

## Windows

1. 安装 MSI，启动“Nexus DCS 工程站”；
2. 登录地址填后端（默认 `http://127.0.0.1:8085`），账号 `admin`；
3. 新建项目 → 修改 ST → 编译；
4. 打开/保存 `.nxdproj`（系统文件对话框）；
5. 新增 FBD 块 → 加 AND/ADD → 连线 → 生成 ST；
6. 下载到控制器 → 检查“运行中”；
7. 绑定 `AO0→AO1` → 在线值页观察。

## Linux

```bash
chmod +x "Nexus DCS Engineering_0.1.0_amd64.AppImage"
./"Nexus DCS Engineering_0.1.0_amd64.AppImage"
```

或

```bash
sudo dpkg -i nexus-dcs-engineering_0.1.0_amd64.deb
```

重复 Windows 第 2–7 步。

## 通过标准

- 安装/启动无报错；
- 登录成功；
- 编译、下载、回滚成功；
- 项目文件可保存/打开；
- 在线值刷新正常。
