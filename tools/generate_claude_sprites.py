#!/usr/bin/env python3
"""
Generate placeholder pixel-art sprites for the Claude Session card.

Emits 48x48 PNGs grouped into four folders under raw-png/:
  - raw-png/claude_working/  (6 frames, typing animation)
  - raw-png/claude_idle/     (6 frames, breathing)
  - raw-png/claude_sleep/    (6 frames, sleeping with floating 'z')
  - raw-png/claude_alert/    (6 frames, alert flashing)

The existing png2c.py (run pre-build by PlatformIO) picks each subdir up
automatically and exposes `<subdir>_sprites[]` plus `<subdir>_sprites_count`
in include/sprites/sprites.h, which the firmware references.

Run on PlatformIO's Python so Pillow is available:

  ~/.platformio/penv/bin/python tools/generate_claude_sprites.py

Or, if Pillow is on your system python:

  python3 tools/generate_claude_sprites.py

Re-running overwrites the existing frames in place. Hand-drawn replacements
just need to drop into the same folders with the same filenames.
"""

from __future__ import annotations

import math
import os
import sys

try:
    from PIL import Image, ImageDraw
except ImportError:
    print(
        "Pillow not available. Install it with:\n"
        "  ~/.platformio/penv/bin/pip install Pillow\n"
        "or run this script under a Python interpreter that has Pillow."
    )
    sys.exit(1)


SIZE = 48                # sprite dimensions (square)
FRAMES_PER_STATE = 6

# Color palette tuned to match the rest of the firmware's vibe:
# muted background, cream skin, navy hair, ember accents.
BG          = (0, 0, 0, 0)              # transparent background
SKIN        = (255, 220, 178, 255)
SKIN_SHADOW = (220, 178, 130, 255)
HAIR        = (40, 40, 80, 255)
EYE         = (24, 24, 32, 255)
MOUTH       = (160, 60, 60, 255)
SHIRT       = (210, 110, 60, 255)        # Claude-ember orange
SHIRT_DARK  = (160, 70, 30, 255)
KEYBOARD    = (90, 90, 110, 255)
KEYBOARD_HI = (140, 140, 170, 255)
ZZZ         = (220, 220, 240, 255)
ALERT       = (255, 60, 60, 255)
ALERT_GLOW  = (255, 200, 80, 255)


def new_canvas() -> Image.Image:
    return Image.new("RGBA", (SIZE, SIZE), BG)


def draw_base_character(img: Image.Image, eye_open: bool = True, mouth_open: bool = False, blush: bool = False) -> None:
    """Common head/body. Frame-specific extras layered on top."""
    d = ImageDraw.Draw(img)

    # Body / shirt (rounded rectangle approximated with rect + circles)
    d.rectangle((14, 30, 34, 46), fill=SHIRT)
    d.rectangle((14, 44, 34, 46), fill=SHIRT_DARK)
    d.rectangle((12, 32, 14, 42), fill=SHIRT)
    d.rectangle((34, 32, 36, 42), fill=SHIRT)

    # Head
    d.ellipse((12, 8, 36, 32), fill=SKIN, outline=SKIN_SHADOW)
    # Hair on top
    d.pieslice((12, 6, 36, 24), start=180, end=360, fill=HAIR)
    # Side hair tufts
    d.rectangle((12, 14, 14, 22), fill=HAIR)
    d.rectangle((34, 14, 36, 22), fill=HAIR)

    # Eyes
    if eye_open:
        d.rectangle((18, 18, 20, 20), fill=EYE)
        d.rectangle((28, 18, 30, 20), fill=EYE)
    else:
        d.rectangle((18, 19, 20, 20), fill=EYE)
        d.rectangle((28, 19, 30, 20), fill=EYE)

    # Mouth
    if mouth_open:
        d.rectangle((22, 25, 26, 28), fill=MOUTH)
    else:
        d.rectangle((22, 26, 26, 27), fill=MOUTH)

    # Blush
    if blush:
        d.rectangle((16, 23, 18, 24), fill=(255, 150, 150, 200))
        d.rectangle((30, 23, 32, 24), fill=(255, 150, 150, 200))


def render_working(frame: int) -> Image.Image:
    """Typing animation: arms alternate, mouth slightly open while concentrating."""
    img = new_canvas()
    draw_base_character(img, eye_open=True, mouth_open=(frame % 2 == 0))
    d = ImageDraw.Draw(img)

    # Keyboard
    d.rectangle((8, 40, 40, 46), fill=KEYBOARD)
    for kx in range(10, 40, 4):
        d.rectangle((kx, 41, kx + 2, 43), fill=KEYBOARD_HI)

    # Arms: oscillate between left-down/right-up and vice versa across frames
    phase = frame % FRAMES_PER_STATE
    left_y_off = 0 if phase in (0, 2, 4) else -2
    right_y_off = -2 if phase in (0, 2, 4) else 0
    # Left arm
    d.line((14, 34, 14, 40 + left_y_off), fill=SHIRT_DARK, width=2)
    d.rectangle((13, 39 + left_y_off, 15, 41 + left_y_off), fill=SKIN)
    # Right arm
    d.line((34, 34, 34, 40 + right_y_off), fill=SHIRT_DARK, width=2)
    d.rectangle((33, 39 + right_y_off, 35, 41 + right_y_off), fill=SKIN)

    # Subtle "thinking" sparkle near head every other frame
    if phase in (1, 3, 5):
        d.point((38, 10), fill=ALERT_GLOW)
        d.point((39, 11), fill=ALERT_GLOW)
    return img


def render_idle(frame: int) -> Image.Image:
    """Idle: subtle vertical bob + slow blink at one frame."""
    img = new_canvas()
    phase = frame % FRAMES_PER_STATE
    # Vertical bob: shift drawing up/down by a pixel
    bob = math.sin(phase / FRAMES_PER_STATE * 2 * math.pi)
    bob_px = 1 if bob > 0.5 else (-1 if bob < -0.5 else 0)
    layer = new_canvas()
    eye_open = phase != 3  # blink mid-cycle
    draw_base_character(layer, eye_open=eye_open, mouth_open=False, blush=True)
    img.paste(layer, (0, bob_px), layer)
    return img


def render_sleep(frame: int) -> Image.Image:
    """Sleep: closed eyes, slow drifting 'z' letters."""
    img = new_canvas()
    draw_base_character(img, eye_open=False, mouth_open=False)
    d = ImageDraw.Draw(img)
    phase = frame % FRAMES_PER_STATE

    # Floating zzz to the upper right; offset slowly per frame
    z_y = 4 - (phase % 3)
    z_x = 36 + (phase % 2)
    # Big Z (5x5 stylized)
    d.rectangle((z_x, z_y, z_x + 4, z_y + 1), fill=ZZZ)
    d.rectangle((z_x, z_y + 4, z_x + 4, z_y + 5), fill=ZZZ)
    d.line((z_x + 4, z_y, z_x, z_y + 4), fill=ZZZ)

    # Tiny z below
    if phase >= 3:
        d.rectangle((42, z_y + 8, 44, z_y + 9), fill=ZZZ)
        d.rectangle((42, z_y + 11, 44, z_y + 12), fill=ZZZ)
        d.line((44, z_y + 8, 42, z_y + 11), fill=ZZZ)
    return img


def render_alert(frame: int) -> Image.Image:
    """Alert: red exclamation, wide eyes, slight shake."""
    img = new_canvas()
    phase = frame % FRAMES_PER_STATE
    shake_x = (-1 if phase % 2 == 0 else 1)
    layer = new_canvas()
    draw_base_character(layer, eye_open=True, mouth_open=True)
    img.paste(layer, (shake_x, 0), layer)

    d = ImageDraw.Draw(img)
    # Exclamation mark above head
    flash = phase % 2 == 0
    color = ALERT if flash else ALERT_GLOW
    d.rectangle((23, 0, 25, 5), fill=color)
    d.rectangle((23, 7, 25, 9), fill=color)

    # Halo flash around head every other frame
    if flash:
        d.rectangle((10, 14, 12, 22), fill=ALERT_GLOW)
        d.rectangle((36, 14, 38, 22), fill=ALERT_GLOW)
    return img


RENDERERS = {
    "claude_working": render_working,
    "claude_idle": render_idle,
    "claude_sleep": render_sleep,
    "claude_alert": render_alert,
}


def main() -> int:
    # Resolve repo root from this file's own location so the script works
    # both standalone and as a PlatformIO pre-build hook (where cwd may differ).
    repo_root = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir))
    raw_png_root = os.path.join(repo_root, "raw-png")

    for group, renderer in RENDERERS.items():
        group_dir = os.path.join(raw_png_root, group)
        os.makedirs(group_dir, exist_ok=True)
        first_frame = os.path.join(group_dir, "frame_01.png")
        # Skip if the user (or a previous run) already populated this group.
        # This protects hand-drawn replacements from being clobbered on rebuilds.
        if os.path.exists(first_frame):
            print(f"  {group}: frames already present, skipping")
            continue
        for i in range(FRAMES_PER_STATE):
            out_path = os.path.join(group_dir, f"frame_{i + 1:02d}.png")
            img = renderer(i)
            img.save(out_path, "PNG")
        print(f"  {group}: generated {FRAMES_PER_STATE} placeholder frames")

    return 0


# Support running as either a standalone script (python3 tools/generate_claude_sprites.py)
# or a PlatformIO pre-build script (extra_scripts in platformio.ini).
try:
    Import("env")  # noqa: F821 -- provided by PlatformIO when run as extra_scripts
    main()
except NameError:
    if __name__ == "__main__":
        sys.exit(main())
