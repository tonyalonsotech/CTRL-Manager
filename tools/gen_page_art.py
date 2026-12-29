#!/usr/bin/env python3
"""art/src/preset_page.png: the PRESETS page with nothing in it, drawn by the plugin's own code (src/bpage_draw.h bp_bare()), so MPC's page and
the live picture over it agree to the pixel (src/live/overlay.cpp background()). Needs gcc. Run it before gen_layout.py when the page changed.
    gen_page_art.py        write it        gen_page_art.py --check    exit 1 if out of date"""
import os, subprocess, sys, tempfile
from PIL import Image
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(R, "art", "src", "preset_page.png")
MAIN = """#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "bpage_geom.h"
#include "live/mgr_live.h"
mgr_live_t *mgr_live_create(void *e) { (void)e; return 0; }
void mgr_live_destroy(mgr_live_t *l) { (void)l; }
int mgr_live_instance(const mgr_live_t *l) { (void)l; return -1; }
int mgr_live_shown(const mgr_live_t *l) { (void)l; return 0; } int mgr_live_open(const mgr_live_t *l) { (void)l; return 0; }
int main(void) { uint32_t *p = calloc(BPG_W * BPG_H, 4); mgr_page_bare(p, BPG_W); fwrite(p, 4, BPG_W * BPG_H, stdout); return BPG_W != 1250 || BPG_H != 600; }
"""
with tempfile.TemporaryDirectory() as t:
    c, x = os.path.join(t, "m.c"), os.path.join(t, "m")
    open(c, "w").write(MAIN)
    subprocess.run(["gcc", "-O1", "-w", "-std=gnu11", "-I" + os.path.join(R, "src"), c, os.path.join(R, "src", "manager.c"), "-o", x, "-lpthread", "-ldl", "-lm"], check=True)
    im = Image.frombytes("RGB", (1250, 600), subprocess.run([x], check=True, stdout=subprocess.PIPE).stdout, "raw", "BGRX")
if "--check" in sys.argv:
    ok = os.path.exists(OUT) and Image.open(OUT).convert("RGB").tobytes() == im.tobytes()
    print("preset_page.png up to date" if ok else "art/src/preset_page.png: run tools/gen_page_art.py"); sys.exit(not ok)
im.save(OUT, optimize=True); print("wrote art/src/preset_page.png")
