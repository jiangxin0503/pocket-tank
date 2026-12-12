#!/usr/bin/env python3
"""Extract UI strings from pocket-tank C sources for Chinese localization.

The firmware's font only renders a fixed set of uppercase ASCII glyphs. Strings
that are protocol tokens, register names, or config identifiers must NOT be
translated. This script pulls candidate literals and writes a JSON dictionary
template; translator fills the Chinese side.

Usage:
    python3 i18n/extract.py                 # regenerate zh.json template
    python3 i18n/extract.py --chars         # list unique Han chars needed by current zh.json
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DICT = Path(__file__).resolve().parent / "zh.json"

# Source files containing user-visible UI text.
SRC = [ROOT / "common" / f for f in (
    "render.c", "setup.c", "update.c", "progression.c", "tank.c",
    "backgrounds.c", "shelf.c", "passport.c", "tank_link.c", "jelly.c",
    "render_big.c", "render_wide.c", "sounds.c", "notice.c", "advanced.c",
)]
SRC += [ROOT / "firmware" / "main" / f for f in (
    "main.c", "director.c", "touch_port_ft3168.c", "blackbox.c", "link_dev.c",
)]

# String literals that look like UI text: mostly uppercase words, spaces, light punctuation.
LIT = re.compile(r'"([A-Z][A-Z0-9 ,.:!?/\'-]{2,70})"')

# Tokens that are hardware/protocol identifiers - never translate.
SKIP = re.compile(
    r'^(ALDO\d+|BLDO\d+|GPIO\w*|I2C\w*|SPI\w*|BMI\d+|QMI\d+|AXP\d+|ES\d+|'
    r'CH\d+|BOOT|WIFI|SSID|AP|STA|OTA|NVS|RTC|LED|ADC|DAC|I2S|PWM|USB|'
    r'ABCDEFGHIJKLMN\w*|123\d*|ABC|123)$'
)


def collect():
    out = set()
    for path in SRC:
        if not path.exists():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for m in LIT.finditer(text):
            s = m.group(1)
            if SKIP.match(s):
                continue
            # require at least one space-separated word of 2+ letters
            words = [w for w in re.split(r"\s+", s) if re.search(r"[A-Z]{2,}", w)]
            if not words:
                continue
            out.add(s)
    return sorted(out)


def main():
    strings = collect()
    if "--chars" in sys.argv:
        if not DICT.exists():
            print("no zh.json yet")
            return
        data = json.loads(DICT.read_text(encoding="utf-8"))
        chars = set()
        for v in data.values():
            chars.update(c for c in v if "\u4e00" <= c <= "\u9fff")
        print(f"{len(chars)} unique Han characters")
        print("".join(sorted(chars)))
        return

    existing = {}
    if DICT.exists():
        existing = json.loads(DICT.read_text(encoding="utf-8"))
    merged = {s: existing.get(s, "") for s in strings}
    # keep manual extras that are no longer found but were translated
    for k, v in existing.items():
        if k not in merged and v:
            merged[k] = v
    DICT.write_text(
        json.dumps(merged, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    translated = sum(1 for v in merged.values() if v)
    print(f"wrote {DICT}: {len(merged)} strings ({translated} translated)")


if __name__ == "__main__":
    main()
