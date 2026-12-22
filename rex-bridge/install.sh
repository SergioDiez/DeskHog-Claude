#!/usr/bin/env bash
#
# Install (or remove) the DeskHog <-> Rex bridge as a per-user launchd agent.
#
#   ./install.sh             install or update, then start it
#   ./install.sh uninstall   stop it and remove the launchd agent
#
# DESKHOG_HOST overrides the device address (default: deskhog.local).
# Logs: ~/Library/Logs/deskhog-rex-bridge.log

set -euo pipefail

label="com.deskhog.rex-bridge"
plist="$HOME/Library/LaunchAgents/$label.plist"
domain="gui/$(id -u)"

if [ "${1:-install}" = "uninstall" ]; then
  launchctl bootout "$domain/$label" 2>/dev/null || true
  rm -f "$plist"
  echo "Removed $label"
  exit 0
fi

here="$(cd "$(dirname "$0")" && pwd)"
script="$here/deskhog_rex_bridge.py"
python="$(command -v python3)" || { echo "python3 not found" >&2; exit 1; }
rex_bin="$(command -v rex)" || { echo "rex not found on PATH" >&2; exit 1; }
host="${DESKHOG_HOST:-deskhog.local}"
log="$HOME/Library/Logs/deskhog-rex-bridge.log"

xml_escape() { sed -e 's/&/\&amp;/g' -e 's/</\&lt;/g' -e 's/>/\&gt;/g' <<<"$1"; }

mkdir -p "$(dirname "$plist")" "$(dirname "$log")"
cat >"$plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key><string>$label</string>
  <key>ProgramArguments</key>
  <array>
    <string>$(xml_escape "$python")</string>
    <string>$(xml_escape "$script")</string>
  </array>
  <key>EnvironmentVariables</key>
  <dict>
    <key>DESKHOG_HOST</key><string>$(xml_escape "$host")</string>
    <key>REX_BIN</key><string>$(xml_escape "$rex_bin")</string>
    <key>PYTHONUNBUFFERED</key><string>1</string>
  </dict>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>ThrottleInterval</key><integer>10</integer>
  <key>ProcessType</key><string>Background</string>
  <key>StandardOutPath</key><string>$(xml_escape "$log")</string>
  <key>StandardErrorPath</key><string>$(xml_escape "$log")</string>
</dict>
</plist>
EOF

launchctl bootout "$domain/$label" 2>/dev/null || true
launchctl bootstrap "$domain" "$plist"
echo "Installed $label (device: $host). Log: $log"
