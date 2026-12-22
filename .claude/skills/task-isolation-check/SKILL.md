---
name: task-isolation-check
description: Verify Core 0 / Core 1 FreeRTOS task isolation rules on DeskHog firmware. Use BEFORE finalizing any edit under src/ui/, src/hardware/, src/posthog/, src/EventQueue.cpp, src/main.cpp, or any code that crosses task boundaries (e.g., a Core 0 callback that needs to update UI, a UI handler that needs to talk to PostHog/WiFi). Also invoke when reviewing a diff that touches LVGL APIs (lv_*), FreeRTOS primitives (xTask*, xQueue*, xSemaphore*), or shared state accessed from multiple tasks. This rule is THE most violated invariant on this codebase — board crashes (LoadProhibited, StoreProhibited, Guru Meditation) usually trace back here.
---

# Task isolation check (DeskHog firmware)

## Why this exists

DeskHog runs on an ESP32-S3 with two cores and ~6 FreeRTOS tasks. LVGL is **not thread-safe** by default. WiFi/HTTP **blocks**. The `lvglTask` must never block. If any of these rules are broken, the symptoms are not compile errors — they're random runtime crashes (`Guru Meditation Error`, `LoadProhibited`, watchdog reboots), often only on the device, often only after minutes of runtime.

This is **rigid discipline**, not a flexible pattern. Don't adapt it away.

## Canonical task layout

Source of truth: the `xTaskCreatePinnedToCore` block in `src/main.cpp`.

| Task            | Core | Priority | What it does                              |
|-----------------|------|----------|-------------------------------------------|
| `wifiTask`      | 0    | 1        | WiFi lifecycle (`src/hardware/WifiInterface`) |
| `insightTask`   | 0    | 1        | PostHog HTTP + parsing (`src/posthog/`)   |
| `neoPixelTask`  | 0    | 1        | LED animation (`NeoPixelController`)      |
| `portalTask`    | 1    | 1        | Captive portal request handling           |
| `lv_tick_task`  | 1    | 1        | `lv_tick_inc` heartbeat                   |
| `lvglTask`      | 1    | 2        | LVGL handler + button polling + UI updates |

Plus the **internal AsyncTCP task** (created by the AsyncTCP library) which services HTTP callbacks — treat any `AsyncWebServer` handler body as Core 0 context, not UI context.

## The rules

### R1. LVGL APIs only from `lvglTask`

Any `lv_*` function call (creating widgets, setting text, animating, deleting) MUST run on `lvglTask` (Core 1). This includes:
- `lv_obj_create`, `lv_label_set_text`, `lv_obj_set_style_*`, `lv_anim_*`, `lv_img_set_src`, `lv_obj_del`, etc.
- Reading widget properties (`lv_obj_get_*`) is also not safe from other tasks.

**The escape hatch:** if you absolutely must mutate UI from another task, wrap in `lv_lock()` / `lv_unlock()` (LVGL 9 thread-safety primitives) — but the codebase strongly prefers **publishing an `Event` to `EventQueue` and letting a UI-side subscriber handle it**.

### R2. Cross-task data crosses through `EventQueue`

When Core 0 code (WiFi, PostHog, captive portal handler) needs to inform the UI:
- Construct an `Event` (see `include/EventQueue.h`).
- Copy the data into the event (use `String`, `std::shared_ptr<InsightParser>`, etc — value or shared ownership, not raw pointer to task-local state).
- `eventQueue.publishEvent(...)`.
- The UI side has a `subscribe(...)` callback that runs in the UI task.

Do **not** pass a `lv_obj_t*` across tasks. Do **not** mutate a member field on a UI object from a Core 0 callback "because you have the pointer."

### R3. `lvglTask` never blocks

On the UI task, never:
- Call `delay(n)` for any non-trivial `n`. Use LVGL animations or `InputHandler::update()` for time-based work.
- Make synchronous HTTP requests, DNS lookups, or file I/O > a few ms.
- Hold a mutex that Core 0 might hold for a long time.
- Loop on a condition that can only change after a Core 0 task runs (potential deadlock).

If a UI handler needs data from PostHog/WiFi, fire off the request asynchronously and listen for the result event.

### R4. Game/animation cards use `InputHandler::update()`

If a card needs per-frame work (~60Hz), inherit `InputHandler` and override `update()`. Do **not** create a new task for it. `update()` is invoked from `lvglTask`, so it's already on the right core and respects R1. See `FlappyHogCard` and the pattern in `tech-details.md`.

### R5. Don't spawn ad-hoc tasks

If you find yourself reaching for `xTaskCreate`, stop. Adding a new task means picking a core, picking a priority, deciding what queues it talks to, and managing its lifecycle. Almost every legitimate need is covered by:
- An event published to `EventQueue`.
- An `InputHandler::update()` tick.
- A FreeRTOS timer (callback context, still subject to R1/R3).

Adding a new task is a `main.cpp` change and warrants a plan first.

## Pre-edit checklist

Before claiming an edit is correct, walk through this list for the changed code:

- [ ] Identified which task(s) the new/changed code runs on (look up the call site — is it an `AsyncWebServer` lambda? an `EventQueue` subscriber? a UI button handler? a FreeRTOS task entry point?).
- [ ] Every `lv_*` call is on `lvglTask` (or guarded by `lv_lock`/`lv_unlock`).
- [ ] Cross-task data hops via `EventQueue::publishEvent`, not a raw pointer.
- [ ] No blocking calls (HTTP, long `delay`, file I/O > a few ms) on `lvglTask`.
- [ ] Per-frame work uses `InputHandler::update()`, not a new task.
- [ ] No new `xTaskCreate*` introduced (or if there is, the change is intentional and the user agreed).
- [ ] Shared state read/written from multiple tasks uses a FreeRTOS primitive (`SemaphoreHandle_t`, `QueueHandle_t`, atomic) — or, better, doesn't exist (copy via event).
- [ ] PSRAM used for any allocation > a few KB (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)` or `ARDUINOJSON_ENABLE_PSRAM` JSON).

## Red flags grep checklist

When reviewing a diff, run these searches (or eyeball for the patterns):

```bash
# LVGL calls in non-UI files
git diff --name-only | grep -E '(WifiInterface|PostHogClient|InsightParser|NeoPixelController|CaptivePortal|OtaManager)' | xargs grep -nE '\blv_[a-z_]+\('

# Raw widget pointers stored where Core 0 might touch them
git diff -U0 | grep -E '^\+.*lv_obj_t\s*\*'

# Blocking calls on the UI task
git diff -U0 | grep -E '^\+.*\b(delay|vTaskDelay|HTTPClient|client\.get|client\.post)\(' \
  -- src/ui/

# New task creation (always pause and confirm)
git diff -U0 | grep -E '^\+.*xTaskCreate'

# Bypasses of EventQueue (function calls from Core 0 files into UI classes)
git diff -U0 -- 'src/hardware/*' 'src/posthog/*' | grep -E '^\+.*CardController::|CardNavigationStack::|InsightCard::|FriendCard::'
```

Any hit is a "stop and explain" moment — not necessarily a bug, but always something to justify.

## What "passing" looks like

- The edit either (a) stays entirely within one task's context, or (b) crosses task boundaries only through `EventQueue` / `lv_lock` / a FreeRTOS queue.
- No new tasks introduced.
- No `lv_*` outside `lvglTask` context.
- UI task remains non-blocking.
- The pre-edit checklist above is fully checked, with a one-line justification noted for any item that needed thought.

If the diff is large or touches `main.cpp` task setup, summarize the task-isolation impact to the user in 2-3 sentences before they merge.
