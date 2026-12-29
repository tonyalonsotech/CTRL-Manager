#!/usr/bin/env python3
"""src/bpage_font.h: the PRESETS page's letters (Titillium Web Bold, SIL Open Font Licence) as alpha pictures for src/bpage_draw.h.
    gen_bpage_font.py          write it        gen_bpage_font.py --check    exit 1 if out of date"""
import os, sys
from PIL import Image, ImageDraw, ImageFont
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H)
import font_path  # noqa: E402
OUT = os.path.join(H, "..", "src", "bpage_font.h")
CHARS = list(range(32, 127)) + list(range(0xa1, 0x180)) + [0x2013, 0x2014, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2026]
data, gl, fonts = bytearray(), [], []
for px in (15, 18, 30):   # (30: the question about the tile, 1.7.6: no accented letters)
    f = ImageFont.truetype(font_path.font("TitilliumWeb-Bold.ttf"), px)
    fonts.append("{%d, %d, %d}" % (len(gl), round(px * 1.133), round(px * 1.521)))
    for c in CHARS:
        s = chr(c); x0, y0, x1, y1 = f.getbbox(s, anchor="ls"); w, h = max(0, x1 - x0), max(0, y1 - y0)
        gl.append("{%d,%d,%d,%d,%d,%d}" % (len(data), x0, y0, w, h, round(f.getlength(s) * 64)))
        if px == 30 and 0xa1 <= c < 0x180: gl[-1] = "{%d,0,0,0,0,0}" % len(data); continue
        if w and h:
            g = Image.new("L", (w, h)); ImageDraw.Draw(g).text((-x0, -y0), s, font=f, fill=255, anchor="ls"); data += g.tobytes()
rows = [",".join(map(str, data[i:i + 40])) for i in range(0, len(data), 40)]
txt = """/* made by tools/gen_bpage_font.py from Titillium Web Bold (SIL Open Font Licence) */
#define BF_CHARS %d
static const unsigned short BF_CH[BF_CHARS] = {%s};
static const struct { int first, ascent, height; } BF_FONT[3] = {%s};   /* small, bold, big */
static const struct { int at; short x, y, w, h, adv; } BF_GL[] = {%s};   /* adv in 1/64 */
static const unsigned char BF_PX[] = {
%s};
""" % (len(CHARS), ",".join(map(str, CHARS)), ", ".join(fonts), ",".join(gl), ",\n".join(rows))
if "--check" in sys.argv:
    ok = os.path.exists(OUT) and open(OUT).read() == txt
    print("bpage_font.h up to date" if ok else "bpage_font.h: run tools/gen_bpage_font.py"); sys.exit(not ok)
open(OUT, "w").write(txt); print("bpage_font.h: %d bytes of letters" % len(data))
