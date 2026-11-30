# Nexus DCS 500

Nexus DCS 独立代码仓，只保留两部分：

| 目录 | 内容 |
|---|---|
| `runtime/` | 运行内核（控制器）：`src/ctrl` + 独立 CMake + 单元测试 |
| `engineering-station/` | 工程站：Tauri 2 + React + TypeScript + 轻量 Go 后端 |
| `deploy/arm/` | 控制器设备部署单元（systemd） |
| `docs/dcs/` | DCS 设计与实施文档 |

## 运行内核

```bash
cmake -S runtime -B build/runtime -DCMAKE_BUILD_TYPE=Release
cmake --build build/runtime -j
ctest --test-dir build/runtime --output-on-failure
```

产物：`build/runtime/ctrl/nexus-ctrl-prog`、`nexus-stc`、`nexus-ctrl-node` 等。

## 工程站

```bash
cd engineering-station
npm install
npm run dev      # 5180
```

后端：

```bash
cd engineering-station/server
go build -o bin/eng-server .
NEXUS_STC=../../build/runtime/ctrl/nexus-stc ./bin/eng-server
```

详见 `engineering-station/README.md` 与 `engineering-station/server/README.md`。

## 边界

- 本仓不再包含 NexusScada 的管理面、驱动、采集、Web、部署与文档；
- 运行内核不依赖管理面；工程站只经 HTTP/Modbus 访问控制器。
