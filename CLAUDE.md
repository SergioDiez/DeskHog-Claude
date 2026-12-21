# CLAUDE.md

Guidance for Claude Code when working in this repo. Keep edits in this file targeted — long-form context lives in [`tech-details.md`](tech-details.md) and [`README.md`](README.md).

## What this is

DeskHog firmware: a palm-sized PostHog insight viewer running on an **Adafruit ESP32-S3 Reverse TFT Feather** (240x135 display, 4MB flash, 2MB PSRAM). C++ on the Arduino framework, built with **PlatformIO**, UI rendered with **LVGL 9.2**.

## Build, flash, monitor

PlatformIO is the only supported toolchain. Switching away from Arduino framework is never an option (per `.cursor/rules/troubleshooting.mdc`).

```bash
pio run                                      # build
pio run -t upload                            # build + flash
pio device monitor                           # serial console (esp32_exception_decoder filter is on)
pio run -t uploadfs                          # erase flash + upload (recovery)
```

If the board won't accept a flash: hold **▼ (D0)**, press **Reset**, release **▼** → device drops into bootloader. If USB itself misbehaves on macOS, the reset incantation is in `troubleshooting.mdc`.

The asset pipeline runs **pre-build** via `extra_scripts` in `platformio.ini`:
- `htmlconvert.py` — inlines everything in `html/` into a single C string (the web portal).
- `ttf2c.py` — converts fonts in `typography/` → `include/fonts/`.
- `png2c.py` — converts `raw-png/<group>/*.png` → `include/sprites/` (LVGL ARGB8888 arrays).

Don't hand-edit anything in `include/fonts/` or `include/sprites/` — regenerated every build.

## The single most important rule: core / task isolation

This is the bug LLMs cause most often on this codebase. Read `tech-details.md` §"Core and task isolation" before touching anything that crosses task boundaries.

**Actual task pinnings (source of truth: [`src/main.cpp`](src/main.cpp) `xTaskCreatePinnedToCore` block):**

| Task            | Core | Priority | Purpose                                |
|-----------------|------|----------|----------------------------------------|
| `wifiTask`      | 0    | 1        | WiFi connection lifecycle              |
| `insightTask`   | 0    | 1        | PostHog HTTP + JSON parsing            |
| `neoPixelTask`  | 0    | 1        | LED control                            |
| `portalTask`    | 1    | 1        | Captive portal request loop            |
| `lv_tick_task`  | 1    | 1        | LVGL heartbeat                         |
| `lvglTask`      | 1    | 2        | LVGL handler + button polling + UI     |

**Rules:**
1. **Never call `lv_*` APIs from a non-LVGL task.** UI mutation only happens on `lvglTask` (Core 1). If Core 0 code needs to update the UI, it publishes an `Event` and the UI subscribes.
2. **Cross-task communication is `EventQueue` only** (see [`include/EventQueue.h`](include/EventQueue.h)). Copy data into the event; don't share pointers to mutable state across cores.
3. **`InputHandler::update()`** is the right hook for game/animation cards that need ~60Hz updates — it runs on the UI task automatically. Do not spawn new tasks for per-frame work.
4. **No blocking calls** (`delay()`, `vTaskDelay()` > a few ms, blocking HTTP) on `lvglTask` — the UI will judder or the watchdog will reboot.

When in doubt invoke the `/task-isolation-check` skill or ask Claude to review the diff for cross-task violations.

## Memory & storage budgets (hard limits)

- **Web portal**: ≤ 100KB inlined (currently ~18KB). All assets must work offline — no CDN links. Larger budget belongs in `tech-details.md`.
- **Sprite storage**: flash is almost full. Optimize PNGs aggressively before adding new ones.
- Use `PSRAM` (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)` or `ARDUINOJSON_ENABLE_PSRAM=1` which is already set) for large allocations; the 320KB internal SRAM is tight.

## Code conventions

- C++ on Arduino framework. **Do not switch frameworks**, do not try to bring in non-Arduino HAL code.
- `camelCase` for variables (per `.cursor/rules/code-generation.mdc`). Class names are `PascalCase`. Member fields use a leading underscore (`_card`) where the existing code does — match the file you're editing.
- **Separation of concerns**: no network code in UI components, no LVGL in network code. The `EventQueue` is the seam.
- **Don't invent pin names.** Pin macros live in `~/.platformio/packages/framework-arduinoespressif32/variants/adafruit_feather_esp32s3_reversetft/pins_arduino.h`. Reference them by symbol.
- **Don't invent library APIs.** Check `context7` (already installed) for LVGL 9.2 / ArduinoJson / ESPAsyncWebServer signatures rather than guessing — LVGL especially churned between 8.x and 9.x.

## Adding a new card

End-to-end recipe lives in `tech-details.md` §"Adding new card types". Summary:
1. Add to `CardType` enum in `src/ui/CardController.h`.
2. Implement the card class under `src/ui/` (LVGL UI, optionally inherit `InputHandler` for per-frame `update()`).
3. Register via `CardDefinition` in `CardController::initializeCardTypes()`.
4. The web portal auto-discovers it — no HTML/JS changes needed.

## Workflow Claude should follow

Per `.cursor/rules/code-generation.mdc` and `troubleshooting.mdc`:
- **Read existing context first.** This codebase has strong invariants (task isolation, memory budgets) that are easy to violate.
- **For non-trivial changes, propose a plan before coding.** Especially for anything touching `main.cpp` task setup, `EventQueue`, or core LVGL plumbing.
- **For bugs, list 3-5 candidate root causes before writing a fix.** Don't shotgun edits.
- Read existing usages in the codebase before adopting a new library API.

## Where to look

- Architecture & components: [`tech-details.md`](tech-details.md)
- User-facing docs: [`README.md`](README.md)
- Cursor-style rules (still authoritative): [`.cursor/rules/`](.cursor/rules/)
- Hardware build: [`getting-started/`](getting-started/), [`3d-printing/`](3d-printing/)
- OTA flow: [`ota-readme.md`](ota-readme.md)
- Card configuration: [`card-config-readme.md`](card-config-readme.md)
- Multi-device flashing: [`MULTI_FLASH_GUIDE.md`](MULTI_FLASH_GUIDE.md)
