/* bdraw.h: drawing into 0x00RRGGBB pixels: filled and rounded boxes, discs, letters (bpage_font.h), buttons, in MANAGER's colours. The PRESETS
 * page (bpage_draw.h) and the tile's CREATE page (../tile/src/create.h) use it. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include "bpage_font.h"

typedef struct { uint32_t *px; int stride, x0, y0, x1, y1; } bcv_t;   /* px: the area's top left; the part to draw: x0 <= x < x1 */
static const uint32_t BC_BG = 0x060c1c, BC_PANEL = 0x0a1730, BC_HEAD = 0x3a2060, BC_EDGE = 0x43306e, BC_TEXT = 0xffffff, BC_DIM = 0x8d93ad,
                      BC_LIT = 0xb44be1, BC_ERR = 0xff8f8f;
enum { BF_SMALL, BF_BOLD, BF_BIG };

static uint32_t bmix(uint32_t o, uint32_t c, int a) {   /* a 0..255 */
    uint32_t u = (uint32_t)(a + (a >> 7)), rb = ((c & 0xff00ff) * u + (o & 0xff00ff) * (256 - u)) >> 8 & 0xff00ff,
             g = ((c & 0xff00) * u + (o & 0xff00) * (256 - u)) >> 8 & 0xff00;
    return rb | g;
}
static bcv_t bclip(const bcv_t *c, int x, int y, int w, int h) {
    bcv_t r = *c;
    if (x > r.x0) r.x0 = x;
    if (y > r.y0) r.y0 = y;
    if (x + w < r.x1) r.x1 = x + w;
    if (y + h < r.y1) r.y1 = y + h;
    return r;
}
static void bdot(const bcv_t *c, int x, int y, uint32_t col, int a) {
    if (a > 0 && x >= c->x0 && x < c->x1 && y >= c->y0 && y < c->y1) { uint32_t *d = &c->px[(long)y * c->stride + x]; *d = a >= 255 ? col : bmix(*d, col, a); }
}
static void bfill(const bcv_t *c, int x, int y, int w, int h, uint32_t col, int a) {
    bcv_t r = bclip(c, x, y, w, h);
    for (int j = r.y0; j < r.y1; j++) {
        uint32_t *d = &c->px[(long)j * c->stride];
        if (a >= 255) for (int i = r.x0; i < r.x1; i++) d[i] = col;
        else for (int i = r.x0; i < r.x1; i++) d[i] = bmix(d[i], col, a);
    }
}
static void bbox(const bcv_t *c, int x, int y, int w, int h, uint32_t col, int a, int R) {   /* a rounded rectangle */
    if (y + R < y + h - R) bfill(c, x, y + R, w, h - 2 * R, col, a);
    for (int j = 0; j < R; j++) {
        float t = (float)R - ((float)j + 0.5f), in = (float)R - sqrtf(fmaxf(0, (float)(R * R) - t * t));
        int i0 = (int)ceilf(in), e = (int)(((float)i0 - in) * (float)a);
        for (int k = 0; k < 2; k++) {
            int yy = k ? y + h - 1 - j : y + j;
            bfill(c, x + i0, yy, w - 2 * i0, 1, col, a);
            bdot(c, x + i0 - 1, yy, col, e), bdot(c, x + w - i0, yy, col, e);
        }
    }
}
static void bframe(const bcv_t *c, int x, int y, int w, int h, uint32_t edge, uint32_t fill) { bbox(c, x, y, w, h, edge, 255, 6); bbox(c, x + 1, y + 1, w - 2, h - 2, fill, 255, 5); }
static void bdisc(const bcv_t *c, float cx, float cy, float r, float in, uint32_t col) {   /* a disc, or (in > 0) a ring */
    for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
        for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
            float d = hypotf((float)x - cx, (float)y - cy), a = fminf(1, r + 0.5f - d);
            if (in > 0) a = fminf(a, d - in + 0.5f);
            bdot(c, x, y, col, (int)(a * 255));
        }
}
static int bglyph(int font, const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    int ch = *p, n = ch < 0x80 ? 1 : ch >= 0xf0 ? 4 : ch >= 0xe0 ? 3 : ch >= 0xc0 ? 2 : 1, v = n == 1 ? ch : ch & (0xff >> (n + 1)), at = '?' - 32;
    for (int i = 1; i < n; i++) { if ((p[i] & 0xc0) != 0x80) { n = i; v = 0; break; } v = v << 6 | (p[i] & 0x3f); }
    *s += n;
    if (v >= 32 && v < 127) at = v - 32;
    else for (int i = 95; i < BF_CHARS; i++) if (BF_CH[i] == v) { at = i; break; }
    return BF_FONT[font].first + at;
}
static int bwidth(int font, const char *s) { int w = 0; while (*s) w += BF_GL[bglyph(font, &s)].adv; return (w + 32) >> 6; }
/* s from x (al -1), round x (0) or to x (1), its middle at cy, cut with "..." where it is wider than w */
static void blabel(const bcv_t *c, int font, int x, int cy, int w, const char *s, uint32_t col, int al) {
    int g[120], n = 0, tot = 0, cut = 0, fit = 0, room = w * 64;
    const char *e = "\xe2\x80\xa6";
    int dots = bglyph(font, &e);
    while (*s && n < 119) { g[n] = bglyph(font, &s); tot += BF_GL[g[n]].adv; n++; if (tot + BF_GL[dots].adv <= room) cut = n, fit = tot; }
    if (tot > room) { n = cut; g[n++] = dots; tot = fit + BF_GL[dots].adv; }
    int px = al < 0 ? x * 64 : al ? x * 64 - tot : x * 64 - tot / 2, y = cy - BF_FONT[font].height / 2 + BF_FONT[font].ascent;
    for (int i = 0; i < n; px += BF_GL[g[i++]].adv) {
        int gx = ((px + 32) >> 6) + BF_GL[g[i]].x, gy = y + BF_GL[g[i]].y, gw = BF_GL[g[i]].w, gh = BF_GL[g[i]].h;
        const unsigned char *m = BF_PX + BF_GL[g[i]].at;
        if (gx >= c->x1 || gy >= c->y1 || gx + gw <= c->x0 || gy + gh <= c->y0) continue;
        for (int j = 0; j < gh; j++) for (int k = 0; k < gw; k++) bdot(c, gx + k, gy + j, col, m[j * gw + k]);
    }
}
static void bbutton(const bcv_t *c, int x, int y, int w, int h, const char *s, int lit) {
    bframe(c, x, y, w, h, lit ? BC_LIT : BC_EDGE, lit ? bmix(BC_PANEL, BC_LIT, 71) : BC_PANEL);
    if (s) blabel(c, BF_BOLD, x + w / 2, y + h / 2, w - 12, s, BC_TEXT, 0);
}
static void barrow(const bcv_t *c, int cx, int cy, int r, int up, uint32_t col) { for (int j = 0; j <= r; j++) { int k = up ? j : r - j; bfill(c, cx - k, cy - r / 2 + j, 2 * k + 1, 1, col, 255); } }
static void bthumb(const bcv_t *c, int x, int y, int w, int h, double all, double at, uint32_t col) {
    if (all <= h) return;
    int th = (int)fmax(w > 8 ? 40 : 20, (double)h * h / all);
    bbox(c, x, y + (int)(at / (all - h) * (h - th) + 0.5), w, th, col, 255, w / 2);
}
