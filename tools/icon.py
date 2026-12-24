#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Draws the app's icons: an own picture, nothing from the game.
#   tools/icon.py
import os
from PIL import Image, ImageDraw

S = 1024  # drawn large, then made small


def picture():
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((16, 16, S - 16, S - 16), 170, fill=(24, 8, 10, 255), outline=(92, 20, 24, 255), width=26)
    red, dark, light = (196, 16, 22, 255), (120, 6, 14, 255), (255, 150, 140, 255)
    # Blood that runs from the top edge.
    d.rounded_rectangle((60, 60, S - 60, 250), 100, fill=red)
    for x, w, y in ((150, 92, 480), (300, 70, 340), (760, 84, 430), (884, 62, 330)):
        d.rounded_rectangle((x - w / 2, 120, x + w / 2, y), w / 2, fill=red)
    # The drop.
    cx, cy, r = 520, 690, 200
    d.polygon([(cx, 300), (cx - r * 0.93, cy - 75), (cx + r * 0.93, cy - 75)], fill=red)
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=red)
    d.arc((cx - r + 26, cy - r + 26, cx + r - 26, cy + r - 26), 10, 100, fill=dark, width=44)
    d.ellipse((cx - 118, cy - 40, cx - 54, cy + 64), fill=light)
    return im


def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "metadata")
    big = picture()
    for size in (16, 32, 64):
        big.resize((size, size), Image.LANCZOS).save(os.path.join(out, f"icon{size}.png"), optimize=True)
    return big


if __name__ == "__main__":
    main()
