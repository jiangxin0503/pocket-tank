#!/usr/bin/env python3
"""Render a PNG preview of how Chinese text will look on the 448x368 AMOLED
using the exact 12x12 dot font that ships in the firmware. Useful to eyeball
legibility before flashing.

Usage: python3 i18n/preview.py [text ...]
"""
import json
import re
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
W, H = 12, 12
SCALE = 3  # typical button text scale

DEFAULTS = ["返回", "设置", "商店", "我的鱼缸", " updating".strip(), "选择网络", "充电中", "鱼苗"]

FONT_CANDIDATES = [
    "/System/Library/Fonts/PingFang.ttc",
    "/System/Library/Fonts/STHeiti Light.ttc",
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
]


def pick_font(size):
    for path in FONT_CANDIDATES:
        if Path(path).exists():
            try:
                return ImageFont.truetype(path, size)
            except Exception:
                continue
    raise RuntimeError("no CJK font")


def glyph(ch, font):
    img = Image.new("L", (W, H), 0)
    ImageDraw.Draw(img).text((0, -1), ch, font=font, fill=255)
    px = img.load()
    g = []
    for y in range(H):
        bits = 0
        for x in range(W):
            if px[x, y] >= 96:
                bits |= 1 << (W - 1 - x)
        g.append(bits)
    return g


def main():
    texts = sys.argv[1:] or DEFAULTS
    font = pick_font(H)
    scale = SCALE
    cw = (W + 1) * scale
    pad = 16
    line_h = H * scale + pad
    width = 480
    height = pad + len(texts) * line_h + pad
    img = Image.new("RGB", (width, height), (3, 16, 21))
    d = ImageDraw.Draw(img)
    for i, text in enumerate(texts):
        y = pad + i * line_h
        x = pad
        for ch in text:
            if "\u4e00" <= ch <= "\u9fff":
                g = glyph(ch, font)
                for r in range(H):
                    for k in range(W):
                        if g[r] & (1 << (W - 1 - k)):
                            d.rectangle([x + k*scale, y + r*scale, x + k*scale + scale-1, y + r*scale + scale-1], fill=(159, 216, 226))
                x += cw
            else:
                d.text((x, y - 1), ch, font=ImageFont.truetype("/System/Library/Fonts/Menlo.ttc", H*scale//2), fill=(159, 216, 226))
                x += scale * 6
    out = HERE / "preview.png"
    img.save(out)
    print(f"wrote {out} ({width}x{height})")


if __name__ == "__main__":
    main()
