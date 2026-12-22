#!/usr/bin/env python3
"""Bridge between Rex and a DeskHog: which Claude Code session needs you.

Every INTERVAL seconds this script:
  1. Asks Rex for the program status of every terminal pane. Claude Code
     reports its own state there (working / idle / blocked ...), so no Claude
     hooks are needed.
  2. POSTs the Claude panes, most urgent first, to the DeskHog
     (POST http://$DESKHOG_HOST/api/agents/state).
  3. If the device answers with {"jump": "<block id>"} (the user pressed the
     center button on the Agentes card), focuses that pane in Rex and brings
     the Rex app to the front.

It only reads state and moves focus: it never types into a pane. A sleeping
or unreachable DeskHog is expected; the script backs off and keeps trying.

Environment:
  DESKHOG_HOST      device host name or IP (default: deskhog.local)
  DESKHOG_INTERVAL  seconds between posts (default: 1.5)
  REX_BIN           path to the rex CLI (default: rex on PATH)
"""

import json
import os
import re
import shutil
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request

HOST = os.environ.get("DESKHOG_HOST", "deskhog.local")
INTERVAL = float(os.environ.get("DESKHOG_INTERVAL", "1.5"))
REX = os.environ.get("REX_BIN") or shutil.which("rex") or "rex"

MAX_AGENTS = 6          # the card shows 4 rows; a few spare for the counts
MAX_TITLE = 48          # the device truncates further with "..."
BACKOFF_MAX = 15.0      # seconds between attempts while the device is away
BLOCK_ID = re.compile(r"^block:[0-9a-f-]{36}$")

# Most urgent first. Unknown states sort with idle, as Rex's docs advise.
STATE_ORDER = {"blocked": 0, "working": 1, "error": 2, "done": 3, "idle": 4}


def log(msg):
    print(time.strftime("%H:%M:%S"), msg, file=sys.stderr, flush=True)


def rex(*args, timeout=5):
    """Run a rex command and return its parsed JSON output, or None."""
    try:
        out = subprocess.run(
            [REX, *args], capture_output=True, text=True, timeout=timeout, check=True
        ).stdout
        return json.loads(out) if out.strip() else {}
    except (subprocess.SubprocessError, OSError, json.JSONDecodeError):
        return None


def device_safe_text(text):
    """Keep what the device fonts can draw (Basic Latin + Latin-1)."""
    kept = "".join(c for c in text if " " <= c <= "~" or "\u00a0" <= c <= "\u00ff")
    kept = " ".join(kept.split())
    if len(kept) > MAX_TITLE:
        kept = kept[: MAX_TITLE - 3].rstrip() + "..."
    return kept


def claude_record(block_id):
    """Return Claude Code's status record in this pane, or None."""
    status = rex("block", "call", "-b", block_id, "program_status")
    if not status:
        return None
    for record in status.get("records", []):
        if record.get("effective_app") == "claude-code":
            return record
    return None


def collect_agents():
    """Return (agents for the device, set of known block ids) or (None, None)."""
    listing = rex("block", "ls", "--json")
    if listing is None:
        return None, None
    agents = []
    for block in listing.get("blocks", []):
        block_id = block.get("block_id", "")
        if not block.get("flavor", "").startswith("com.superlogical.terminal"):
            continue
        record = claude_record(block_id)
        if record is None:
            continue
        title_info = rex("block", "call", "-b", block_id, "title") or {}
        title = device_safe_text(title_info.get("title") or record.get("title") or "")
        state = record.get("state", "idle")
        agents.append({
            "id": block_id,
            "title": title or "Claude",
            "state": state if state in STATE_ORDER else "idle",
        })
    # Block ids are time-ordered UUIDs, so ties keep a stable creation order.
    agents.sort(key=lambda a: (STATE_ORDER[a["state"]], a["id"]))
    return agents[:MAX_AGENTS], {a["id"] for a in agents}


def resolve_host():
    """Resolve the device once (mDNS lookups are slow), fall back to the name."""
    try:
        return socket.gethostbyname(HOST)
    except OSError:
        return HOST


def post_state(address, agents):
    body = json.dumps({"agents": agents}, ensure_ascii=False).encode("utf-8")
    request = urllib.request.Request(
        f"http://{address}/api/agents/state",
        data=body,
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=3) as response:
        return json.loads(response.read() or b"{}")


def session_and_window(block_id):
    """Find the session and window that hold a block."""
    sessions = rex("ls", "--json") or {}
    for session in sessions.get("sessions", []):
        session_id = session.get("session_id")
        view = rex("session", "inspect", session_id, "--json") or {}
        for window in view.get("windows", []):
            for layer in window.get("layers", []):
                for block in layer.get("blocks", []):
                    if block.get("block_id") == block_id:
                        return session_id, window.get("window_id")
    return None, None


def jump_to(block_id):
    session_id, window_id = session_and_window(block_id)
    if not session_id:
        log(f"jump: {block_id} is no longer in any session")
        return
    # Show that session and tab in every Rex app window, then focus the pane.
    # Needs Remote Control on in Rex.app (Settings > General); without it the
    # app ignores the request and keeps showing its current tab.
    clients = rex("client", "ls", "--json") or {}
    for client in clients.get("clients", []):
        if client.get("info", {}).get("kind") != "app":
            continue
        result = subprocess.run(
            [REX, "-C", client["client_id"], "do", "session.select",
             f"session_id={session_id}", f"window_id={window_id}"],
            capture_output=True, text=True, timeout=5, check=False)
        if result.returncode != 0:
            log(f"jump: Rex app refused to switch tab: {result.stderr.strip()}")
    # Focusing a pane doesn't switch tabs on its own: select its tab first.
    rex("focus", window_id, "-s", session_id)
    rex("focus", block_id, "-s", session_id)
    subprocess.run(["open", "-b", "com.superlogical.rex"], check=False)
    log(f"jump: focused {block_id}")


def main():
    log(f"bridge started: device {HOST}, every {INTERVAL}s, rex at {REX}")
    address = resolve_host()
    delay = INTERVAL
    device_up = None
    while True:
        started = time.monotonic()
        agents, known = collect_agents()
        if agents is not None:
            try:
                reply = post_state(address, agents)
                if device_up is not True:
                    log(f"device reachable at {address}")
                device_up = True
                delay = INTERVAL
                jump = reply.get("jump")
                if jump and BLOCK_ID.match(jump) and jump in known:
                    jump_to(jump)
            except (urllib.error.URLError, OSError, ValueError) as error:
                if device_up is not False:
                    log(f"device unreachable ({error}); retrying quietly")
                device_up = False
                delay = min(BACKOFF_MAX, delay * 2)
                address = resolve_host()  # it may have a new IP after a reboot
        time.sleep(max(0.2, delay - (time.monotonic() - started)))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
