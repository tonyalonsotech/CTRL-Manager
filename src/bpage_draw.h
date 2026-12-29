/* bpage_draw.h: the PRESETS page's picture (bpage.inc.c), in CTRL Giant's PRESETS page's look (its src/presets/preset_draw.h, MANAGER's
 * colours). Drawn straight into 0x00RRGGBB pixels: the tile's page, or the plugin's live area. Included by manager.c. */
#include "bdraw.h"

static void bfield(const bcv_t *c, int x, int w, const char *name, const char *val, int font) {
    int cy = BPG_BY + BPG_BH / 2, tw = bwidth(BF_SMALL, name) + 20;
    bframe(c, x, BPG_BY, w, BPG_BH, BC_EDGE, BC_PANEL);
    blabel(c, BF_SMALL, x + 10, cy, w, name, BC_DIM, -1);
    blabel(c, font, x + tw, cy, w - tw - 8, val && val[0] ? val : "-", BC_TEXT, -1);
}
static void bfilter(const bcv_t *c0, const struct bp_state *b, int y, int h, const bname_t *v, int n, const char *sel, double at, int zone) {
    bcv_t c = bclip(c0, BPG_LX + 1, y, BPG_LW - 2, h);
    int x = BPG_LX + 1;
    for (int k = (int)(at / BPG_FRH); k < n && k * BPG_FRH - at < h; k++) {
        int ry = y + (int)lround(k * BPG_FRH - at), on = k ? !strcasecmp(sel, v[k].name) : !sel[0], cy = ry + BPG_FRH / 2;
        char num[12];
        if (on) bframe(&c, x + 4, ry + 2, BPG_LW - 18, BPG_FRH - 4, BC_LIT, bmix(BC_PANEL, BC_LIT, 71));
        else if (b->press == zone && b->press_row == k) bbox(&c, x + 4, ry + 2, BPG_LW - 18, BPG_FRH - 4, BC_TEXT, 24, 6);
        snprintf(num, sizeof num, "%d", v[k].count);
        blabel(&c, BF_SMALL, x + 14, cy, BPG_LW - 46 - bwidth(BF_SMALL, num), v[k].name, BC_TEXT, -1);
        blabel(&c, BF_SMALL, x + BPG_LW - 24, cy, 60, num, on ? BC_TEXT : BC_DIM, 1);
    }
    bthumb(&c, x + BPG_LW - 10, y + 2, 5, h - 4, (double)n * BPG_FRH, at, BC_EDGE);
}
static void bplay(const bcv_t *c, int cx, int cy, int st) {   /* 1 a triangle, 2 (playing) a square, 3 (on its way) dots */
    bdisc(c, (float)cx, (float)cy, BPG_PLAY_R, 0, st == 2 ? BC_LIT : bmix(BC_PANEL, BC_LIT, 71));
    bdisc(c, (float)cx, (float)cy, BPG_PLAY_R, BPG_PLAY_R - 1.5f, BC_LIT);
    if (st == 2) bfill(c, cx - 5, cy - 5, 11, 11, BC_BG, 255);
    else if (st == 3) for (int k = -1; k <= 1; k++) bfill(c, cx + k * 7 - 1, cy - 1, 4, 4, BC_TEXT, 255);
    else for (int j = -7; j <= 7; j++) bfill(c, cx - 4, cy + j, (7 - abs(j)) * 12 / 7 + 1, 1, BC_TEXT, 255);
}
static void bicon(const bcv_t *c, int x, int y, const loc_t *l, int st, int cur) {   /* a row's right end */
    uint32_t col = cur ? BC_TEXT : BC_DIM;
    if (l) {
        if (!l->own) return;
        bfill(c, x - 10, y - 10, 21, 3, col, 255), bfill(c, x - 4, y - 13, 9, 3, col, 255), bfill(c, x - 8, y - 5, 17, 17, col, 255);   /* a bin */
        for (int k = -1; k <= 1; k++) bfill(c, x + k * 5, y - 2, 1 + (k == 0), 11, BC_PANEL, 255);
    } else if (st == PS_DOWNLOAD) {
        bfill(c, x - 1, y - 12, 3, 12, BC_LIT, 255);
        for (int j = 0; j < 8; j++) bfill(c, x - 7 + j, y - 1 + j, 16 - 2 * j, 1, BC_LIT, 255);
        bfill(c, x - 10, y + 10, 21, 3, BC_LIT, 255);
    } else if (st == PS_DOWNLOADED) {
        for (int j = 0; j < 7; j++) bfill(c, x - 10 + j, y + j, 3, 3, BC_TEXT, 255);
        for (int j = 0; j < 13; j++) bfill(c, x - 4 + j, y + 6 - j, 3, 3, BC_TEXT, 255);
    } else if (st == PS_BUSY) for (int k = -1; k <= 1; k++) bdisc(c, (float)(x + k * 9), (float)y, 3, 0, BC_LIT);
    else bfill(c, x - 8, y - 1, 17, 3, BC_DIM, 255);
}
static void blist(const bcv_t *c0, mgr_t *m) {
    struct bp_state *b = m->bp;
    int ox = BPG_LSX + 1, rw = BPG_SB_X - 6 - ox, any = 0;
    const char *cur = b->cur[b->online];
    bcv_t c = bclip(c0, ox, BPG_LY, BPG_LSW - 2, BPG_VH);
    bfill(&c, ox, BPG_LY, BPG_LSW - 2, BPG_VH, BC_PANEL, 255);
    for (int k = (int)(b->sc.y / BPG_RH); k < b->nview && k * BPG_RH - b->sc.y < BPG_VH; k++) {
        brow_t r = bp_row(m, b->view[k]);
        int y = BPG_LY + (int)lround(k * BPG_RH - b->sc.y), my = y + BPG_RH / 2, on = cur && !strcmp(cur, r.key), st = r.p ? ps_row_state(m, r.p) : 0, pl = bp_play_state(m, &r);
        uint32_t col = on ? BC_TEXT : BC_DIM;
        any = 1;
        if (on) bframe(&c, ox + 4, y + 2, rw - 4, BPG_RH - 4, BC_LIT, bmix(BC_PANEL, BC_LIT, 71));
        else {
            if (k) bfill(&c, ox + 6, y, rw - 8, 1, BC_TEXT, 16);
            if ((b->press == BZ_LIST || b->press == BZ_PLAY || b->press == BZ_ICON) && b->press_row == k) bbox(&c, ox + 4, y + 2, rw - 4, BPG_RH - 4, BC_TEXT, 24, 6);
        }
        if (pl) bplay(&c, BPG_PLAY_X, my, pl);
        blabel(&c, BF_BOLD, BPG_TX, my, BPG_TW, r.title, BC_TEXT, -1);
        blabel(&c, BF_SMALL, BPG_PX, my, BPG_PW, r.plugin, col, -1);
        blabel(&c, BF_SMALL, BPG_AX, my, BPG_AW, r.artist, col, -1);
        blabel(&c, BF_SMALL, BPG_CX, my, BPG_CW, r.type, col, -1);
        bicon(&c, BPG_IC_X, my, r.l, st, on);
    }
    if (!any) {
        const char *t = b->online && !m->ps->loaded ? (m->busy || m->job ? "Reading the presets\xe2\x80\xa6" : "The website can't be reached. Tap ONLINE to try again.")
                      : !b->online && !b->scanned ? "Reading the presets\xe2\x80\xa6" : b->total ? "No presets of this type and artist"
                      : m->ps->fplug_mode == 2 ? (b->online ? "No presets for this plugin on the website" : "No presets for this plugin on this MPC") : "No presets";
        blabel(&c, BF_BOLD, BPG_LSX + BPG_LSW / 2, BPG_LY + BPG_VH / 2, BPG_LSW - 40, t, BC_DIM, 0);
    }
    bthumb(&c, BPG_SB_X, BPG_LY + 4, BPG_SB_W, BPG_VH - 8, (double)b->nview * BPG_RH, b->sc.y, b->press == BZ_BAR ? BC_LIT : BC_EDGE);
}
static void bbar(const bcv_t *c, mgr_t *m) {
    struct bp_state *b = m->bp;
    brow_t r = {0};
    int cy = BPG_BY + BPG_BH / 2;
    if (b->online) { const preset_t *p = bp_pre(m, b->cur[1]); if (p) r = (brow_t){p->id, p->name, p->artist, p->type, p->plugin, NULL, p}; }
    else {
        const loc_t *l = bp_local(b);
        if (l) r = (brow_t){l->path, l->title, l->artist, l->type, l->plugin, l, NULL};
    }
    int end = b->online ? BPG_EX_X - 8 : BPG_LSX + BPG_LSW, up = 0;
#ifdef CTRLM_TILE
    if (r.l && bp_can_upload(r.l)) up = 1, end = BPG_GO_X - 8;
#endif
    if (b->msg[0]) {
        bframe(c, BPG_BN_X, BPG_BY, end - BPG_BN_X, BPG_BH, BC_EDGE, BC_PANEL);
        blabel(c, BF_BOLD, BPG_BN_X + 12, cy, end - BPG_BN_X - 24, b->msg, b->msg_err ? BC_ERR : BC_TEXT, -1);
    } else {
        int bn = up ? 262 : BPG_BN_W, ba = up ? 176 : BPG_BA_W, bt = up ? 136 : BPG_BT_W, x = BPG_BN_X;   /* (UPLOAD takes some of their room) */
        bfield(c, x, bn, "NAME", r.title, BF_BOLD), x += bn + 8;
        bfield(c, x, ba, "ARTIST", r.artist, BF_SMALL), x += ba + 8;
        bfield(c, x, bt, "TYPE", r.type, BF_SMALL), x += bt + 8;
        if (!b->online) bfield(c, x, end - x, "PLUGIN", r.plugin, BF_SMALL);
    }
    if (up) bbutton(c, BPG_GO_X, BPG_BY, BPG_GO_W, BPG_BH, "UPLOAD", 1);
    if (!b->online) return;
    bbutton(c, BPG_EX_X, BPG_BY, BPG_EX_W, BPG_BH, NULL, b->excl);
    blabel(c, BF_SMALL, BPG_EX_X + BPG_EX_W / 2, cy - 9, BPG_EX_W - 8, "EXCLUDE CUSTOM", BC_TEXT, 0);
    blabel(c, BF_SMALL, BPG_EX_X + BPG_EX_W / 2, cy + 9, BPG_EX_W - 8, "WAVETABLES", BC_TEXT, 0);
    static const char *const ST[] = {"DOWNLOAD", "DOWNLOAD", "DOWNLOADED", "NOT INSTALLED", "UPDATE GIANT", "TABLES MISSING", "DOWNLOADING\xe2\x80\xa6"};
    int st = r.p ? ps_row_state(m, r.p) : 0;
    bbutton(c, BPG_GO_X, BPG_BY, BPG_GO_W, BPG_BH, ST[st], st == PS_DOWNLOAD);
}
/* the page with nothing in it: its grounds and headings, what MPC's own page shows under the picture (tools/gen_layout.py) */
static __attribute__((unused)) void bp_bare(uint32_t *px, int stride) {
    bcv_t all = {px, stride, 0, 0, BPG_W, BPG_H}, *c = &all;
    bfill(c, 0, 0, BPG_W, BPG_H, BC_BG, 255);
    bframe(c, BPG_LX, BPG_DD_Y, BPG_LW, BPG_DD_H, BC_LIT, BC_PANEL);
    bbutton(c, BPG_LX, BPG_SRC_Y, BPG_SRC_W, BPG_SRC_H, "LOCAL", 1), bbutton(c, BPG_SRC2_X, BPG_SRC_Y, BPG_SRC_W, BPG_SRC_H, "ONLINE", 0);
    for (int k = 0; k < 2; k++) {
        int hy = k ? BPG_AH_Y : BPG_TH_Y, end = k ? BPG_AY + BPG_AVH : BPG_TY + BPG_TVH;
        bframe(c, BPG_LX, hy, BPG_LW, end + 2 - hy, BC_EDGE, BC_PANEL);
        bbox(c, BPG_LX, hy, BPG_LW, BPG_TH_H, BC_HEAD, 255, 6);
        blabel(c, BF_BOLD, BPG_LX + BPG_LW / 2, hy + BPG_TH_H / 2, BPG_LW - 20, k ? "ARTIST" : "TYPE", BC_TEXT, 0);
    }
    bframe(c, BPG_LSX, BPG_H_Y, BPG_LSW, BPG_LY + BPG_VH + 2 - BPG_H_Y, BC_EDGE, BC_PANEL);
    bbox(c, BPG_LSX, BPG_H_Y, BPG_LSW, BPG_H_H, BC_HEAD, 255, 6);
    static const struct { const char *t; int x, w; } HD[4] = {{"TITLE", BPG_TX, BPG_TW}, {"PLUGIN", BPG_PX, BPG_PW}, {"ARTIST", BPG_AX, BPG_AW}, {"TYPE", BPG_CX, BPG_CW}};
    for (int k = 0; k < 4; k++) blabel(c, BF_BOLD, HD[k].x, BPG_H_Y + BPG_H_H / 2, HD[k].w, HD[k].t, BC_TEXT, -1);
}
/* the page into 0x00RRGGBB pixels; what: BD_* parts that changed. mu held */
static void bp_draw(mgr_t *m, uint32_t *px, int stride, int what) {
    struct bp_state *b = m->bp;
    if (b->stale) { bp_build(m); what = BD_ALL; }
    if (b->menu || b->del || m->ask) what = BD_ALL;   /* (they stand over everything) */
    bcv_t all = {px, stride, 0, 0, BPG_W, BPG_H}, *c = &all;
    /* (a part starts from its background: rounded corners drawn twice would come out thicker) */
    if (what & (BD_LEFT | BD_REST)) bfill(c, 0, 0, BPG_LSX, BPG_H, BC_BG, 255);
    if (what & BD_REST) bfill(c, BPG_LSX, 0, BPG_W - BPG_LSX, BPG_H, BC_BG, 255);
    if (what & (BD_LEFT | BD_REST)) {
        const char *it[BPG_DM_N];
        int n = bp_menu(m, it), at = bp_menu_at(m, it, n), cy = BPG_DD_Y + BPG_DD_H / 2;
        bframe(c, BPG_LX, BPG_DD_Y, BPG_LW, BPG_DD_H, BC_LIT, BC_PANEL);
        blabel(c, BF_BOLD, BPG_LX + 12, cy, BPG_LW - 46, at < 0 ? m->ps->fplug : it[at], BC_TEXT, -1);
        barrow(c, BPG_LX + BPG_LW - 20, cy, 7, b->menu, BC_LIT);
        bbutton(c, BPG_LX, BPG_SRC_Y, BPG_SRC_W, BPG_SRC_H, "LOCAL", !b->online);
        bbutton(c, BPG_SRC2_X, BPG_SRC_Y, BPG_SRC_W, BPG_SRC_H, "ONLINE", b->online);
        static const struct { int hy, y, h; const char *t; } F[2] = {{BPG_TH_Y, BPG_TY, BPG_TVH, "TYPE"}, {BPG_AH_Y, BPG_AY, BPG_AVH, "ARTIST"}};
        for (int k = 0; k < 2; k++) {
            bframe(c, BPG_LX, F[k].hy, BPG_LW, F[k].y + F[k].h + 2 - F[k].hy, BC_EDGE, BC_PANEL);
            bbox(c, BPG_LX, F[k].hy, BPG_LW, BPG_TH_H, BC_HEAD, 255, 6);
            blabel(c, BF_BOLD, BPG_LX + BPG_LW / 2, F[k].hy + BPG_TH_H / 2, BPG_LW - 20, F[k].t, BC_TEXT, 0);
            if (k) bfilter(c, b, F[k].y, F[k].h, b->art, b->nart, b->fart, b->sa.y, BZ_ARTIST);
            else bfilter(c, b, F[k].y, F[k].h, b->type, b->ntype, b->ftype, b->st.y, BZ_TYPE);
        }
    }
    if (what & BD_REST) {
        static const struct { const char *t; int x, w, by; } HD[4] = {{"TITLE", BPG_TX, BPG_TW, BS_TITLE}, {"PLUGIN", BPG_PX, BPG_PW, BS_PLUGIN}, {"ARTIST", BPG_AX, BPG_AW, BS_ARTIST}, {"TYPE", BPG_CX, BPG_CW, BS_TYPE}};
        int cy = BPG_H_Y + BPG_H_H / 2;
        bframe(c, BPG_LSX, BPG_H_Y, BPG_LSW, BPG_LY + BPG_VH + 2 - BPG_H_Y, BC_EDGE, BC_PANEL);
        bbox(c, BPG_LSX, BPG_H_Y, BPG_LSW, BPG_H_H, BC_HEAD, 255, 6);
        for (int k = 0; k < 4; k++) {
            blabel(c, BF_BOLD, HD[k].x, cy, HD[k].w, HD[k].t, BC_TEXT, -1);
            if (b->sort[b->online] == HD[k].by) barrow(c, HD[k].x + bwidth(BF_BOLD, HD[k].t) + 18, cy, 8, !b->desc[b->online], BC_TEXT);
        }
        bbar(c, m);
    }
    if (what & (BD_LIST | BD_REST)) blist(c, m);
    if (b->menu) {
        const char *it[BPG_DM_N];
        int n = bp_menu(m, it), at = bp_menu_at(m, it, n);
        bfill(c, 0, BPG_DM_Y - 2, BPG_W, BPG_H - BPG_DM_Y + 2, BC_BG, 120), bfill(c, BPG_LSX - 4, 0, BPG_W, BPG_DM_Y - 2, BC_BG, 120);
        bframe(c, BPG_LX, BPG_DM_Y, BPG_DM_W, n * BPG_DM_RH + 8, BC_LIT, BC_PANEL);
        for (int i = 0; i < n; i++) {
            int y = BPG_DM_Y + 4 + i * BPG_DM_RH;
            if (i == at) bframe(c, BPG_LX + 4, y + 2, BPG_DM_W - 8, BPG_DM_RH - 4, BC_LIT, bmix(BC_PANEL, BC_LIT, 71));
            else if (i) bfill(c, BPG_LX + 8, y, BPG_DM_W - 16, 1, BC_TEXT, i == 2 ? 60 : 16);
            if (b->press == BZ_MENU && b->press_row == i) bbox(c, BPG_LX + 4, y + 2, BPG_DM_W - 8, BPG_DM_RH - 4, BC_TEXT, 30, 6);
            blabel(c, BF_BOLD, BPG_LX + 18, y + BPG_DM_RH / 2, BPG_DM_W - 36, it[i], BC_TEXT, -1);
        }
    }
    if (b->del) {
        int mx = BPG_FX + BPG_FW / 2;
        bfill(c, 0, 0, BPG_W, BPG_H, BC_BG, 170);
        bframe(c, BPG_FX, BPG_FY, BPG_FW, BPG_FH, BC_LIT, BC_PANEL);
        bbox(c, BPG_FX, BPG_FY, BPG_FW, BPG_FHEAD, BC_HEAD, 255, 6);
        blabel(c, BF_BOLD, mx, BPG_FY + BPG_FHEAD / 2, BPG_FW - 20, "DELETE THIS PRESET?", BC_TEXT, 0);
        blabel(c, BF_BOLD, mx, BPG_FY + 84, BPG_FW - 40, b->del_name, BC_TEXT, 0);
        blabel(c, BF_SMALL, mx, BPG_FY + 122, BPG_FW - 30, b->del_snd ? "Are you sure? Its file and its preview are deleted for good." : "Are you sure? Its file is deleted for good.", BC_TEXT, 0);
        bbutton(c, BPG_FB_X, BPG_FB_Y, BPG_FB_W, BPG_FB_H, "DELETE", 1);
        bbutton(c, BPG_FB2_X, BPG_FB_Y, BPG_FB_W, BPG_FB_H, "CANCEL", 0);
    }
#ifndef CTRLM_TILE
    if (m->ask) {   /* (1.7.6) the other pages' dlg_panel_ask and dlg_panel_msg (tools/gen_layout.py) */
        static const struct { const char *t; int y; } Q[4] = {{"The CTRL Manager Plugin is being", 110}, {"replaced by the CTRL Manager App.", 152}, {"Would you like to add the CTRL Manager App", 238}, {"to the MPC main menu?", 280}};
        int mx = BPG_QX + BPG_QW / 2;
        bfill(c, 0, 0, BPG_W, BPG_H, BC_BG, 235);
        bframe(c, BPG_QX, BPG_QY, BPG_QW, BPG_QH, BC_LIT, BC_PANEL);
        if (m->ask == 1) {
            for (int k = 0; k < 4; k++) blabel(c, BF_BIG, mx, BPG_QY + Q[k].y, BPG_QW - 40, Q[k].t, BC_TEXT, 0);
            bbutton(c, BPG_QN_X, BPG_QB_Y, BPG_QN_W, BPG_QB_H, "NOT NOW", 0);
            bbutton(c, BPG_QO_X, BPG_QB_Y, BPG_QO_W, BPG_QB_H, "YES", 1);
        } else {
            blabel(c, BF_BIG, mx, BPG_QY + 44, BPG_QW - 40, "CTRL MANAGER APP", BC_TEXT, 0);
            for (int k = 0; k < 5; k++) { char t[160]; app_line(m, k, t, sizeof t); blabel(c, BF_BIG, mx, BPG_QY + 116 + 44 * k, BPG_QW - 40, t, BC_TEXT, 0); }
            bbutton(c, BPG_QK_X, BPG_QB_Y, BPG_QO_W, BPG_QB_H, "OK", 1);
        }
    }
#endif
}
