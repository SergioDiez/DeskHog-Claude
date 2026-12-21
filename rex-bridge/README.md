# DeskHog ↔ Rex bridge

Shows on the DeskHog which Claude Code session, running in a
Rex pane, needs you. Pressing the center button (●) on the
device focuses that pane on the Mac.

No Claude Code hooks are needed. Claude Code already reports its state to Rex
(`working`, `idle`, `done`, `blocked`), and this bridge reads that state.

## How it works

```
Rex ──(rex CLI, every 1.5 s)──► deskhog_rex_bridge.py ──POST /api/agents/state──► DeskHog
                                        ▲                                            │
                                        └──────── {"jump": "<block id>"} ◄───────────┘
```

- The bridge sends the Claude panes, most urgent first: blocked, then working,
  error, done and idle.
- The **Agentes** card lists up to 4 of them, each with a colored dot:
  - red: waiting for you
  - amber: working
  - green: done
  - grey: idle
- ● jumps to the first row, which is the highlighted one. The device returns
  the jump in its reply to the next post. The bridge then selects the session
  and tab in the Rex app, focuses the pane and brings Rex to the front.
- When a session starts waiting for you, the carousel moves to the Agentes card.
- The LED shows the most urgent state:
  - **blink** red: something is waiting for you
  - **pulse**: something is working
  - **steady**: everything is stopped, or the Mac has not posted for 10 s

Switching tabs needs **Remote Control** turned on in Rex.app (Settings → General). Without it, Rex comes to the front but stays on its current tab.

The bridge only reads state and moves focus. It never types into a pane. It
only follows jump requests for panes it reported itself.

## Install

```sh
./rex-bridge/install.sh              # installs a launchd agent and starts it
DESKHOG_HOST=192.168.1.178 ./rex-bridge/install.sh   # if mDNS doesn't resolve
./rex-bridge/install.sh uninstall    # stops it and removes the agent
```

Then add the **Agentes (Rex)** card in the portal (`http://deskhog.local`).

The log is in `~/Library/Logs/deskhog-rex-bridge.log`. To try the bridge
without installing it, run `python3 rex-bridge/deskhog_rex_bridge.py`.
