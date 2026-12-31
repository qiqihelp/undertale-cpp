from PIL import Image, ImageDraw, ImageFont
import sys

def gen(name, path, size, out):
    ft = ImageFont.truetype(path, size)
    asc, desc = ft.getmetrics()
    lineH = asc + desc
    adv = []
    bits = []
    for code in range(32, 127):
        ch = chr(code)
        a = int(round(ft.getlength(ch)))
        if a < 1: a = 1
        img = Image.new("L", (max(a, 1), lineH), 0)
        d = ImageDraw.Draw(img)
        d.text((0, 0), ch, font=ft, fill=255)
        px = img.load()
        rows = []
        for y in range(lineH):
            v = 0
            for x in range(a):
                if px[x, y] >= 90:
                    v |= (1 << x)
            rows.append(v)
        adv.append(a)
        bits.extend(rows)
    with open(out, "a") as f:
        f.write(f"static const uint16_t {name}_adv[95] = {{ {','.join(str(x) for x in adv)} }};\n")
        f.write(f"static const uint32_t {name}_bits[95*{lineH}] = {{\n")
        f.write(','.join(str(x) for x in bits))
        f.write("\n};\n")
        f.write(f"static const FontDef {name} = {{ {lineH}, {asc}, {name}_adv, {name}_bits }};\n\n")
    print(name, "adv range", min(adv), max(adv), "lineH", lineH, "asc", asc)

open("src/font_data.h", "w").write("""// Auto-generated bitmap fonts. Source fonts (SIL OFL 1.1):
// Press Start 2P (c) CodeMan38, VT323 (c) Peter Hull. Rasterized for this project.
#pragma once
#include <cstdint>
struct FontDef { int lineH; int ascent; const uint16_t* adv; const uint32_t* bits; };
""")
gen("FONT_TITLE", "fonts/PressStart2P-Regular.ttf", 8, "src/font_data.h")
gen("FONT_BODY", "fonts/VT323-Regular.ttf", 32, "src/font_data.h")
gen("FONT_SMALL", "fonts/VT323-Regular.ttf", 24, "src/font_data.h")
gen("FONT_PIXEL", "fonts/VT323-Regular.ttf", 40, "src/font_data.h")
