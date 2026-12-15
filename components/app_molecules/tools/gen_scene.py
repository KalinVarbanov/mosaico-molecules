# SPDX-License-Identifier: Apache-2.0
"""Generate ui/main.json and the canvas placeholder for Molecules.

The app draws every pixel itself (mol_ui.c) into one full-screen canvas, so
the scene is a single opaque RGB565 placeholder image bound as "screen".

    python components/app_ptable/tools/gen_scene.py
"""
import json
from pathlib import Path

from PIL import Image

UI = Path(__file__).resolve().parent.parent / "ui"
BG = (18, 19, 21)

scene = {
    "screen": "molecules",
    "w": 480,
    "h": 480,
    "screen_bg": "#121315",
    "font": "fonts/DejaVuSans.ttf",
    "default_font_size": 16,
    "swipe": False,
    "objects": [
        {"type": "image", "parent": -1, "name": "screen", "bind": "screen", "x": 0, "y": 0, "w": 480, "h": 480,
         "image": "screen_placeholder.png", "codec": "lossless"},
    ],
}
UI.mkdir(exist_ok=True)
Image.new("RGB", (480, 480), BG).save(UI / "screen_placeholder.png")
(UI / "main.json").write_text(json.dumps(scene, indent=2) + "\n", encoding="utf-8", newline="\n")
print("wrote ui/main.json and ui/screen_placeholder.png")
