#!/usr/bin/env python3
"""tools/bake_font.py - server-side CJK glyph atlas baker.

Scans the C++ sources (src/*.cpp) for every non-ASCII character that appears in user-facing
strings, rasterises each one with Noto Sans CJK SC (Bold) at several pixel sizes and writes a
compact bitmap atlas (web/cjk.bin) that the C++ engine blits directly.  The browser never needs
a CJK font: glyphs are pure alpha bitmaps produced here at build time.

Each glyph lives in a padded cell (glyph size + 2*pad on both axes) so bold strokes that reach
past the em box - and the antialiased fringe - are never clipped at the cell border.  The cell
size is stored in the file header (4 sizes + 4 cells) so the engine can blit the padded bitmaps
without hard-coded constants.
"""
import glob
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

SIZES = [16, 20, 24, 32]
PADS = [4, 4, 4, 6]  # cell = size + 2*pad  -> 24, 28, 32, 44
FONT_CANDIDATES = [
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/noto/NotoSansCJK-Bold.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc",
]
FONT_PATH = next((p for p in FONT_CANDIDATES if os.path.exists(p)), FONT_CANDIDATES[0])
FONT_INDEX = 2  # Noto Sans CJK SC inside the TTC


def collect_chars(src_dir):
    chars = set()
    for path in sorted(glob.glob(os.path.join(src_dir, "*.cpp")) + glob.glob(os.path.join(src_dir, "*.h"))):
        with open(path, "r", encoding="utf-8") as f:
            for ch in f.read():
                if ord(ch) > 0x7E:
                    chars.add(ch)
    return sorted(chars)


def render_glyph(font, ch, sz, cell):
    img = Image.new("L", (cell, cell), 0)
    d = ImageDraw.Draw(img)
    d.text((cell / 2.0, cell / 2.0), ch, font=font, fill=255, anchor="mm")
    return img.tobytes()


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "web/cjk.bin"
    src = sys.argv[2] if len(sys.argv) > 2 else "src"
    chars = collect_chars(src)
    if not os.path.exists(FONT_PATH):
        sys.exit("bake_font: no Noto Sans CJK font found (looked in: %s)" % ", ".join(FONT_CANDIDATES))
    fonts = []
    for s in SIZES:
        try:
            fonts.append(ImageFont.truetype(FONT_PATH, s, index=FONT_INDEX))
        except Exception:
            fonts.append(ImageFont.truetype(FONT_PATH, s, index=0))
    cells = [s + 2 * p for s, p in zip(SIZES, PADS)]
    buf = bytearray()
    buf += b"UTCJK2\x00\x00"
    buf += struct.pack("<I", len(chars))
    buf += struct.pack("<4I", *SIZES)
    buf += struct.pack("<4I", *cells)
    for ch in chars:
        cp = ord(ch)
        buf += struct.pack("<I", cp)
        for fi, sz in enumerate(SIZES):
            buf += render_glyph(fonts[fi], ch, sz, cells[fi])
    with open(out, "wb") as f:
        f.write(buf)
    total = 44 + len(chars) * (4 + sum(c * c for c in cells))
    print("bake_font: %d glyphs x %d sizes (cells %s) -> %s (%d bytes)" % (len(chars), len(SIZES), cells, out, total))


if __name__ == "__main__":
    main()
