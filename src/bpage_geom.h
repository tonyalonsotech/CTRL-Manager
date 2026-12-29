/* bpage_geom.h: where everything stands on the PRESETS page, in its own area BPG_W x BPG_H (CTRL Giant's PRESETS page, src/presets/
 * preset_geom.h, with a PLUGIN menu above LOCAL | ONLINE and a PLUGIN column). The touches (bpage.inc.c) and the picture (bpage_draw.h)
 * both use it, and tools/gen_layout.py reads the plain numbers. */
#pragma once
#ifdef CTRLM_TILE   /* the tile's page is taller: what the lists get more */
enum { BPG_MORE = 108, BPG_Y = 84, BPG_DM_N = 13 };
#else
enum { BPG_MORE = 0, BPG_Y = 100, BPG_DM_N = 11 };
#endif
enum {
    BPG_W = 1250, BPG_H = 600 + BPG_MORE, BPG_X = 15,   /* the area, and its place on the 1280 x 800 screen */
    BPG_LX = 8, BPG_LW = 232, BPG_FRH = 44,
    BPG_DD_Y = 8, BPG_DD_H = 40, BPG_DM_Y = 52, BPG_DM_W = 330, BPG_DM_RH = 46,   /* the PLUGIN menu; its list */
    BPG_SRC_Y = 54, BPG_SRC_H = 40, BPG_SRC_W = 112, BPG_SRC2_X = 128,                    /* LOCAL | ONLINE */
    BPG_TH_Y = 102, BPG_TH_H = 34, BPG_TY = 138, BPG_TVH = 214 + BPG_MORE / 2,                             /* TYPE's heading, its rows */
    BPG_AH_Y = 356 + BPG_MORE / 2, BPG_AY = 392 + BPG_MORE / 2, BPG_AVH = 200 + BPG_MORE / 2,                                           /* ARTIST's */
    BPG_LSX = 248, BPG_LSW = 994, BPG_H_Y = 8, BPG_H_H = 40, BPG_LY = 50, BPG_RH = 52, BPG_VH = 484 + BPG_MORE,
    BPG_PLAY_X = 278, BPG_PLAY_R = 17, BPG_PLAY_TOUCH = 310,
    BPG_TX = 314, BPG_TW = 286, BPG_PX = 614, BPG_PW = 130, BPG_AX = 758, BPG_AW = 220, BPG_CX = 992, BPG_CW = 146,
    BPG_IC_X = 1168, BPG_IC_TOUCH = 1142, BPG_SB_X = 1222, BPG_SB_W = 14, BPG_SB_TOUCH = 1192,
    /* the bar: NAME, ARTIST, TYPE, then EXCLUDE CUSTOM WAVETABLES and the button (ONLINE), or PLUGIN across both (LOCAL) */
    BPG_BY = 542 + BPG_MORE, BPG_BH = 50, BPG_BN_X = 248, BPG_BN_W = 300, BPG_BA_X = 556, BPG_BA_W = 190, BPG_BT_X = 754, BPG_BT_W = 150,
    BPG_EX_X = 912, BPG_EX_W = 148, BPG_GO_X = 1068, BPG_GO_W = 174,
    /* DELETE THIS PRESET? */
    BPG_FX = 295, BPG_FY = 160, BPG_FW = 660, BPG_FH = 250, BPG_FHEAD = 48, BPG_FB_X = 319, BPG_FB2_X = 633, BPG_FB_Y = 326, BPG_FB_W = 298, BPG_FB_H = 64,
    /* the question about the tile, where the other pages' stands (tools/gen_layout.py DLG_*) */
    BPG_QX = 216, BPG_QY = 68, BPG_QW = 820, BPG_QH = 470, BPG_QB_Y = 462, BPG_QB_H = 52, BPG_QN_X = 396, BPG_QN_W = 200, BPG_QO_X = 626, BPG_QO_W = 240, BPG_QK_X = 506
};
