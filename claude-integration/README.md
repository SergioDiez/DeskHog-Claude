# DeskHog ↔ Claude Code

This folder contains the laptop-side glue that lets a DeskHog show the live
state of one or more Claude Code sessions. The DeskHog runs an HTTP endpoint
at `POST /api/claude/event`; Claude Code lifecycle hooks `curl` to it.

## First-time build

The `Claude Session` card uses a set of pixel-art sprites stored under
`raw-png/claude_{working,idle,sleep,alert}/`. They are generated once by a
small Python script. From the repo root:

```sh
python3 tools/generate_claude_sprites.py   # produces 4 folders × 6 frames
pio run -t upload                          # build + flash
```

`png2c.py` (run pre-build by PlatformIO) converts the PNGs into LVGL
`lv_img_dsc_t` arrays in `include/sprites/`. The script skips groups that
already have a `frame_01.png`, so hand-drawn replacements aren't clobbered
by future runs — replace files in place and they stick.

If your system Python is missing Pillow, use PlatformIO's bundled venv:

```sh
~/.platformio/penv/bin/pip install Pillow
~/.platformio/penv/bin/python tools/generate_claude_sprites.py
```

(Optional but nice) to make the generator run automatically on every build,
add this line to the `extra_scripts` block in `platformio.ini` just above
the existing `png2c.py` entry:

```
    pre:${PROJECT_DIR}/tools/generate_claude_sprites.py
```

The protect-build-config hook intentionally guards `platformio.ini`, so
that edit has to come from you.

## How it works

| Claude Code hook                         | DeskHog status |
|------------------------------------------|----------------|
| `SessionStart`, `Stop`                   | `idle`         |
| `UserPromptSubmit`, `PreToolUse`, `PostToolUse` | `working` |
| `Notification` (Claude needs you)        | `alert`        |
| `SessionEnd`                             | `sleep`        |
| no events for 5 minutes                  | `sleep` (on-device timeout) |

On `alert` the carousel jumps to that card and the NeoPixel pulses red.

## Setup

1. **Install `jq`.** `brew install jq` on macOS, `apt install jq` on Debian/Ubuntu.

2. **Copy the hook script** to your Claude config:

   ```sh
   mkdir -p ~/.claude/hooks
   cp claude-integration/hooks/deskhog-notify.sh ~/.claude/hooks/
   chmod +x ~/.claude/hooks/deskhog-notify.sh
   ```

3. **Merge the hooks** from `settings.example.json` into your existing
   `~/.claude/settings.json`. If you don't have one yet, copying the
   example as-is is fine — drop the `_comment` field.

4. **Configure a card on the DeskHog.** Open `http://deskhog.local` (or
   the device's IP shown on the serial monitor), add a *Claude Session*
   card, and set its label (e.g. `main`). Save.

5. **Set `DESKHOG_LABEL`** in your shell for that project so events route
   to the right slot:

   ```sh
   export DESKHOG_LABEL=main
   ```

   You can put this in `direnv`/`.envrc` for per-repo labels, or set it
   permanently in `~/.zshrc` if you only use one card.

6. **Try it.** Run `claude` and send a prompt. You should see the mascot
   switch from idle → working as Claude reaches for tools, and the LED
   flash red the next time it asks for permission.

## Manual smoke test

You can drive the device by hand to confirm the firmware path before
installing hooks:

```sh
curl -i -X POST http://deskhog.local/api/claude/event \
  -H 'content-type: application/json' \
  -d '{"label":"main","status":"working","hook":"PreToolUse","tool":"Bash"}'
```

You should get `202 Accepted` and see the card update on the device.

## If mDNS doesn't resolve

Some routers block mDNS forwarding. If `ping deskhog.local` fails, grab
the device's IP from the serial monitor (`pio device monitor` shows it on
boot) and set:

```sh
export DESKHOG_HOST=192.168.1.50    # or whatever the device's IP is
```

## Configurable env vars

| Variable        | Default          | Purpose                                |
|-----------------|------------------|----------------------------------------|
| `DESKHOG_LABEL` | `default`        | Card slot the events route to          |
| `DESKHOG_HOST`  | `deskhog.local`  | Hostname or IP of your DeskHog         |

## Failure mode

The hook script always exits `0` and never blocks on the HTTP call beyond
2 seconds (`curl -m 2`). A sleeping or unreachable DeskHog won't break
your Claude session — events just stop showing up until the device is
back.
