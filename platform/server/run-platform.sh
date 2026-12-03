#!/usr/bin/env bash
# 平台服务启动入口：优先加载同目录 .env，避免环境变量在重启后丢失。
set -euo pipefail
cd "$(dirname "$0")"
if [[ -f "${NEXUS_ENV_FILE:-.env}" ]]; then
  set -a
  # shellcheck disable=SC1090
  source "${NEXUS_ENV_FILE:-.env}"
  set +a
fi
exec ./.bin/server
