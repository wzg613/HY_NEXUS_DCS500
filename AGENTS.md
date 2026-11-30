# 协作约定（必须遵守）

## 1. **推送需要人工批准** ⚠（2026-11-01 用户明确要求）

- **不要自动执行 `git push`** ✗。每次推送前必须先征得用户**明确同意**。
- 本地可以正常 `git add` / `git commit`；**推送时机由用户决定**（避免每次改动都触发 CI）。
- 需要推送时：先说明"待推送提交清单 + 影响"，得到同意后再 push。

## 2. 不得伪造验证结果

- 门禁 / 测试 / soak 必须**真跑**，并贴**原始输出**；失败就如实说失败，不得用"应该可以"代替。

## 3. 密钥与口令不进仓库

- 口令、证书、`*.secrets*`、`nexus.env` **一律不进仓库**；
  提交前用 `git status` 与 `git diff --cached` 自查。
- 实验室口令写在设备 `~/nexus-deploy/.secrets-*`（600），不写进代码/文档/聊天。

## 4. 提交信息

- 中文，写清 **问题 / 根因 / 改法 / 验证**；涉及**未部署**的改动必须在信息里标注。

## 5. 改动与验证的对应关系

- 改了 C++ ⇒ 至少 `tools/ci-local.sh cpp-build` + `cpp-test`；
- 改了 Go ⇒ `go test -count=1 ./...`；
- 改了前端 ⇒ `ng build` + Karma（注意要设 `CHROME_BIN`）；
- 改了 soak/门禁脚本 ⇒ `bash -n` + 相关 selftest。

## 6. 部署构建必须注入授权公钥

- 任何交付/部署用的 `nexus-manager` 必须带
  `-ldflags "-X nexusscada/manager/api.licensePublicKeyHex=<公钥hex>"` 构建；
  `deploy/build-release.sh` / `deploy/deploy-manager.sh` / `deploy/deploy-arm.sh`
  已强制，缺公钥直接失败。
- 无公钥产物 = 授权整体旁路（`status=disabled`，点数/功能包不校验），
  **只允许内部开发/演示**，且必须标注"开发版，禁止部署"。
- 构建后用 `go version -m <binary> | grep licensePublicKeyHex` 自查；
  详见 `docs/开发手册.md` §2.6。

## 7. 仓库边界：只在 HY_NEXUS_DCS500 内开发（2026-11-30 用户明确要求）

- **本仓库 `/home/nexus/HY_NEXUS_DCS500` 是 DCS 系统唯一开发仓**，包含控制器、管理器、Web、FBD、RT 内核、镜像与文档。
- `/home/nexus/NexusScada` 是**另一个独立仓库，由其他维护者负责**：
  - 禁止在其中修改、提交、回退、格式化或删除文件；
  - 禁止在其中启动会写数据的演示服务（manager/static 等）；
  - 对其只允许只读查看，用于参考/比对。
- 需要工程站、Web、FBD 等管理器侧能力时，**在本仓库内实现或移植**，不跨仓库改动。
- 所有代码、文档、脚本、提交都只落在本仓库；跨仓引用只读，不写入。
- 违反本条的改动视为越界，必须原样回退。
