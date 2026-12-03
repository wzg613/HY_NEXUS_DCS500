#!/usr/bin/env bash
# 安装工程站 Web UI 到当前用户（无需 root）。
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEST="$HOME/.local/opt/nexus-engineering"
install -d "$DEST"
if [[ ! -f "$ROOT/engineering-station/dist/index.html" ]]; then
  echo "缺少 engineering-station/dist，请先 npm run build" >&2
  exit 1
fi
rm -rf "$DEST/assets" "$DEST/index.html"
cp -r "$ROOT/engineering-station/dist/"* "$DEST/"
cat > "$DEST/run-web.sh" <<'RUN'
#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"
exec python3 -m http.server 5180 --bind 0.0.0.0
RUN
chmod +x "$DEST/run-web.sh"
mkdir -p "$HOME/.config/autostart" "$HOME/.config/systemd/user/default.target.wants"
cat > "$HOME/.config/autostart/nexus-engineering.desktop" <<DESK
[Desktop Entry]
Type=Application
Name=NEXUS DCS Engineering
Comment=Engineering web UI on port 5180
Exec=$DEST/run-web.sh
X-GNOME-Autostart-enabled=true
NoDisplay=true
DESK
cat > "$HOME/.config/systemd/user/nexus-engineering.service" <<UNIT
[Unit]
Description=NEXUS DCS engineering web UI
[Service]
Type=simple
WorkingDirectory=$DEST
ExecStart=$DEST/run-web.sh
Restart=on-failure
[Install]
WantedBy=default.target
UNIT
ln -sfn "$HOME/.config/systemd/user/nexus-engineering.service" "$HOME/.config/systemd/user/default.target.wants/nexus-engineering.service"
echo "installed: $DEST"
