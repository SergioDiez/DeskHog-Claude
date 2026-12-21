#!/usr/bin/env bash
# DeskHog: block accidental Edit/Write on flash partition / build config files.
#
# Triggered as a PreToolUse hook for Edit/Write/NotebookEdit. Reads the hook
# input JSON from stdin, extracts tool_input.file_path, exits 2 (blocking) if
# the basename is one of the protected files. Exit 0 otherwise.
#
# Files protected here can brick the device or scramble OTA partition layout.
# README.md "Troubleshooting" section explains the recovery flow when this
# does go wrong (Erase Flash + Upload), but it's better to avoid it entirely.

set -euo pipefail

protected=$(python3 -c '
import json, sys, os
try:
    data = json.load(sys.stdin)
except Exception:
    sys.exit(0)
path = data.get("tool_input", {}).get("file_path", "")
name = os.path.basename(path)
guarded = {"platformio.ini", "partitions.csv", "sdkconfig.defaults"}
print(name if name in guarded else "")
')

if [ -n "$protected" ]; then
    cat >&2 <<EOF
BLOCKED: '$protected' controls flash partition layout or core build settings.
Editing this file can leave the DeskHog unable to boot to the correct partition
and forces an 'Erase Flash and Upload' recovery (see README.md).

If the user has reviewed and approved the change, ask them to confirm explicitly
before retrying — do not bypass this hook silently.
EOF
    exit 2
fi

exit 0
