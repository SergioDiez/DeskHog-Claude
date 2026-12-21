#!/usr/bin/env bash
#
# Forward a Claude Code lifecycle hook event to the DeskHog over HTTP.
#
# Label resolution (first match wins):
#   1. $DESKHOG_LABEL env var, if set
#   2. The session title that Claude Code shows in the top-right corner of
#      the TUI (auto-generated, updated by /rename). Read out of the
#      transcript JSONL at the path the hook gives us on stdin.
#   3. First 8 chars of session_id (UUID prefix)
#   4. "default"
#
# Other env:
#   DESKHOG_HOST   - hostname or IP (default: "deskhog.local"). Use the IP
#                    printed on the device's serial console if mDNS doesn't
#                    resolve on your network.
#
# Failure modes are deliberately silent: a sleeping or unreachable DeskHog
# must never block a Claude session. We swallow all errors and exit 0.
#
# Dependencies: `jq` (for parsing hook stdin) and `curl`. If `jq` isn't
# installed we no-op silently.

set -u

HOST="${DESKHOG_HOST:-deskhog.local}"
URL="http://${HOST}/api/claude/event"

input="$(cat)"

if ! command -v jq >/dev/null 2>&1; then
  exit 0
fi

hook="$(printf '%s' "$input" | jq -r '.hook_event_name // ""')"
session_id="$(printf '%s' "$input" | jq -r '.session_id // ""')"
tool="$(printf '%s' "$input" | jq -r '.tool_name // ""')"
transcript_path="$(printf '%s' "$input" | jq -r '.transcript_path // ""')"

# Resolve the slot label.
LABEL="${DESKHOG_LABEL:-}"
if [ -z "$LABEL" ] && [ -n "$transcript_path" ] && [ -r "$transcript_path" ]; then
  # The JSONL holds one or more {"type":"summary","summary":"..."} entries.
  # /rename rewrites the latest, so take the last non-empty summary we see.
  LABEL="$(jq -r 'select(.type=="summary") | .summary // empty' "$transcript_path" 2>/dev/null | awk 'NF{last=$0} END{print last}')"
fi
if [ -z "$LABEL" ] && [ -n "$session_id" ]; then
  LABEL="${session_id:0:8}"
fi
LABEL="${LABEL:-default}"

case "$hook" in
  Notification)                            status="alert" ;;
  UserPromptSubmit|PreToolUse|PostToolUse) status="working" ;;
  SessionStart|Stop)                       status="idle" ;;
  SessionEnd)                              status="sleep" ;;
  *)                                       status="idle" ;;
esac

payload="$(jq -nc \
  --arg label "$LABEL" \
  --arg status "$status" \
  --arg hook "$hook" \
  --arg tool "$tool" \
  --arg session_id "$session_id" \
  '{label:$label, status:$status, hook:$hook, tool:$tool, session_id:$session_id}')"

curl -sS -X POST "$URL" \
  -H 'content-type: application/json' \
  -d "$payload" \
  --connect-timeout 3 -m 4 >/dev/null 2>&1 || true

exit 0
