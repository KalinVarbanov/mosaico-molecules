# SPDX-License-Identifier: Apache-2.0
"""Compose the Molecules store images (1920x1080) and the 64x64 device icon.

Inputs: the 480x480 PPM screens written by shots.c (the app's own renderer).
Font: Inter (components/app_molecules/tools/fonts/Inter.ttf, SIL OFL 1.1).

Usage: python make_assets.py <shots-dir> <out-dir>
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
INTER = ROOT / "components" / "app_molecules" / "tools" / "fonts" / "Inter.ttf"

W, H = 1920, 1080
SCREEN = 480
CORNER_R = 60          # physical panel corner radius (native pixels)
SS = 4                 # supersampling for masks
BG = (14, 15, 17)      # a shade under the app background (0x121315)
TEXT = (236, 235, 231)
DIM = (150, 148, 141)

# app palette (mol_style.h, mol_render.c)
ACCENT = (201, 192, 230)
SAND = (230, 199, 156)
BLUE = (167, 196, 220)
ROSE = (227, 169, 181)
SAGE = (176, 208, 166)
EL = {"H": (238, 236, 230), "C": (142, 144, 150), "N": (147, 169, 230), "O": (229, 149, 142)}


def font(weight, size):
    f = ImageFont.truetype(str(INTER), size)
    f.set_variation_by_axes([min(32, max(14, size)), weight])
    return f


def rounded_mask(w, h, r):
    big = Image.new("L", (w * SS, h * SS), 0)
    ImageDraw.Draw(big).rounded_rectangle((0, 0, w * SS - 1, h * SS - 1), r * SS, fill=255)
    return big.resize((w, h), Image.LANCZOS)


def background(glows=()):
    img = Image.new("RGBA", (W, H), BG + (255,))
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    for box, colour, alpha in glows:
        d.ellipse(box, fill=colour + (alpha,))
    img.alpha_composite(layer.filter(ImageFilter.GaussianBlur(220)))
    return img


def shadow_paste(canvas, img, xy, blur=30, offset=22, alpha=190):
    sh = Image.new("RGBA", (img.width + 4 * blur, img.height + 4 * blur), (0, 0, 0, 0))
    a = img.getchannel("A").point(lambda v: v * alpha // 255)
    sh.paste((0, 0, 0, 255), (2 * blur, 2 * blur), a)
    canvas.alpha_composite(sh.filter(ImageFilter.GaussianBlur(blur)), (xy[0] - 2 * blur, xy[1] - 2 * blur + offset))
    canvas.alpha_composite(img, xy)


def device(screen_img, size):
    """The screen on a dark device face with a thin rim."""
    pad = max(12, size * 26 // SCREEN)
    body = size + 2 * pad
    r_screen = CORNER_R * size // SCREEN
    face = Image.new("RGBA", (body * SS, body * SS), (0, 0, 0, 0))
    ImageDraw.Draw(face).rounded_rectangle((0, 0, body * SS - 1, body * SS - 1), (r_screen + pad) * SS,
                                           fill=(22, 23, 26, 255), outline=(62, 62, 66, 255), width=3 * SS)
    out = face.resize((body, body), Image.LANCZOS)
    scr = screen_img.convert("RGBA").resize((size, size), Image.LANCZOS)
    scr.putalpha(rounded_mask(size, size, r_screen))
    out.alpha_composite(scr, (pad, pad))
    return out


def load(shots, name):
    return Image.open(shots / f"{name}.ppm").convert("RGB")


def headline(img, label, title, sub, label_colour, y=64):
    d = ImageDraw.Draw(img)
    d.text((W // 2, y), label, font=font(700, 26), fill=label_colour, anchor="ma")
    d.text((W // 2, y + 44), title, font=font(800, 66), fill=TEXT, anchor="ma")
    d.text((W // 2, y + 134), sub, font=font(400, 30), fill=DIM, anchor="ma")


def row_of_devices(img, screens, size, y, captions, gap=44):
    dev = [device(s, size) for s in screens]
    total = sum(dv.width for dv in dev) + gap * (len(dev) - 1)
    x = (W - total) // 2
    d = ImageDraw.Draw(img)
    for dv, cap in zip(dev, captions):
        shadow_paste(img, dv, (x, y))
        if cap:
            title, body = cap
            cx = x + dv.width // 2
            d.text((cx, y + dv.height + 34), title, font=font(700, 32), fill=TEXT, anchor="ma")
            if body:
                d.text((cx, y + dv.height + 80), body, font=font(400, 24), fill=DIM, anchor="ma")
        x += dv.width + gap


def chips(d, x, y, items, colours):
    f = font(600, 26)
    for text, col in zip(items, colours):
        w = int(d.textlength(text, font=f)) + 52
        d.rounded_rectangle((x, y, x + w, y + 50), 25, outline=(70, 70, 74), width=2)
        d.ellipse((x + 18, y + 19, x + 30, y + 31), fill=col)
        d.text((x + 38, y + 25), text, font=f, fill=TEXT, anchor="lm")
        x += w + 14


def cover(shots, out):
    img = background([((900, 0, 1900, 1000), ACCENT, 46), ((1250, 500, 2100, 1300), ROSE, 30),
                      ((-300, 600, 600, 1400), BLUE, 26)])
    hero = device(load(shots, "view_serotonin_0"), 700)
    side = device(load(shots, "browse_all"), 400)
    tx = W - hero.width - 120
    ty = (H - hero.height) // 2 - 10
    shadow_paste(img, hero, (tx, ty))
    shadow_paste(img, side, (tx - 210, ty + hero.height - side.height + 60), blur=34, offset=26, alpha=220)
    d = ImageDraw.Draw(img)
    x = 130
    d.text((x, 290), "MOLECULES", font=font(700, 30), fill=ACCENT)
    d.text((x, 340), "Chemistry", font=font(800, 100), fill=TEXT)
    d.text((x, 454), "in your hand.", font=font(800, 100), fill=TEXT)
    for i, line in enumerate(("57 everyday molecules in 3D. Turn them with",
                              "a finger or tilt the board; swipe up for facts.")):
        d.text((x, 610 + i * 46), line, font=font(400, 32), fill=DIM)
    chips(d, x, 740, ("5 views", "3 pages of facts"), (SAND, SAGE))
    img.convert("RGB").save(out / "cover.jpg", quality=92)


def catalog(shots, out):
    img = background([((200, 300, 1700, 1300), SAND, 30)])
    headline(img, "BROWSE", "57 molecules, sorted four ways",
             "Tap the pill to group them by category, origin, size or elements.", SAND)
    row_of_devices(img, [load(shots, n) for n in ("browse_all", "browse_1_0", "browse_2_0", "browse_3_0")], 400, 330,
                   [("Category", "body, food, medicine, mind, home, air"), ("Origin", "body, nature or lab"),
                    ("Size", "by number of atoms"), ("Elements", "which atoms it holds")], gap=24)
    img.convert("RGB").save(out / "02_catalog.png", optimize=True)


def views(shots, out):
    img = background([((100, 300, 1000, 1200), BLUE, 30), ((1000, 300, 1900, 1200), ACCENT, 30)])
    headline(img, "FIVE VIEWS", "See it the way chemists do",
             "Ball and stick, space filling, sticks, skeleton and the 2D formula.", BLUE)
    row_of_devices(img, [load(shots, f"view_caffeine_{v}") for v in range(5)], 320, 400,
                   [("Ball & stick", None), ("Space filling", None), ("Sticks", None), ("Skeleton", None),
                    ("2D formula", None)], gap=20)
    img.convert("RGB").save(out / "03_views.png", optimize=True)


def turn(shots, out):
    img = background([((200, 300, 1700, 1300), ACCENT, 34)])
    headline(img, "DRAG OR TILT", "Look at it from every side",
             "Drag to spin it, tilt the board to turn it, tap an atom to learn what it is.", ACCENT)
    row_of_devices(img, [load(shots, n) for n in ("turn_0", "turn_2", "turn_1", "select_nicotine")], 400, 330,
                   [("Drag", "it keeps spinning"), ("Tilt", "it follows the board"), ("Double tap", "back to the start"),
                    ("Tap an atom", "element and bonds")], gap=24)
    img.convert("RGB").save(out / "04_turn.png", optimize=True)


def facts(shots, out):
    img = background([((200, 300, 1700, 1300), SAGE, 30)])
    headline(img, "SWIPE UP FOR FACTS", "What it does, how it is built, who found it",
             "Three pages for every molecule, swipe sideways between them.", SAGE)
    row_of_devices(img, [load(shots, n) for n in ("page_caffeine_0", "page_caffeine_1", "page_aspirin_2")], 480,
                   300, [("About", "where it is found, three facts"), ("Structure", "formula, mass, groups"),
                         ("History", "discovery and the people")])
    img.convert("RGB").save(out / "05_facts.png", optimize=True)


def sphere(im, cx, cy, r, base):
    """Shaded ball like the app's spheres: light top-left, dark rim."""
    d = ImageDraw.Draw(im)
    steps = int(r)
    for i in range(steps, 0, -1):
        t = i / steps
        k = 1.0 - t
        col = tuple(int(c * (0.55 + 0.6 * k) if k < 0.7 else min(255, c + (255 - c) * (k - 0.7) * 1.2)) for c in base)
        off = (1 - t) * r * 0.35
        rr = r * t
        d.ellipse((cx - off - rr, cy - off - rr, cx - off + rr, cy - off + rr), fill=col + (255,))


def stick(im, a, b, w, col):
    ImageDraw.Draw(im).line((a, b), fill=col + (255,), width=int(w))


def icon(out):
    """64x64: a ring molecule in ball-and-stick, the app's element colours."""
    s = 64 * SS
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, s - 1, s - 1), 14 * SS, fill=(24, 25, 29, 255))
    cx, cy, R = 26 * SS, 35 * SS, 15.0 * SS
    ring = [(cx + R * math.cos(math.radians(90 + 60 * k)), cy - R * math.sin(math.radians(90 + 60 * k)))
            for k in range(6)]
    o = (ring[0][0], ring[0][1] - 13 * SS)                   # O above the top atom
    n = (ring[4][0] + 12 * SS, ring[4][1] + 7 * SS)          # N off the lower right
    bond = (205, 205, 200)
    for k in range(6):
        stick(im, ring[k], ring[(k + 1) % 6], 3.2 * SS, bond)
    stick(im, ring[0], o, 3.2 * SS, bond)
    stick(im, ring[4], n, 3.2 * SS, bond)
    for p in ring:
        sphere(im, p[0], p[1], 6.2 * SS, EL["C"])
    sphere(im, o[0], o[1], 7.4 * SS, EL["O"])
    sphere(im, n[0], n[1], 7.4 * SS, EL["N"])
    im.resize((64, 64), Image.LANCZOS).save(out / "icon_64.png", optimize=True)


def main():
    shots, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    cover(shots, out)
    catalog(shots, out)
    views(shots, out)
    turn(shots, out)
    facts(shots, out)
    icon(out)


if __name__ == "__main__":
    main()
