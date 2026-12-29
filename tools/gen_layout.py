#!/usr/bin/env python3
"""Generate CTRL Manager's screen: layout.conf (the pages), skin.css and the pictures in art/ (drawn here with Pillow, in the
website's colours, tools/palette.py, and Titillium Web).

    tools/gen_layout.py           write them
    tools/gen_layout.py --check   exit 1 if any is out of date

CTRL Manager has no MIX column, no meters, no Q-Link banks or rings; the look is the website's. Like the Plugin Manager's screen, everything that changes is a parameter the engine
computes (src/manager.c, tools/gen_params.py): rows are drawn once per row number, their pictures switched with when=.

Plugin icons: each plugin's catalog picture, <plugin>/docs/preview.png (1280 x 628), scaled to the row. When a
source isn't there (a checkout without the sibling plugin folders) the committed icon is kept. CTRL Duck's came 2026-11-28 (1.2.2); until
then it was a placeholder box reading DUCK.

Coordinates: the plugin area is x 0..1280, y 86..714 (mpc-vst-plugins shadow_skin.py: Y_OFF = 86, H = 628)."""
import io
import re
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import font_path  # noqa: E402
import gen_params as G  # noqa: E402
import palette as P  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MPC = os.path.dirname(ROOT)
OUT = os.path.join(ROOT, "layout.conf")
CSS = os.path.join(ROOT, "skin.css")
ART = "art"

Y0, W, H = 86, 1280, 628
SS = 3                                  # supersampling for smooth corners

# the PLUGINS page
STATUS_CY, PROG_Y = 118, 138
STATUS_W = 640                          # (1.1.8: was 760; BETA stands at 690..800)
TOPBTN_CY, TOPBTN_H = 120, 46
HEAD_CY = 172
ROW_TOP, ROW_PITCH, ROW_H = 188, 67, 62          # (1.6.1, the user: 7 a page, roomier, the pages' footer under them; 1.5.2: 10 rows, for CTRL Ultra; 1.4.1: 58 / 54 for 9, CTRL Mini; 1.3.8: 65 / 61 for 8; 1.2.8: 190, 74, 68 for 7; 84 / 76 for 6)
ROW_X, ROW_W = 16, 1248
ICON_W, ICON_H = 112, 55                        # (1.6.1: full size again; 1.5.2: 10 rows; 1.4.1: 100 x 49, 9 rows; was 112 x 55)
COL = {"icon": 28, "name": (156, 240), "desc": (404, 330), "type": (738, 124), "ver": (866, 140), "rm": (1062, 98), "btn": (1190, 136)}
# (1.1.9: the description narrower, for REMOVE between the version and the row's button; "rm" and "btn" are (centre x, w))
ROW_BTN_H = 48                                  # (1.6.1: full size again; 1.5.2: 10 rows; 1.4.1: 44, 9 rows; was 48)
# the APPLY dialog
DLG_X, DLG_Y, DLG_W, DLG_H = 230, 168, 820, 470
DLG_LINE_CY0, DLG_LINE_PITCH = 270, 40

# the PRESETS page
PS_STATUS_CY, PS_BAR_CY, PS_HEAD_CY = 116, 164, 208
PS_ROW_TOP, PS_ROW_PITCH, PS_ROW_H = 228, 54, 50
PS_FOOT_CY = 686
FIELD_W, FIELD_H = 240, 40
FIELDS = [("plugin", 144), ("type", 404), ("artist", 664)]
EXCL_CX, EXCL_W = 958, 300
PCOL = {"pv": 46, "name": (76, 290), "artist": (374, 196), "icon": 578, "plugin": (650, 156), "type": (814, 96), "tabs": 916,
        "rel": (992, 112), "btn": (1186, 156)}
HEAD_X = [("PRESET", "name", 76, 374), ("ARTIST", "artist", 374, 578), ("PLUGIN", "plugin", 578, 814), ("TYPE", "type", 814, 916),
          ("TABLES", "tables", 916, 992), ("RELEASED", "rel", 992, 1104)]
SICON_W, SICON_H = 64, 31
# uploading (1.1.1): the form's rows, the keyboard
UP_FIELD_W = 720
UP_FILE_CY, UP_NAME_CY, UP_TYPE_CY, UP_TABS_CY, UP_PV_CY, UP_AGREE_CY, UP_SEND_CY = 165, 225, 290, 350, 415, 485, 575
KEY_W, KEY_H, KEY_PITCH = 92, 62, 100
TRIM_L_CX, TRIM_R_CX, TRIM_TIME_CY, TRIM_ROW0, TRIM_PITCH = 300, 980, 240, 320, 70   # the trim page (1.1.3)
TRIM_BTN_W, TRIM_BTN_H, TRIM_MID_W = 120, 56, 200
KB_W, KB_H, KB_Y = 1120, 520, 150
KB_X0 = 640 - (10 * KEY_PITCH - (KEY_PITCH - KEY_W)) // 2   # the 10-key grid's left edge (every row on it)
KB_SPACE_W = 6 * KEY_PITCH - (KEY_PITCH - KEY_W)           # the space bar: the six columns between CANCEL and DONE
# the picker (plugin, type and artist filters)
PK_X, PK_Y, PK_W, PK_H = 120, 140, 1040, 556
PK_COLS, PK_CELL_W, PK_CELL_H, PK_CY0, PK_PITCH = (330, 640, 950), 290, 54, 240, 64

# the ABOUT page (1.1.4, the user's text)
ABOUT_DESC = ("Browse, download, and upload presets.", "Install and update CTRL Plugins.",
              "Manage your CTRL Giant Wavetable collection.")
ABOUT_CREDITS = ("MP3 Previews: minimp3 (CC0)", "Font: Titillium Web (SIL Open Font License)",
                 "Plugin Installation and MPC Restart: OpenMPC Plugin Manager (MIT License)")
# (1.3.1, the user's picture) the tab is UTILITY; the folders and the Default Skin are boxed rows: the name at the left, the value
# (live), CHANGE at the right. (1.3.2, the user) a box's top and bottom margins match CHANGE's right one (ABOUT_PAD); names, values
# in one colour; the folders and the skin the same size, regular; the website at the bottom of the page.
ABOUT_PAD, ABOUT_CHG_W, ABOUT_CHG_H = 8, 140, 40
ABOUT_BOX_X, ABOUT_BOX_W, ABOUT_BOX_H = 160, 960, ABOUT_CHG_H + 2 * ABOUT_PAD
ABOUT_LOC_CY, ABOUT_SKIN_CY = (306, 368, 430), 492
ABOUT_LABEL_X = ABOUT_BOX_X + 12
ABOUT_PATH_X = ABOUT_LABEL_X + 175                                          # past the longest name, "Preview Folder:"
ABOUT_CHG_CX = ABOUT_BOX_X + ABOUT_BOX_W - ABOUT_PAD - ABOUT_CHG_W // 2
ABOUT_PATH_W = ABOUT_CHG_CX - ABOUT_CHG_W // 2 - 12 - ABOUT_PATH_X
ABOUT_VALUE_PX = 23                                                         # (1.3.3, the user) the names' size, regular
ABOUT_SKIN_MSG_CY = 540
ABOUT_NAMES = ("Preview Folder:", "Preset Folder:", "Plugin Folder:")

ICON_SRC = {"giant": "CTRL Giant/docs/preview.png", "mixbus": "CTRL MixBus/docs/preview.png",
            "duck": "CTRL Duck/docs/preview.png",                     # (1.2.2: the user's pictures, posted 2026-11-28)
            "dj": "CTRL DJ/docs/preview.png",                         # (1.2.5)
            "hymn": "CTRL Hymn/docs/preview.png", "multiband": "CTRL MultiBand/docs/preview.png",   # (1.2.8)
            "ogre": "CTRL Ogre/docs/preview.png",                     # (1.3.8)
            "mini": "CTRL Mini/docs/preview.png",                     # (1.4.1)
            "ultra": "CTRL Ultra/docs/preview.png",                   # (1.5.2)
            "brick": "CTRL Brick/docs/preview.png", "eq": "CTRL EQ/docs/preview.png",   # (1.6.1)
            "wave": "CTRL Wave/docs/preview.png",                     # (1.6.2)
            "1776": "CTRL 1776/docs/preview.png", "deres": "CTRL Deres/docs/preview.png",   # (1.6.5)
            "lama": "CTRL Lama/docs/preview.png", "space": "CTRL Space/docs/preview.png",
            "wide": "CTRL Wide/docs/preview.png",
            "peak": "CTRL Peak/docs/preview.png", "deck": "CTRL Deck/docs/preview.png",   # (1.7.0)
            "deckroute": "CTRL Deck Route/docs/preview.png",
            "tile": "CTRL Manager/docs/preview.png",                  # (1.7.4, the user) the launcher tile: CTRL Manager's own picture
            "manager": "CTRL Manager/docs/preview.png"}                 # (1.2.9)
ICON_TEXT = {"generic": "CTRL"}   # placeholders: a bordered box with the name


def page_bg():
    """(1.3.6, the user's managerpluginbg) every page's background: art/src/page_bg.png, the dark blue brushed picture, scaled to cover
    the page (its middle kept)."""
    src = Image.open(os.path.join(ROOT, "art", "src", "page_bg.png")).convert("RGBA")
    k = max(W / src.width, H / src.height)
    im = src.resize((max(W, round(src.width * k)), max(H, round(src.height * k))), Image.LANCZOS)
    x, y = (im.width - W) // 2, (im.height - H) // 2
    return im.crop((x, y, x + W, y + H))


def font(weight, px):
    return ImageFont.truetype(font_path.font("TitilliumWeb-%s.ttf" % weight), px)


def rgba(hexstr, a=255):
    return P.rgb(hexstr) + (a,)


def png_bytes(img):
    b = io.BytesIO()
    img.save(b, "PNG", optimize=True)
    return b.getvalue()


def rounded(w, h, fill, outline=None, width=0, r=P.BTN_RADIUS, a=255):
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], r * SS, fill=rgba(fill, a) if fill else None,
                        outline=rgba(outline) if outline else None, width=width * SS)
    return big.resize((w, h), Image.LANCZOS)


def text_on(img, txt, colour, px, weight="Bold", spacing=1.0, cx=None, cy=None):
    """Centred text (cx, cy default the middle), drawn at the picture's own size."""
    d = ImageDraw.Draw(img)
    f = font(weight, px)
    cx = img.width / 2 if cx is None else cx
    cy = img.height / 2 if cy is None else cy
    widths = [d.textlength(c, font=f) for c in txt]
    total = sum(widths) + spacing * (len(txt) - 1)
    x = cx - total / 2
    for c, w in zip(txt, widths):
        d.text((x, cy), c, font=f, fill=rgba(colour), anchor="lm")
        x += w + spacing
    return img


def button(w, h, label, fill, ink, outline=None, px=19):
    img = rounded(w, h, fill, outline, 2 if outline else 0)
    return text_on(img, label, ink, px)


# ---------------------------------------------------------------- pictures

def pictures():
    A = {}
    bw, rb = COL["btn"][1], ROW_BTN_H
    # the row buttons, one per state (gen_params.STATES), and their pressed look
    A["btn_install"] = button(bw, rb, "INSTALL", P.BTN_ON, P.BTN_ON_TEXT)
    A["btn_install_on"] = button(bw, rb, "INSTALL", P.BTN_PRESS, P.BTN_ON_TEXT)
    A["btn_update"] = button(bw, rb, "UPDATE", P.YELLOW, P.BG)
    A["btn_update_on"] = button(bw, rb, "UPDATE", "ffe27a", P.BG)
    A["btn_installed"] = button(bw, rb, "INSTALLED", P.PANEL_ALT, P.MUTED)
    A["btn_queued"] = button(bw, rb, "QUEUED", P.BTN_OFF, P.TEXT, outline=P.PURPLE)
    A["btn_queued_on"] = button(bw, rb, "QUEUED", P.BTN_PRESS, P.TEXT, outline=P.PURPLE)
    A["btn_unavailable"] = button(bw, rb, "NOT AVAILABLE", P.PANEL_DEEP, P.MUTED, px=16)
    rw = COL["rm"][1]   # (1.1.9) REMOVE: quiet until queued, then the site's error red
    A["btn_remove"] = button(rw, rb, "REMOVE", P.PANEL_DEEP, P.ERROR, outline=P.BORDER, px=16)
    A["btn_removing"] = button(rw, rb, "REMOVING", "a83a3a", P.TEXT, px=14)
    A["btn_remove_press"] = button(rw, rb, "REMOVE", "6e2a2a", P.TEXT, px=16)
    # the top bar
    A["top_refresh_dim"] = button(140, TOPBTN_H, "REFRESH", P.PANEL_DEEP, P.MUTED)   # (1.2.3) while busy
    A["blank"] = Image.new("RGBA", (8, 8), (0, 0, 0, 0))
    A["top_beta_off"] = button(110, TOPBTN_H, "BETA", P.PANEL_DEEP, P.MUTED, outline=P.BORDER)
    A["top_beta_on"] = button(110, TOPBTN_H, "BETA", P.BTN_ON, P.BTN_ON_TEXT)
    A["top_beta_press"] = button(110, TOPBTN_H, "BETA", P.BTN_PRESS, P.BTN_ON_TEXT)
    A["top_refresh"] = button(140, TOPBTN_H, "REFRESH", P.BTN_OFF, P.TEXT)
    A["top_refresh_on"] = button(140, TOPBTN_H, "REFRESH", P.BTN_PRESS, P.TEXT)
    A["top_updall"] = button(150, TOPBTN_H, "UPDATE ALL", P.YELLOW, P.BG)
    A["top_updall_on"] = button(150, TOPBTN_H, "UPDATE ALL", "ffe27a", P.BG)
    A["top_apply"] = button(140, TOPBTN_H, "APPLY", P.BTN_ON, P.BTN_ON_TEXT)
    A["top_apply_on"] = button(140, TOPBTN_H, "APPLY", P.BTN_PRESS, P.BTN_ON_TEXT)
    # a row's panel
    A["row"] = rounded(ROW_W, ROW_H, P.PANEL, P.BORDER, 1)
    # the page: the column headings (muted, as the site's table heads)
    bg = page_bg()
    hy = HEAD_CY - Y0
    for txt, x in (("PLUGIN", COL["name"][0]), ("DESCRIPTION", COL["desc"][0]), ("TYPE", COL["type"][0]), ("VERSION", COL["ver"][0])):
        d = ImageDraw.Draw(bg)
        f = font("SemiBold", 15)
        xx = x
        for c in txt:
            d.text((xx, hy), c, font=f, fill=rgba(P.MUTED), anchor="lm")
            xx += d.textlength(c, font=f) + 1.5
    ImageDraw.Draw(bg).line([(ROW_X, hy + 14), (ROW_X + ROW_W, hy + 14)], fill=rgba(P.BORDER), width=1)
    A["bg_plugins"] = bg
    # the progress bar: a well, filled in PROG_FRAMES - 1 steps (frame 0: nothing)
    pw, ph = 640, 6   # (1.1.8: 760 -> 640, room for BETA)
    for i in range(G.PROG_FRAMES):
        img = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
        if i:
            img = rounded(pw, ph, P.PANEL_DEEP, r=3)
            fw = round(pw * (i - 1) / (G.PROG_FRAMES - 2))
            if fw >= ph:
                img.alpha_composite(rounded(fw, ph, P.PURPLE, r=3))
        A["prog_%02d" % i] = img
    # the APPLY dialog: the page dimmed, a panel, its title and note baked in
    # overlays (the APPLY dialog, the picker) are buttons placed last: MPC draws art under every live part (the Plugin Manager's
    # finding), so an art overlay ended up under the page (device, 1.0.3)
    A["dim"] = Image.new("RGBA", (W, H), rgba(P.BG, 235))
    dlg = rounded(DLG_W, DLG_H, P.PANEL, P.PURPLE, 2, r=12)
    text_on(dlg, "APPLY CHANGES", P.TEXT, 26, cy=44, spacing=2)
    text_on(dlg, "Save your project first. MPC will restart.", P.YELLOW, 20, "SemiBold", 0.5, cy=DLG_H - 110)
    A["dlg_panel"] = dlg
    dlg = rounded(DLG_W, DLG_H, P.PANEL, P.PURPLE, 2, r=12)   # (1.7.3) only the launcher tile
    text_on(dlg, "APPLY CHANGES", P.TEXT, 26, cy=44, spacing=2)
    text_on(dlg, "Your project stays open. MPC does not restart.", P.YELLOW, 20, "SemiBold", 0.5, cy=DLG_H - 110)
    A["dlg_panel_live"] = dlg
    dlg = rounded(DLG_W, DLG_H, P.PANEL, P.PURPLE, 2, r=12)   # (1.7.5, the user's words) the first run asks about the launcher tile
    for t, y in (("The CTRL Manager Plugin is being", 110), ("replaced by the CTRL Manager App.", 152),
                 ("Would you like to add the CTRL Manager App", 238), ("to the MPC main menu?", 280)):
        text_on(dlg, t, P.TEXT, 30, "SemiBold", 0.5, cy=y)
    A["dlg_panel_ask"] = dlg
    dlg = rounded(DLG_W, DLG_H, P.PANEL, P.PURPLE, 2, r=12)   # (1.7.6) after YES: how it goes (c_l1..5)
    text_on(dlg, "CTRL MANAGER APP", P.TEXT, 26, cy=44, spacing=2)
    A["dlg_panel_msg"] = dlg
    for k, w, t, c, ink in (("yes", 240, "YES", (P.BTN_ON, P.BTN_PRESS), P.BTN_ON_TEXT), ("notnow", 200, "NOT NOW", (P.BTN_OFF, P.BTN_PRESS), P.TEXT)):
        A["dlg_" + k] = button(w, 52, t, c[0], ink)
        A["dlg_" + k + "_on"] = button(w, 52, t, c[1], ink)
    A["dlg_ok_live"] = button(240, 52, "OK", P.BTN_ON, P.BTN_ON_TEXT)
    A["dlg_ok_live_on"] = button(240, 52, "OK", P.BTN_PRESS, P.BTN_ON_TEXT)
    A["dlg_cancel"] = button(200, 52, "CANCEL", P.BTN_OFF, P.TEXT)
    A["dlg_cancel_on"] = button(200, 52, "CANCEL", P.BTN_PRESS, P.TEXT)
    A["dlg_ok"] = button(240, 52, "OK, RESTART", P.BTN_ON, P.BTN_ON_TEXT)
    A["dlg_ok_on"] = button(240, 52, "OK, RESTART", P.BTN_PRESS, P.BTN_ON_TEXT)
    A["bg_about"] = about_background()
    A["loc_change"] = button(ABOUT_CHG_W, ABOUT_CHG_H, "CHANGE", P.BTN_OFF, P.TEXT, px=17)
    A["loc_change_on"] = button(ABOUT_CHG_W, ABOUT_CHG_H, "CHANGE", P.BTN_PRESS, P.TEXT, px=17)
    A.update(preset_pictures())
    A.update(account_pictures())
    A.update(wavetable_pictures())
    return A


def about_background():
    """The UTILITY page (the user's text 2026-11-27; laid out as the user's picture, 1.3.1), drawn into its picture: the title and
    version, what CTRL Manager does, the boxed rows' names (their values and CHANGE buttons are live), the website, the third-party
    parts."""
    img = page_bg()
    d = ImageDraw.Draw(img)
    y = lambda cy: cy - Y0   # noqa: E731  (screen y to the picture's)
    f = font("Bold", 50)     # the title: CTRL in the soft purple, MANAGER in the purple
    parts = (("CTRL ", P.PURPLE_SOFT), ("MANAGER", P.PURPLE))
    sp = 4
    widths = [[d.textlength(c, font=f) for c in t] for t, _ in parts]
    x = W / 2 - (sum(map(sum, widths)) + sp * (sum(len(t) for t, _ in parts) - 1)) / 2
    for (t, col), ws in zip(parts, widths):
        for c, w in zip(t, ws):
            d.text((x, y(118)), c, font=f, fill=rgba(col), anchor="lm")
            x += w + sp
    # (VERSION is a layout text line, build(): tools/build_device.sh checks it against vst.json)
    for i, line in enumerate(ABOUT_DESC):
        text_on(img, line, P.TEXT, 19, weight="Regular", spacing=0, cy=y(205 + 20 * i))
    rows = list(zip(ABOUT_NAMES, ABOUT_LOC_CY)) + [("Default Skin:", ABOUT_SKIN_CY)]   # (1.2.7, the user) one skin for every plugin
    for name, cy in rows:
        img.alpha_composite(rounded(ABOUT_BOX_W, ABOUT_BOX_H, P.PANEL, P.BORDER, 1, r=6), (ABOUT_BOX_X, y(cy) - ABOUT_BOX_H // 2))
        d.text((ABOUT_LABEL_X, y(cy)), name, font=font("Bold", 23), fill=rgba(P.TEXT), anchor="lm")
    text_on(img, "3rd Party Technologies used:", P.TEXT, 21, spacing=0, cy=y(564))
    for i, line in enumerate(ABOUT_CREDITS):
        text_on(img, line, P.MUTED, 20, weight="SemiBold", spacing=0, cy=y(588 + 22 * i))
    text_on(img, "For more information, please visit", P.TEXT, 23, weight="SemiBold", spacing=0, cy=y(662))
    text_on(img, "https://tonyalonso.tech/plugins", P.YELLOW, 25, spacing=0, cy=y(688))
    return img


# (1.1.7, the user) the UPLOAD page is part of the PRESETS tab: one tap on PRESETS shows the presets, a second the upload page (MPC's
# sub-tabs: each press of the tab's function key steps to the next page of its group; tools/skin_post.py tab_groups(), as CTRL Giant's)
TAB_GROUPS = (("PRESETS", ("PRESETS", "UPLOAD")),)

# the WAVETABLES page, ON THIS MPC (1.1.5)
WT_STATUS_CY, WT_HEAD_CY, WT_ROW_TOP, WT_ROW_PITCH, WT_ROW_H = 118, 166, 186, 50, 46
WT_COL_X, WT_COL_W = (16, 334, 652), 306
WT_ACT_CX, WT_ACT_W, WT_ACT_H = 1120, 260, 52
WT_ACTS = (("wt_up", "up", "UP", 254), ("wt_down", "dn", "DOWN", 316), ("wt_to1", "1", "TO USER 1", 402), ("wt_to2", "2", "TO USER 2", 464),
           ("wt_to3", "3", "TO USER 3", 526), ("wt_del", "del", "DELETE", 612))


def wavetable_pictures():
    A = {}
    A["bg_wavetables"] = page_bg()
    A["wrow_empty"] = rounded(WT_COL_W, WT_ROW_H, P.PANEL_DEEP, P.BORDER, 1)
    A["wrow"] = rounded(WT_COL_W, WT_ROW_H, P.PANEL, P.BORDER, 1)
    A["wrow_sel"] = rounded(WT_COL_W, WT_ROW_H, P.BTN_OFF, P.PURPLE, 2)
    for _, k, word, _ in WT_ACTS:
        A["wact_%s" % k] = button(WT_ACT_W, WT_ACT_H, word, P.BTN_ON, P.BTN_ON_TEXT)
        A["wact_%s_on" % k] = button(WT_ACT_W, WT_ACT_H, word, P.BTN_PRESS, P.BTN_ON_TEXT)
        A["wact_%s_dim" % k] = button(WT_ACT_W, WT_ACT_H, word, P.PANEL_DEEP, P.MUTED)
    A["wt_reload"] = button(140, TOPBTN_H, "RELOAD", P.BTN_OFF, P.TEXT)
    A["wt_reload_on"] = button(140, TOPBTN_H, "RELOAD", P.BTN_PRESS, P.TEXT)
    A["wt_write"] = button(150, TOPBTN_H, "WRITE", P.YELLOW, P.BG)
    A["wt_write_on"] = button(150, TOPBTN_H, "WRITE", "ffe27a", P.BG)
    A["wt_write_dim"] = button(150, TOPBTN_H, "WRITE", P.PANEL_DEEP, P.MUTED)
    A["wt_del_ok"] = button(240, 52, "DELETE", P.BTN_ON, P.BTN_ON_TEXT)
    A["wt_del_ok_on"] = button(240, 52, "DELETE", P.BTN_PRESS, P.BTN_ON_TEXT)
    return A


def wavetables_page():
    """The WAVETABLES page, ON THIS MPC (1.1.5): status, RELOAD, WRITE; CTRL Giant's three user lists of ten (a tap selects a table);
    the actions on the selected table at the right; the DELETE dialog over everything. Text from src/wavetables.inc.c."""
    L = ["[tab WAVETABLES]", art("bg_wavetables", 0, Y0, W, H)]
    L.append(readout(470, WT_STATUS_CY, 900, 32, "wt_status", 24, P.TEXT, when="wt_kind:ok"))
    L.append(readout(470, WT_STATUS_CY, 900, 32, "wt_status_err", 24, P.ERROR, when="wt_kind:err"))
    for g, x in enumerate(WT_COL_X):
        L.append(readout(x + WT_COL_W // 2, WT_HEAD_CY, WT_COL_W, 30, "wt_head%d" % (g + 1), 22, P.MUTED, weight="bold"))
    L.append(readout(WT_ACT_CX, WT_HEAD_CY + 34, WT_ACT_W + 20, 32, "wt_sel_txt", 24, P.TEXT, align="center", weight="bold"))
    L.append(btn(1032, WT_STATUS_CY, 140, TOPBTN_H, "wt_reload", "wt_reload", None, "wt_reload_on"))
    L.append(btn(1186, WT_STATUS_CY, 150, TOPBTN_H, "wt_write", "wt_write", "wt_can_write:yes", "wt_write_on"))
    L.append(btn(1186, WT_STATUS_CY, 150, TOPBTN_H, "noop", "wt_write_dim", "wt_can_write:no"))
    for g, x in enumerate(WT_COL_X):
        for k in range(10):
            w = "w%d%02d_" % (g + 1, k + 1)
            cy = WT_ROW_TOP + WT_ROW_PITCH * k + WT_ROW_H // 2
            for st, img, on in (("empty", "wrow_empty", None), ("used", "wrow", "wrow_sel"), ("sel", "wrow_sel", None)):
                L.append(btn(x + WT_COL_W // 2, cy, WT_COL_W, WT_ROW_H, w + "act", img, w + "st:" + st, on,
                             text=(w + "txt", 23, P.MUTED if st == "empty" else P.TEXT, "left")))
    for key, k, _, cy in WT_ACTS:
        L.append(btn(WT_ACT_CX, cy, WT_ACT_W, WT_ACT_H, key, "wact_" + k, "wt_can_%s:yes" % k, "wact_%s_on" % k))
        L.append(btn(WT_ACT_CX, cy, WT_ACT_W, WT_ACT_H, "noop", "wact_%s_dim" % k, "wt_can_%s:no" % k))
    # DELETE asks first (and says which downloaded presets use the table)
    L.append(btn(W // 2, Y0 + H // 2, W, H, "noop", "dim", "wt_confirm:on"))
    L.append(btn(DLG_X + DLG_W // 2, DLG_Y + DLG_H // 2, DLG_W, DLG_H, "noop", "dlg_panel", "wt_confirm:on"))
    for i in range(3):
        L.append(readout(640, DLG_LINE_CY0 + 30 + 46 * i, 760, 36, "wt_c%d" % (i + 1), 28 if i == 0 else 24, P.TEXT,
                         align="center", weight="bold" if i == 0 else "regular", when="wt_confirm:on"))
    by = DLG_Y + DLG_H - 50
    L.append(btn(640 - 130, by, 200, 52, "wt_c_cancel", "dlg_cancel", "wt_confirm:on", "dlg_cancel_on"))
    L.append(btn(640 + 120, by, 240, 52, "wt_c_ok", "wt_del_ok", "wt_confirm:on", "wt_del_ok_on"))
    L += ask_lines()
    L.append('qlinks "WAVETABLES" = -')
    return L


def account_pictures():
    A = {}
    A["bg_account"] = page_bg()
    A["qr_none"] = Image.new("RGBA", (8, 8), (0, 0, 0, 0))
    A["acc_signin"] = button(260, 60, "SIGN IN", P.BTN_ON, P.BTN_ON_TEXT, px=22)
    A["acc_signin_on"] = button(260, 60, "SIGN IN", P.BTN_PRESS, P.BTN_ON_TEXT, px=22)
    A["acc_yes"] = button(280, 56, "YES, THAT'S ME", P.BTN_ON, P.BTN_ON_TEXT)
    A["acc_yes_on"] = button(280, 56, "YES, THAT'S ME", P.BTN_PRESS, P.BTN_ON_TEXT)
    A["acc_no"] = button(200, 56, "NO", P.BTN_OFF, P.TEXT)
    A["acc_no_on"] = button(200, 56, "NO", P.BTN_PRESS, P.TEXT)
    A["acc_signout"] = button(150, TOPBTN_H, "SIGN OUT", P.BTN_OFF, P.TEXT)
    A["acc_signout_on"] = button(150, TOPBTN_H, "SIGN OUT", P.BTN_PRESS, P.TEXT)
    # uploading (1.1.1)
    A["up_open"] = button(240, TOPBTN_H, "UPLOAD A PRESET", P.BTN_ON, P.BTN_ON_TEXT, px=17)
    A["up_open_on"] = button(240, TOPBTN_H, "UPLOAD A PRESET", P.BTN_PRESS, P.BTN_ON_TEXT, px=17)
    A["up_back"] = button(140, TOPBTN_H, "BACK", P.BTN_OFF, P.TEXT)
    A["up_back_on"] = button(140, TOPBTN_H, "BACK", P.BTN_PRESS, P.TEXT)
    A["up_nopv"] = button(200, TOPBTN_H, "NO PREVIEW", P.BTN_OFF, P.TEXT, px=17)
    A["up_nopv_on"] = button(200, TOPBTN_H, "NO PREVIEW", P.BTN_PRESS, P.TEXT, px=17)
    A["urow"] = rounded(ROW_W, PS_ROW_H, P.PANEL, P.BORDER, 1)
    A["urow_on"] = rounded(ROW_W, PS_ROW_H, P.BTN_OFF, P.PURPLE, 1)
    fw = rounded(UP_FIELD_W, 46, P.PANEL_DEEP, P.BORDER, 1)
    A["field_w"] = fw
    A["field_w_on"] = rounded(UP_FIELD_W, 46, P.BTN_OFF, P.PURPLE, 1)
    for st, fill, ink in (("off", P.PANEL_DEEP, P.MUTED), ("on", P.BTN_OFF, P.TEXT)):
        img = rounded(UP_FIELD_W, 50, fill, P.PURPLE if st == "on" else P.BORDER, 1)
        box = rounded(28, 28, P.PURPLE if st == "on" else P.PANEL, P.MUTED if st == "off" else P.TEXT, 2, r=6)
        img.alpha_composite(box, (14, 11))
        if st == "on":
            d = ImageDraw.Draw(img)
            d.line([(20, 25), (26, 31), (37, 18)], fill=rgba(P.TEXT), width=3)
        text_on(img, "I created this preset and agree to share it", ink, 19, "SemiBold", 0.3, cx=UP_FIELD_W / 2 + 20)
        A["agree_" + st] = img
    A["up_send"] = button(240, 52, "UPLOAD", P.BTN_ON, P.BTN_ON_TEXT, px=20)
    A["up_send_on"] = button(240, 52, "UPLOAD", P.BTN_PRESS, P.BTN_ON_TEXT, px=20)
    A["up_send_dim"] = button(240, 52, "UPLOAD", P.PANEL_DEEP, P.MUTED, px=20)
    for d, sign in (("m", "-"), ("p", "+")):
        for step, v in (("01", "0.1"), ("1", "1"), ("5", "5")):
            A["st_%s%s" % (d, step)] = button(TRIM_BTN_W, TRIM_BTN_H, "%s%s s" % (sign, v), P.BTN_OFF, P.TEXT, px=19)
    A["up_play"] = button(TRIM_MID_W, TRIM_BTN_H, "PLAY", P.BTN_ON, P.BTN_ON_TEXT, px=20)
    A["up_stop"] = button(TRIM_MID_W, TRIM_BTN_H, "STOP", P.YELLOW, P.BG, px=20)
    A["up_use"] = button(TRIM_MID_W, TRIM_BTN_H, "USE", P.BTN_ON, P.BTN_ON_TEXT, px=20)
    A["trim_cancel"] = button(TRIM_MID_W, TRIM_BTN_H, "CANCEL", P.BTN_OFF, P.TEXT, px=20)
    form = page_bg()
    for lab, cy in (("NAME", UP_NAME_CY), ("TYPE", UP_TYPE_CY), ("TABLES", UP_TABS_CY), ("PREVIEW", UP_PV_CY)):
        heading_text(form, lab, 70, cy - Y0)
    A["up_form_bg"] = form
    # the keyboard: a key per letter in each case, digits, and the wide keys
    for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":
        A["key_" + c] = button(KEY_W, KEY_H, c, P.PANEL_ALT, P.TEXT, P.BORDER, px=26)
        if c.isalpha():
            A["key_l" + c] = button(KEY_W, KEY_H, c.lower(), P.PANEL_ALT, P.TEXT, P.BORDER, px=26)
    wide = 2 * KEY_W + (KEY_PITCH - KEY_W)   # two keys and the gap between them
    for k, lab, w, fill, ink in (("space", "SPACE", KB_SPACE_W, P.PANEL_ALT, P.TEXT), ("clear", "CLEAR", wide, P.PANEL_ALT, P.TEXT),
                                 ("cancel", "CANCEL", wide, P.PANEL_ALT, P.TEXT), ("done", "DONE", wide, P.BTN_ON, P.BTN_ON_TEXT)):
        A["key_" + k] = button(w, KEY_H, lab, fill, ink, P.BORDER if fill == P.PANEL_ALT else None, px=20)

    def arrow_key(fill, up):   # Titillium Web has no arrows: drawn
        img = button(KEY_W, KEY_H, "", fill, P.TEXT, P.BORDER if fill == P.PANEL_ALT else None)
        big = img.resize((KEY_W * SS, KEY_H * SS), Image.LANCZOS)
        d = ImageDraw.Draw(big)
        cx, cy, k = KEY_W * SS / 2, KEY_H * SS / 2, SS
        if up:   # SHIFT: an up arrow
            d.polygon([(cx, cy - 14 * k), (cx - 13 * k, cy), (cx - 6 * k, cy), (cx - 6 * k, cy + 13 * k), (cx + 6 * k, cy + 13 * k),
                       (cx + 6 * k, cy), (cx + 13 * k, cy)], fill=rgba(P.TEXT))
        else:    # DELETE: a back arrow
            d.polygon([(cx - 16 * k, cy), (cx - 3 * k, cy - 12 * k), (cx - 3 * k, cy - 5 * k), (cx + 15 * k, cy - 5 * k),
                       (cx + 15 * k, cy + 5 * k), (cx - 3 * k, cy + 5 * k), (cx - 3 * k, cy + 12 * k)], fill=rgba(P.TEXT))
        return big.resize((KEY_W, KEY_H), Image.LANCZOS)
    A["key_back"] = arrow_key(P.PANEL_ALT, False)
    A["key_sh"] = arrow_key(P.PANEL_ALT, True)
    A["key_sh_on"] = arrow_key(P.PURPLE, True)
    A["kb_panel"] = rounded(KB_W, KB_H, P.PANEL, P.PURPLE, 2, r=12)
    qbg = rounded(300, 300, "ffffff", None, r=12)   # a white card behind the QR picture (its own margin is white too)
    A["qr_card"] = qbg
    return A


def heading_text(img, txt, x, cy):
    d = ImageDraw.Draw(img)
    f = font("SemiBold", 15)
    for c in txt:
        d.text((x, cy), c, font=f, fill=rgba(P.MUTED), anchor="lm")
        x += d.textlength(c, font=f) + 1.5
    return x


def triangle(w, h, colour, up):
    img = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    pts = [(0, h * SS), (w * SS / 2, 0), (w * SS, h * SS)] if up else [(0, 0), (w * SS / 2, h * SS), (w * SS, 0)]
    ImageDraw.Draw(img).polygon(pts, fill=rgba(colour))
    return img.resize((w, h), Image.LANCZOS)


def preset_pictures():
    A = {}
    # (1.7.2) the page: the live page's empty panels (tools/gen_page_art.py), the marker strips
    bg = page_bg()
    bg.paste(Image.open(os.path.join(ROOT, ART, "src", "preset_page.png")).convert(bg.mode), LIVE_BOX[:2])
    A["tag_a"], A["tag_b"] = tag_strip(False), tag_strip(True)
    A["tag_wa"], A["tag_wb"] = tag_strip(False, "Watch"), tag_strip(True, "Watch")
    A["bg_presets"] = bg
    A["prow"] = rounded(ROW_W, PS_ROW_H, P.PANEL, P.BORDER, 1)
    # a filter field: a dark box with a caret
    fld = rounded(FIELD_W, FIELD_H, P.PANEL_DEEP, P.BORDER, 1)
    fld.alpha_composite(triangle(12, 7, P.MUTED, False), (FIELD_W - 26, FIELD_H // 2 - 3))
    A["field"] = fld
    fld_on = rounded(FIELD_W, FIELD_H, P.BTN_OFF, P.PURPLE, 1)
    fld_on.alpha_composite(triangle(12, 7, P.TEXT, False), (FIELD_W - 26, FIELD_H // 2 - 3))
    A["field_on"] = fld_on
    A["excl_off"] = button(EXCL_W, FIELD_H, "EXCLUDE CUSTOM WAVETABLES", P.BTN_OFF, P.BTN_OFF_TEXT, px=15)
    A["excl_on"] = button(EXCL_W, FIELD_H, "EXCLUDE CUSTOM WAVETABLES", P.BTN_ON, P.BTN_ON_TEXT, px=15)
    A["excl_press"] = button(EXCL_W, FIELD_H, "EXCLUDE CUSTOM WAVETABLES", P.BTN_PRESS, P.BTN_ON_TEXT, px=15)
    # the sort arrows, and a heading's tap area (see-through)
    A["arr_up"] = triangle(12, 8, P.YELLOW, True)
    A["arr_down"] = triangle(12, 8, P.YELLOW, False)
    A["hit"] = Image.new("RGBA", (8, 8), (0, 0, 0, 1))
    # the preview button: play, stop, loading
    def circle(fill):
        img = Image.new("RGBA", (40 * SS, 40 * SS), (0, 0, 0, 0))
        ImageDraw.Draw(img).ellipse([0, 0, 40 * SS - 1, 40 * SS - 1], fill=rgba(fill))
        return img
    pl = circle(P.PURPLE)
    ImageDraw.Draw(pl).polygon([(15 * SS, 11 * SS), (15 * SS, 29 * SS), (29 * SS, 20 * SS)], fill=rgba(P.TEXT))
    A["pv_play"] = pl.resize((40, 40), Image.LANCZOS)
    pl = circle(P.PURPLE_SOFT)
    ImageDraw.Draw(pl).polygon([(15 * SS, 11 * SS), (15 * SS, 29 * SS), (29 * SS, 20 * SS)], fill=rgba(P.TEXT))
    A["pv_play_on"] = pl.resize((40, 40), Image.LANCZOS)
    st = circle(P.YELLOW)
    ImageDraw.Draw(st).rectangle([13 * SS, 13 * SS, 27 * SS, 27 * SS], fill=rgba(P.BG))
    A["pv_stop"] = st.resize((40, 40), Image.LANCZOS)
    ld = circle(P.BTN_OFF)
    for i in range(3):
        cx = (11 + 9 * i) * SS
        ImageDraw.Draw(ld).ellipse([cx - 2 * SS, 18 * SS, cx + 2 * SS, 22 * SS], fill=rgba(P.TEXT))
    A["pv_loading"] = ld.resize((40, 40), Image.LANCZOS)
    # the TABLES column: the custom wavetable icon with 1, 2 or 3
    for k in (1, 2, 3):
        img = rounded(64, 28, P.PANEL_DEEP, P.PURPLE, 1, r=6)
        big = img.resize((64 * SS, 28 * SS), Image.LANCZOS)
        d = ImageDraw.Draw(big)
        import math
        pts = [((8 + i * 0.5) * SS, (14 - 7 * math.sin(i / 30 * 2 * math.pi)) * SS) for i in range(61)]
        d.line(pts, fill=rgba(P.PURPLE_SOFT), width=2 * SS, joint="curve")
        img = big.resize((64, 28), Image.LANCZOS)
        A["tabs_%d" % k] = text_on(img, str(k), P.TEXT, 18, cx=50, cy=14)
    # the row's button, one per state (gen_params.PSTATES)
    bw, bh = PCOL["btn"][1], 40
    A["pb_download"] = button(bw, bh, "DOWNLOAD", P.BTN_ON, P.BTN_ON_TEXT, px=17)
    A["pb_download_on"] = button(bw, bh, "DOWNLOAD", P.BTN_PRESS, P.BTN_ON_TEXT, px=17)
    A["pb_downloaded"] = button(bw, bh, "DOWNLOADED", P.PANEL_ALT, P.MUTED, px=16)
    A["pb_notinst"] = button(bw, bh, "NOT INSTALLED", P.PANEL_DEEP, P.MUTED, px=15)
    A["pb_needgiant"] = button(bw, bh, "NEEDS GIANT 1.7.1", P.PANEL_DEEP, P.MUTED, px=13)
    A["pb_missing"] = button(bw, bh, "TABLES MISSING", P.PANEL_DEEP, P.ERROR, px=15)
    A["pb_busy"] = button(bw, bh, "DOWNLOADING", P.BTN_OFF, P.TEXT, outline=P.PURPLE, px=15)
    # page arrows
    def chevron(fill, left):
        img = rounded(56, 40, fill)
        big = img.resize((56 * SS, 40 * SS), Image.LANCZOS)
        d = ImageDraw.Draw(big)
        pts = [(32, 12), (22, 20), (32, 28)] if left else [(24, 12), (34, 20), (24, 28)]
        d.line([(x * SS, y * SS) for x, y in pts], fill=rgba(P.TEXT), width=3 * SS, joint="curve")
        return big.resize((56, 40), Image.LANCZOS)
    A["nav_prev"], A["nav_prev_on"] = chevron(P.BTN_OFF, True), chevron(P.BTN_PRESS, True)
    A["nav_next"], A["nav_next_on"] = chevron(P.BTN_OFF, False), chevron(P.BTN_PRESS, False)
    # the picker: the page dimmed, a panel; its cells
    A["pk_panel"] = rounded(PK_W, PK_H, P.PANEL, P.PURPLE, 2, r=12)
    A["cell_off"] = rounded(PK_CELL_W, PK_CELL_H, P.PANEL_ALT, P.BORDER, 1)
    A["cell_on"] = rounded(PK_CELL_W, PK_CELL_H, P.PURPLE, None)
    A["cell_press"] = rounded(PK_CELL_W, PK_CELL_H, P.BTN_PRESS, None)
    A["pick_close"] = button(160, 46, "CLOSE", P.BTN_OFF, P.TEXT)
    A["pick_close_on"] = button(160, 46, "CLOSE", P.BTN_PRESS, P.TEXT)
    return A


def icons():
    """The plugin icons; None for a source that isn't here (the committed picture is kept)."""
    A = {}
    for key, rel in ICON_SRC.items():
        src = os.path.join(MPC, rel)
        if not os.path.exists(src):
            A["icon_" + key] = None
            continue
        im = Image.open(src).convert("RGBA")
        if im.width < im.height * 1.5:                        # (1.7.3) a square one: in the middle, not stretched
            sq = Image.new("RGBA", (round(im.height * ICON_W / ICON_H), im.height))
            sq.paste(im, ((sq.width - im.width) // 2, 0))
            im = sq
        im = im.resize((ICON_W * SS, ICON_H * SS), Image.LANCZOS)
        mask = Image.new("L", im.size, 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, im.width - 1, im.height - 1], 6 * SS, fill=255)
        im.putalpha(mask)
        A["icon_" + key] = im.resize((ICON_W, ICON_H), Image.LANCZOS)
    for key, txt in ICON_TEXT.items():
        img = rounded(ICON_W, ICON_H, P.PANEL_DEEP, P.MUTED, 2, r=6)
        A["icon_" + key] = text_on(img, txt, P.TEXT, 22 if len(txt) <= 4 else 15, spacing=2 if len(txt) <= 4 else 1)
    # the PRESETS page's small ones (a placeholder drawn at its own size, so its letters stay sharp)
    for key in list(A):
        k = key[5:]
        if k in ICON_TEXT:
            img = rounded(SICON_W, SICON_H, P.PANEL_DEEP, P.MUTED, 1, r=4)
            A[key + "_s"] = text_on(img, ICON_TEXT[k], P.TEXT, 12 if len(ICON_TEXT[k]) <= 4 else 9, spacing=1)
        elif A[key] is not None:
            A[key + "_s"] = A[key].resize((SICON_W, SICON_H), Image.LANCZOS)
        else:
            A[key + "_s"] = None
    return A


# ---------------------------------------------------------------- the layout

def readout(cx, cy, w, h, key, size, colour, align="left", weight="regular", when=None):
    return ('readout box=0 w=%d h=%d cx=%d cy=%d label="" key=%s tsize=%d tweight=%s tcolor=%s talign=%s tpad=0%s'
            % (w, h, cx, cy, key, size, weight, colour, align, " when=" + when if when else ""))


def btn(cx, cy, w, h, key, img, when=None, img_on=None, text=None):
    """A tap button. text=(param, size, colour, align): the button draws that parameter's text itself, with the platform's own tap
    area over it: ONE component for the picture, the text and the tap. (1.0.4 laid a readout and a second, see-through button with
    the same key over a field: two components on one key fall out of step as MPC's toggles, and taps were lost; device, 1.0.4.)"""
    t = ""
    if text:
        t = " get=%s tsize=%d tcolor=%s talign=%s" % text
    if key in FLASH and not text and img != "hit":
        # (1.2.4, the user: a tap must show) the engine lights "<key>_fl" for a moment after a tap: the button's picture (normal,
        # lit) under a tap area with the same when=, so the light is the engine's, never MPC's toggle state
        # (a display strip, as CTRL DJ's lights: a picture can't take when=; frame 0 normal, the others lit -- a strip must be
        # taller than wide, so a wide button has more frames)
        LIT.add(img)
        wh = " when=" + when if when else ""
        return ('meter cx=%d cy=%d w=%d h=%d key=%s_fl strip=%s/%s_fl.png frames=%d%s\n' % (cx, cy, w, h, key, ART, img, flash_frames(w, h), wh)
                + btn(cx, cy, w, h, key, "hit", when))
    # (1.2.3, the user: two looks only, no pressed look) img_on is always img: MPC's buttons are toggle switches, and when the
    # wrapper's "back to 0" after a tap was late or missed, a pressed picture stayed lit (BETA looked on while off; device, 1.2.1)
    return ('button cx=%d cy=%d label="" key=%s img=%s/%s.png img_on=%s/%s.png w=%d h=%d%s%s'
            % (cx, cy, key, ART, img, ART, img, w, h, t, " when=" + when if when else ""))


FLASH = set(G.FLASH + G.FLASH_2)   # (1.2.4) buttons lit for a moment when tapped (tools/gen_params.py FLASH)
LIT = set()            # the pictures they need a lit copy of (filled by btn(), drawn by lit())


def flash_frames(w, h):
    return max(2, w // h + 2)


def lit(img):
    """A button's lit look (1.2.4): brighter, toward white, its shape (alpha) kept."""
    im = img.convert("RGBA")
    rgb = Image.blend(im.convert("RGB"), Image.new("RGB", im.size, (255, 255, 255)), 0.35)
    out = rgb.convert("RGBA")
    out.putalpha(im.getchannel("A"))
    return out


def flash_strip(img):
    """The strip of a button that lights when tapped: frame 0 its picture, every other frame its lit look."""
    w, h = img.size
    n = flash_frames(w, h)
    out = Image.new("RGBA", (w, h * n), (0, 0, 0, 0))
    out.paste(img.convert("RGBA"), (0, 0))
    lt = lit(img)
    for k in range(1, n):
        out.paste(lt, (0, h * k))
    return out


def state_button(cx, cy, w, h, key, state_key, frames):
    """(1.2.3) A button whose look is the engine's: a picture following state_key (one frame per option, e.g. off / on, hidden /
    shown) with one always-there tap area over it (no when=, so it can't be left hidden or lit by MPC). The engine ignores a tap
    that can't act (a hidden UPDATE ALL, REFRESH while busy)."""
    return ['picture x=%d y=%d w=%d h=%d key=%s files="%s"' % (cx - w // 2, cy - h // 2, w, h, state_key,
                                                                ",".join("%s/%s.png" % (ART, f) for f in frames)),
            btn(cx, cy, w, h, key, "hit")]


def art(name, x, y, w, h, when=None):
    return "art file=%s/%s.png x=%d y=%d w=%d h=%d%s" % (ART, name, x, y, w, h, " when=" + when if when else "")


def build():
    V = G.version()
    L = ["# generated by tools/gen_layout.py -- edit that, not this file",
         "theme_bg=%s" % P.BG, "theme_panel=%s" % P.PANEL, "theme_line=%s" % P.BORDER, "theme_ink=%s" % P.TEXT,
         "theme_ink_dim=%s" % P.MUTED, "theme_ink_faint=%s" % P.MUTED, "theme_accent=%s" % P.PURPLE, "theme_accent_hi=%s" % P.PURPLE_SOFT,
         "theme_lcd=%s" % P.PANEL_DEEP, "theme_box=%s" % P.PANEL_DEEP, "theme_seg_active=%s" % P.BTN_ON,
         "theme_seg_inactive=%s" % P.BTN_OFF, "theme_seg_active_tx=%s" % P.BTN_ON_TEXT, "theme_btn_on=%s" % P.BTN_PRESS,
         "art_css=skin.css"]

    L += presets_page()
    L += account_page()        # (1.1.7) UPLOAD right after PRESETS: the two share the PRESETS tab (TAB_GROUPS, tools/skin_post.py)
    L += wavetables_page()

    # ------------------------------------------------ PLUGINS
    L += ["[tab PLUGINS]", art("bg_plugins", 0, Y0, W, H)]
    L.append(readout(24 + STATUS_W // 2, STATUS_CY, STATUS_W, 32, "status", 26, P.TEXT, when="st_kind:ok"))
    L.append(readout(24 + STATUS_W // 2, STATUS_CY, STATUS_W, 32, "status_err", 26, P.ERROR, when="st_kind:err"))
    L.append('picture x=24 y=%d w=640 h=6 key=prog files="%s"' % (PROG_Y, ",".join("%s/prog_%02d.png" % (ART, i) for i in range(G.PROG_FRAMES))))
    # (1.1.8, the user) BETA, left of REFRESH, off by default: on, the rows offer beta versions (ending in 1-9) too
    # (1.2.3) each a picture the engine sets (two frames) under one tap area: BETA off / on, REFRESH dimmed while busy / ready,
    # UPDATE ALL and APPLY hidden / shown (they used to be when= buttons: REFRESH was sometimes left hidden, BETA left lit)
    L += state_button(745, TOPBTN_CY, 110, TOPBTN_H, "beta", "beta_st", ("top_beta_off", "top_beta_on"))
    L += state_button(880, TOPBTN_CY, 140, TOPBTN_H, "refresh", "refresh_vis", ("top_refresh_dim", "top_refresh"))
    L += state_button(1032, TOPBTN_CY, 150, TOPBTN_H, "update_all", "updall_vis", ("blank", "top_updall"))
    L += state_button(1186, TOPBTN_CY, 140, TOPBTN_H, "apply", "apply_vis", ("blank", "top_apply"))
    for r in range(1, G.PAGE_ROWS + 1):   # (1.6.1) rows 8-10 are never drawn: the pages show 7
        k = "r%d_" % r
        t = ROW_TOP + ROW_PITCH * (r - 1)
        c = t + ROW_H // 2
        L.append(art("row", ROW_X, t, ROW_W, ROW_H, k + "vis:on"))
        for ic in G.ICONS[1:]:
            L.append(art("icon_" + ic, COL["icon"], c - ICON_H // 2, ICON_W, ICON_H, "%sicon:%s" % (k, ic)))
        nx, nw = COL["name"]
        L.append(readout(nx + nw // 2, c, nw, 36, k + "name", 32, P.TEXT, weight="bold"))
        dx, dw = COL["desc"]
        L.append(readout(dx + dw // 2, c - 13, dw, 26, k + "desc1", 22, P.MUTED))
        L.append(readout(dx + dw // 2, c + 13, dw, 26, k + "desc2", 22, P.MUTED))
        for i, ch in enumerate("abc"):   # (1.2.6) a longer description: three lines (the engine blanks the set not used)
            L.append(readout(dx + dw // 2, c - 19 + 19 * i, dw, 20, k + "d3" + ch, 19, P.MUTED))   # (1.6.1: 19 apart, 19 px: 7 rows)
        tx, tw = COL["type"]
        L.append(readout(tx + tw // 2, c, tw, 28, k + "type", 22, P.TEXT))
        vx, vw = COL["ver"]
        L.append(readout(vx + vw // 2, c, vw, 30, k + "ver", 26, P.TEXT))
        bx, bw = COL["btn"]
        for st, img, on in (("install", "btn_install", "btn_install_on"), ("update", "btn_update", "btn_update_on"),
                            ("installed", "btn_installed", None), ("q_install", "btn_queued", "btn_queued_on"),
                            ("q_update", "btn_queued", "btn_queued_on"), ("unavailable", "btn_unavailable", None)):
            L.append(btn(bx, c, bw, ROW_BTN_H, k + "act" if on else "noop", img, "%sstate:%s" % (k, st), on))
        # (1.1.9, the user) REMOVE an installed plugin (not CTRL Manager itself): queued for APPLY; lit (REMOVING) until tapped again
        rx, rw = COL["rm"]
        L.append(btn(rx, c, rw, ROW_BTN_H, k + "rm", "btn_remove", k + "rm_st:off", "btn_remove_press"))
        L.append(btn(rx, c, rw, ROW_BTN_H, k + "rm", "btn_removing", k + "rm_st:on", "btn_remove_press"))
    # (1.6.1, the user) the pages, as the PRESETS page's footer
    L.append(readout(640, PS_FOOT_CY, 260, 30, "pl_page", 24, P.MUTED, align="center"))
    L.append(btn(470, PS_FOOT_CY, 56, 40, "pl_prev", "nav_prev", "pl_prev_vis:on", "nav_prev_on"))
    L.append(btn(810, PS_FOOT_CY, 56, 40, "pl_next", "nav_next", "pl_next_vis:on", "nav_next_on"))
    # the APPLY dialog, over everything (the engine blanks the rows and the top bar while it is open)
    L.append(btn(W // 2, Y0 + H // 2, W, H, "noop", "dim", "confirm:on"))
    L.append(btn(DLG_X + DLG_W // 2, DLG_Y + DLG_H // 2, DLG_W, DLG_H, "noop", "dlg_panel", "c_live:restart"))
    L.append(btn(DLG_X + DLG_W // 2, DLG_Y + DLG_H // 2, DLG_W, DLG_H, "noop", "dlg_panel_live", "c_live:live"))
    L += ask_panels()
    for i in range(1, G.CONFIRM_LINES + 1):
        L.append(readout(640, DLG_LINE_CY0 + DLG_LINE_PITCH * (i - 1), 700, 34, "c_l%d" % i, 28, P.TEXT, align="center", when="confirm:on"))
    by = DLG_Y + DLG_H - 50
    for st in ("restart", "live"):
        L.append(btn(640 - 130, by, 200, 52, "confirm_cancel", "dlg_cancel", "c_live:" + st, "dlg_cancel_on"))
    L.append(btn(640 + 120, by, 240, 52, "confirm_ok", "dlg_ok", "c_live:restart", "dlg_ok_on"))
    L.append(btn(640 + 120, by, 240, 52, "confirm_ok", "dlg_ok_live", "c_live:live", "dlg_ok_live_on"))
    L += ask_buttons() + watch_strips()
    L.append('qlinks "PLUGINS" = -')


    # ------------------------------------------------ UTILITY (1.1.4: the user's text, and the file locations with CHANGE; 1.3.1: was ABOUT)
    L += ["[tab UTILITY]", art("bg_about", 0, Y0, W, H)]
    L.append('text cx=640 cy=157 label="VERSION %s" size=1.6 weight=600 spacing=1 color=%s' % (V, P.MUTED))
    for i, cy in enumerate(ABOUT_LOC_CY):
        k = ("pv", "ps", "pl")[i]
        L.append(readout(ABOUT_PATH_X + ABOUT_PATH_W // 2, cy, ABOUT_PATH_W, 30, "loc_%s_txt" % k, ABOUT_VALUE_PX, P.TEXT))
        L.append(btn(ABOUT_CHG_CX, cy, ABOUT_CHG_W, ABOUT_CHG_H, "loc_%s_btn" % k, "loc_change", None, "loc_change_on"))
    L.append(readout(ABOUT_PATH_X + ABOUT_PATH_W // 2, ABOUT_SKIN_CY, ABOUT_PATH_W, 30, "dskin_txt", ABOUT_VALUE_PX, P.TEXT))
    L.append(readout(640, ABOUT_SKIN_MSG_CY, ABOUT_BOX_W, 26, "dskin_msg", 18, P.MUTED, align="center"))
    L.append(btn(ABOUT_CHG_CX, ABOUT_SKIN_CY, ABOUT_CHG_W, ABOUT_CHG_H, "dskin_btn", "loc_change", None, "loc_change_on"))
    L += picker_lines() + ask_lines()
    L.append('qlinks "UTILITY" = -')
    return "\n".join(L) + "\n"


ASK_LINES = 5


def ask_panels():
    """(1.7.5) the question about the launcher tile, and (1.7.6) how adding it goes"""
    return [btn(DLG_X + DLG_W // 2, DLG_Y + DLG_H // 2, DLG_W, DLG_H, "noop", "dlg_panel_" + st, "c_live:" + st) for st in ("ask", "msg")]


def ask_buttons():
    by = DLG_Y + DLG_H - 50
    return [btn(640 - 130, by, 200, 52, "confirm_cancel", "dlg_notnow", "c_live:ask", "dlg_notnow_on"),
            btn(640 + 120, by, 240, 52, "confirm_ok", "dlg_yes", "c_live:ask", "dlg_yes_on"),
            btn(640, by, 240, 52, "confirm_cancel", "dlg_ok_live", "c_live:msg", "dlg_ok_live_on")]


def watch_strips():
    """(1.7.6) the marker strips of a tab the plugin doesn't paint: they only tell it that its screen is open (src/live/live_theme.h kWatch*).
    Last on the page, so no dialog covers them"""
    T, x, y = LIVE, LIVE["kWatchX"], LIVE["kWatchY"] + Y0
    return ["meter cx=%d cy=%d w=%d h=%d key=tag strip=%s/tag_w%s.png frames=64" % (tx + T["kTagW"] // 2, ty + T["kTagH"] // 2, T["kTagW"], T["kTagH"], ART, t)
            for t, tx, ty in (("a", x + T["kTagAX"], y + T["kTagAY"]), ("b", x + T["kWatchW"] - T["kTagBDX"], y + T["kWatchH"] - T["kTagBDY"]))]


def ask_lines():
    """(1.7.6, the user: at once, on whichever tab shows, every time the plugin opens) all of it, for a tab without the APPLY dialog"""
    L = [btn(W // 2, Y0 + H // 2, W, H, "noop", "dim", "c_live:" + st) for st in ("ask", "msg")] + ask_panels()
    L += [readout(640, DLG_LINE_CY0 + DLG_LINE_PITCH * (i - 1), 700, 34, "c_l%d" % i, 28, P.TEXT, align="center", when="c_live:msg") for i in range(1, ASK_LINES + 1)]
    return L + ask_buttons() + watch_strips()


def live_numbers():
    """the plain numbers of src/live/live_theme.h: where the live page and its marker strips stand, their colours"""
    t = open(os.path.join(ROOT, "src", "live", "live_theme.h"), encoding="utf-8").read()
    return {k: int(v, 0) for k, v in re.findall(r"constexpr (?:int|uint32_t) (k\w+) = (\w+);", t)}


LIVE = live_numbers()
LIVE_BOX = tuple(LIVE["kPreset" + k] for k in "XYWH")
# MPC's touch pad over the live page (tools/skin_post.py touch_pad(); its touches: src/bpage.inc.c bp_set())
TOUCH_PAD = {"page": "PRESETS", "box": LIVE_BOX, "x": "pr_tx", "y": "pr_ty"}


def tag_strip(reversed_, name="Preset"):
    """a marker strip: 64 frames, frame n = instance n (src/live/overlay.cpp decodeTag())"""
    T, rgb = LIVE, lambda v: ((v >> 16) & 255, (v >> 8) & 255, v & 255)
    cell, w, h = T["kTagCell"], T["kTagW"], T["kTagH"]
    bit1, bit0 = ("kTagBit1", "kTagBit0") if name == "Preset" else ("kWatchBit1", "kWatchBit0")
    sw = [rgb(T["k%sSw%d" % (name, i)]) for i in range(4)]
    out = Image.new("RGB", (w, h * 64))
    d = ImageDraw.Draw(out)
    for n in range(64):
        bits = [(n >> (5 - i)) & 1 for i in range(6)]
        cells = (sw[::-1] if reversed_ else sw) + [rgb(T[bit1] if b else T[bit0]) for b in bits + [sum(bits) & 1]] + [sw[3 if reversed_ else 0]]
        for k, c in enumerate(cells):
            d.rectangle((k * cell, n * h, k * cell + cell - 1, n * h + h - 1), fill=c)
    return out


def presets_page():
    """(1.7.2, the user) the PRESETS page in CTRL Giant's style: the plugin draws it over MPC's screen (src/live/, src/bpage_draw.h) and
    takes its touches from one pad over it (src/bpage.inc.c). MPC's own page is its empty panels and the two marker strips."""
    x, y, w, h = LIVE_BOX
    T = LIVE
    L = ["[tab PRESETS]", art("bg_presets", 0, Y0, W, H)]
    for t, tx, ty in (("a", x + T["kTagAX"], y + T["kTagAY"]), ("b", x + w - T["kTagBDX"], y + h - T["kTagBDY"])):
        L.append("meter cx=%d cy=%d w=%d h=%d key=tag strip=%s/tag_%s.png frames=64" % (tx + T["kTagW"] // 2, ty + Y0 + T["kTagH"] // 2,
                                                                                     T["kTagW"], T["kTagH"], ART, t))
    L.append('qlinks "PRESETS" = -')
    return L


def picker_lines():
    """The picker (PLUGIN, TYPE, ARTIST filters; an upload's TYPE): over everything, on any page that can open it."""
    L = []
    L.append(btn(W // 2, Y0 + H // 2, W, H, "pick_close", "dim", "pick:on"))   # a tap outside the panel closes it
    L.append(btn(PK_X + PK_W // 2, PK_Y + PK_H // 2, PK_W, PK_H, "noop", "pk_panel", "pick:on"))
    L.append(readout(640, PK_Y + 40, 600, 40, "pick_title", 34, P.TEXT, align="center", weight="bold", when="pick:on"))
    for i in range(G.PICK_CELLS):
        k = "pk%d_" % (i + 1)
        cx, cy = PK_COLS[i % 3], PK_CY0 + PK_PITCH * (i // 3)
        # one button per state, only one of them shown at a time, each drawing the cell's text
        L.append(btn(cx, cy, PK_CELL_W, PK_CELL_H, k + "act", "cell_off", k + "state:off", "cell_press", text=(k + "txt", 25, P.TEXT, "center")))
        L.append(btn(cx, cy, PK_CELL_W, PK_CELL_H, k + "act", "cell_on", k + "state:on", "cell_press", text=(k + "txt", 25, P.TEXT, "center")))
    fy = PK_Y + PK_H - 46
    L.append(btn(560, fy, 56, 40, "pick_prev", "nav_prev", "pick_prev_vis:on", "nav_prev_on"))
    L.append(btn(640, fy, 56, 40, "pick_next", "nav_next", "pick_next_vis:on", "nav_next_on"))
    L.append(btn(1040, fy, 160, 46, "pick_close", "pick_close", "pick:on", "pick_close_on"))
    return L


def account_page():
    """The UPLOAD page (was ACCOUNT until 1.1.4, the user's call): signed out (SIGN IN), signing in (the QR picture, the code, where to type it), "Is this
    you?", signed in (who, uploads left, MY PRESETS, SIGN OUT). Everything is switched by acc_state; text comes from the engine."""
    L = ["[tab UPLOAD]", art("bg_account", 0, Y0, W, H)]
    L.append(readout(640, 120, 1100, 32, "acc_status", 26, P.TEXT, align="center", when="acc_kind:ok"))
    L.append(readout(640, 120, 1100, 32, "acc_status_err", 26, P.ERROR, align="center", when="acc_kind:err"))
    # signed out
    L.append(readout(640, 250, 1100, 36, "acc_intro", 30, P.TEXT, align="center", when="acc_state:out"))
    L.append(btn(640, 360, 260, 60, "acc_signin", "acc_signin", "acc_state:out", "acc_signin_on"))
    # signing in: the QR picture on a white card, the code and where to type it
    L.append(art("qr_card", 168 - 18, 210 - 18, 300, 300, "acc_state:pairing"))
    L.append('picture x=168 y=210 w=264 h=264 key=qr files="%s"' % ",".join(["%s/qr_none.png" % ART] + ["%s/qr/q%02d.png" % (ART, i) for i in range(100)]))
    L.append(readout(820, 250, 700, 34, "acc_link", 26, P.TEXT, align="center", when="acc_state:pairing"))
    L.append(readout(820, 350, 700, 110, "acc_code", 96, P.YELLOW, align="center", weight="bold", when="acc_state:pairing"))
    L.append(readout(820, 440, 700, 30, "acc_wait", 24, P.MUTED, align="center", when="acc_state:pairing"))
    L.append(btn(820, 530, 200, 52, "acc_cancel", "dlg_cancel", "acc_state:pairing", "dlg_cancel_on"))
    # "is this you?"
    L.append(readout(640, 300, 1100, 44, "acc_who", 36, P.TEXT, align="center", weight="bold", when="acc_state:confirm"))
    L.append(btn(500, 420, 280, 56, "acc_yes", "acc_yes", "acc_state:confirm", "acc_yes_on"))
    L.append(btn(790, 420, 200, 56, "acc_no", "acc_no", "acc_state:confirm", "acc_no_on"))
    # signed in
    L.append(readout(640, 180, 1100, 40, "acc_who", 34, P.TEXT, align="center", weight="bold", when="acc_state:in"))
    L.append(readout(640, 220, 1100, 30, "acc_left", 24, P.MUTED, align="center", when="acc_state:in"))
    L.append(btn(1020, 270, 140, TOPBTN_H, "acc_refresh", "top_refresh", "acc_state:in", "top_refresh_on"))
    L.append(btn(1176, 270, 150, TOPBTN_H, "acc_signout", "acc_signout", "acc_state:in", "acc_signout_on"))
    L.append(readout(24 + 150, 270, 300, 28, "acc_head", 22, P.MUTED, weight="bold", when="acc_state:in"))
    # MY PRESETS rows, the bottom one first (1.1.4): a row's picture reaches 34 px above it (shadow_skin.py baked_rect: a readout's
    # label room), so a row drawn after the one above it covered that row's bottom edge (device, 1.1.3); now the upper row is on top
    for r in range(G.ACC_ROWS, 0, -1):
        k = "m%d_" % r
        t = 304 + 60 * (r - 1)
        c = t + PS_ROW_H // 2
        L.append(art("prow", ROW_X, t, ROW_W, PS_ROW_H, k + "vis:on"))
        L.append(readout(40 + 210, c, 420, 34, k + "name", 30, P.TEXT, weight="bold", when=k + "vis:on"))
        L.append(readout(480 + 110, c, 220, 30, k + "plugin", 24, P.MUTED, when=k + "vis:on"))
        L.append(readout(720 + 260, c, 520, 30, k + "status", 24, P.TEXT, when=k + "vis:on"))
    L.append(readout(640, 680, 600, 30, "acc_more", 24, P.MUTED, align="center", when="acc_state:in"))
    L.append(btn(810, 270, 240, TOPBTN_H, "up_open", "up_open", "acc_state:in", "up_open_on"))   # (clear of REFRESH, 950..1090)
    L += upload_lines()
    L += picker_lines()
    L += keyboard_lines()
    L += ask_lines()
    L.append('qlinks "UPLOAD" = -')
    return L


def upload_lines():
    """Uploading: the preset list, the form, the WAV list, the preview's start point; on the UPLOAD tab, switched
    by acc_state 4-7 and page-qualified options (hidden / no / yes), so nothing shows on another page."""
    L = []
    # the lists: the presets (up_pick), the WAVs (up_wav)
    for st in ("up_pick", "up_wav"):
        L.append(readout(500, 170, 900, 34, "up_title", 28, P.TEXT, weight="bold", when="acc_state:" + st))
        L.append(btn(1176, 170, 140, TOPBTN_H, "up_back", "up_back", "acc_state:" + st, "up_back_on"))
    L.append(btn(1020, 170, 200, TOPBTN_H, "up_nopv", "up_nopv", "acc_state:up_wav", "up_nopv_on"))
    for r in range(1, G.UP_ROWS + 1):
        k = "u%d_" % r
        c = 214 + PS_ROW_PITCH * (r - 1) + PS_ROW_H // 2
        L.append(btn(640, c, ROW_W, PS_ROW_H, k + "act", "urow", k + "vis:on", "urow_on", text=(k + "txt", 27, P.TEXT, "left")))
    L.append(readout(640, PS_FOOT_CY, 260, 30, "up_page_txt", 24, P.MUTED, align="center", when="up_next_vis:on"))
    L.append(btn(470, PS_FOOT_CY, 56, 40, "up_prev", "nav_prev", "up_prev_vis:on", "nav_prev_on"))
    L.append(btn(810, PS_FOOT_CY, 56, 40, "up_next", "nav_next", "up_next_vis:on", "nav_next_on"))
    # the form
    L.append(art("up_form_bg", 0, Y0, W, H, "acc_state:up_form"))
    fx = 280 + UP_FIELD_W // 2
    L.append(readout(fx, UP_FILE_CY, UP_FIELD_W, 30, "up_file", 24, P.MUTED, when="acc_state:up_form"))
    L.append(btn(fx, UP_NAME_CY, UP_FIELD_W, 46, "up_name", "field_w", "acc_state:up_form", "field_w_on", text=("up_name_txt", 28, P.TEXT, "left")))
    L.append(btn(fx, UP_TYPE_CY, UP_FIELD_W, 46, "up_type", "field_w", "up_hastype:yes", "field_w_on", text=("up_type_txt", 28, P.TEXT, "left")))
    L.append(readout(fx, UP_TYPE_CY, UP_FIELD_W - 24, 30, "up_type_txt", 26, P.MUTED, when="up_hastype:no"))
    L.append(readout(fx + 120, UP_TABS_CY, UP_FIELD_W + 240, 30, "up_tabs_txt", 25, P.TEXT, when="acc_state:up_form"))
    L.append(btn(fx, UP_PV_CY, UP_FIELD_W, 46, "up_pv", "field_w", "acc_state:up_form", "field_w_on", text=("up_pv_txt", 26, P.TEXT, "left")))
    L.append(btn(fx, UP_AGREE_CY, UP_FIELD_W, 50, "up_agree", "agree_off", "up_agree_st:no"))
    L.append(btn(fx, UP_AGREE_CY, UP_FIELD_W, 50, "up_agree", "agree_on", "up_agree_st:yes"))
    L.append(btn(500, UP_SEND_CY, 200, 52, "up_cancel", "dlg_cancel", "acc_state:up_form", "dlg_cancel_on"))
    L.append(btn(780, UP_SEND_CY, 240, 52, "up_send", "up_send", "up_can:yes", "up_send_on"))
    L.append(btn(780, UP_SEND_CY, 240, 52, "up_send", "up_send_dim", "up_can:no"))
    # the preview's START and END (the user's layout, 2026-11-27): START on the left, END on the right, each with a 2 x 3 grid
    # (-0.1 | +0.1, -1 | +1, -5 | +5); the length and MAX 10 s in the middle over PLAY, STOP, USE; CANCEL centred below
    L.append(readout(640, 165, 1000, 36, "up_wav_txt", 30, P.TEXT, align="center", weight="bold", when="acc_state:up_trim"))
    for side, cx in (("st", TRIM_L_CX), ("en", TRIM_R_CX)):
        L.append(readout(cx, TRIM_TIME_CY, 300, 40, "up_start_txt" if side == "st" else "up_end_txt", 32, P.YELLOW, align="center",
                         weight="bold", when="acc_state:up_trim"))
        for ri, step in enumerate(("01", "1", "5")):
            for ci, d in enumerate("mp"):
                k = "up_%s_%s%s" % (side, d, step)
                L.append(btn(cx + (ci * 2 - 1) * (TRIM_BTN_W + 10) // 2, TRIM_ROW0 + TRIM_PITCH * ri, TRIM_BTN_W, TRIM_BTN_H, k,
                             "st_%s%s" % (d, step), "acc_state:up_trim"))
    L.append(readout(640, TRIM_TIME_CY, 300, 40, "up_len_txt", 28, P.TEXT, align="center", when="acc_state:up_trim"))
    for ri, (k, img) in enumerate((("up_play", "up_play"), ("up_stop", "up_stop"), ("up_use", "up_use"))):
        L.append(btn(640, TRIM_ROW0 + TRIM_PITCH * ri, TRIM_MID_W, TRIM_BTN_H, k, img, "acc_state:up_trim"))
    L.append(btn(640, TRIM_ROW0 + TRIM_PITCH * 3 + 20, TRIM_MID_W, TRIM_BTN_H, "up_trim_cancel", "trim_cancel", "acc_state:up_trim"))
    return L


def keyboard_lines():
    """The keyboard (the upload's NAME): letters (SHIFT for one capital), digits, SPACE, DELETE, CLEAR, DONE; over everything."""
    L = [btn(W // 2, Y0 + H // 2, W, H, "noop", "dim", "kb:on"),
         btn(W // 2, KB_Y + KB_H // 2, KB_W, KB_H, "noop", "kb_panel", "kb:on"),
         readout(640, KB_Y + 44, 960, 50, "kb_text", 44, P.TEXT, align="center", weight="bold", when="kb:on")]
    # one 10-column grid (the user's layout, 2026-11-27): digits; QWERTYUIOP; ASDFGHJKL and DELETE; SHIFT under A, ZXCVBNM, CLEAR
    # (two keys wide); CANCEL under SHIFT and Z, the space bar centred, DONE under CLEAR. No pressed pictures: a key swapped for
    # its other case while pressed (the one-letter SHIFT) kept its lit picture (device, 1.1.1).
    col = lambda i, n=1: KB_X0 + KEY_PITCH * i + (n * KEY_PITCH - (KEY_PITCH - KEY_W)) // 2   # noqa: E731  (centre of n keys from i)
    wide = 2 * KEY_W + (KEY_PITCH - KEY_W)
    y0 = KB_Y + 120
    rows = [("1234567890", 0), ("QWERTYUIOP", 0), ("ASDFGHJKL", 0), ("ZXCVBNM", 1)]
    for ri, (row, first) in enumerate(rows):
        cy = y0 + 72 * ri
        for i, c in enumerate(row):
            cx = col(first + i)
            if c.isdigit():
                L.append(btn(cx, cy, KEY_W, KEY_H, "kb_" + c, "key_" + c, "kb:on"))
            else:
                L.append(btn(cx, cy, KEY_W, KEY_H, "kb_" + c, "key_l" + c, "kb_shift:lower"))
                L.append(btn(cx, cy, KEY_W, KEY_H, "kb_" + c, "key_" + c, "kb_shift:upper"))
    L.append(btn(col(9), y0 + 72 * 2, KEY_W, KEY_H, "kb_back", "key_back", "kb:on"))
    L.append(btn(col(0), y0 + 72 * 3, KEY_W, KEY_H, "kb_sh", "key_sh", "kb_shift:lower"))
    L.append(btn(col(0), y0 + 72 * 3, KEY_W, KEY_H, "kb_sh", "key_sh_on", "kb_shift:upper"))
    L.append(btn(col(8, 2), y0 + 72 * 3, wide, KEY_H, "kb_clear", "key_clear", "kb:on"))
    cy = y0 + 72 * 4
    L.append(btn(col(0, 2), cy, wide, KEY_H, "kb_cancel", "key_cancel", "kb:on"))
    L.append(btn(col(2, 6), cy, KB_SPACE_W, KEY_H, "kb_space", "key_space", "kb:on"))
    L.append(btn(col(8, 2), cy, wide, KEY_H, "kb_done", "key_done", "kb:on"))
    return L


def css():
    return ("/* generated by tools/gen_layout.py from tools/palette.py -- edit those, not this file. */\n"
            ".text { fill: #%s; font-family: 'Titillium Web'; }\n"
            ".frame-rule { display: none; }\n"
            ":root { --sheen: 0; --shadow: none; }\n"
            ".seg-sheen, .button-sheen { display: none; }\n"
            ".box { stroke: none; rx: %dpx; ry: %dpx; }\n") % (P.TEXT, P.BTN_RADIUS, P.BTN_RADIUS)


OVERLAY_TEXT = ("c_live:msg", "pick:on", "confirm:on", "kb:on", "wt_confirm:on")
IMPLIES = {r"m\d+_vis:on": "acc_state:in",                 # a MY PRESETS row shows only signed in
           r"u\d+_vis:on": "acc_state:up_list",            # an upload list row: the preset or WAV list page only
           r"up_(hastype|agree_st|can):(no|yes)": "acc_state:up_form",   # page-qualified options (hidden off the form)
           r"up_playing:(no|yes)": "acc_state:up_trim"}


def text_over_buttons(layout):
    """Text drawn over a button takes its taps, even blank (device, 1.0.4-1.0.8: the picker's title over TYPE and ARTIST, the
    sign-in code over SIGN IN). A readout comes above everything listed before it on its page, so: no readout may overlap an
    earlier button unless their when= conditions can't both hold (the same parameter, different options). Returns the clashes."""
    import shlex
    bad, tab, seen = [], None, []
    for line in layout.splitlines():
        if line.startswith("[tab"):
            tab, seen = line, []
            continue
        kind = line.split(" ", 1)[0]
        if kind not in ("readout", "button"):
            continue
        a = dict(x.split("=", 1) for x in shlex.split(line)[1:] if "=" in x)
        cx, cy, w, h = (int(float(a[k])) for k in ("cx", "cy", "w", "h"))
        r, when = (cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2), a.get("when")
        if kind == "button":
            seen.append((a.get("key"), r, when))
            continue
        for key, b, bw in seen:
            if when in OVERLAY_TEXT:   # an open overlay's own text: its dimmed layer already blocks the page beneath
                continue
            imp = lambda c: next((v for pat, v in IMPLIES.items() if c and re.fullmatch(pat, c)), c)   # noqa: E731
            excl = lambda x, y: bool(x and y and x.split(":")[0] == y.split(":")[0] and x != y)   # noqa: E731
            if excl(when, bw) or excl(imp(when), imp(bw)):   # they can't both be shown
                continue
            if r[0] < b[2] and b[0] < r[2] and r[1] < b[3] and b[1] < r[3]:
                bad.append("%s: text %s (when=%s) over the button %s (when=%s)" % (tab, a.get("key"), when, key, bw))
    return bad


def main():
    check = "--check" in sys.argv
    clashes = text_over_buttons(build())
    if clashes:
        sys.exit("text over buttons (it would take their taps):\n  " + "\n  ".join(clashes))
    outs = {OUT: build().encode(), CSS: css().encode()}
    pics = dict(list(pictures().items()) + list(icons().items()))
    for name in sorted(LIT):   # (1.2.4) the strips of the buttons that light when tapped
        pics[name + "_fl"] = flash_strip(pics[name])
    for name, img in pics.items():
        if img is not None:
            outs[os.path.join(ROOT, ART, name + ".png")] = png_bytes(img)
    if check:
        bad = [os.path.relpath(p, ROOT) for p, b in outs.items() if not os.path.exists(p) or open(p, "rb").read() != b]
        if bad:
            sys.exit("%s out of date (run tools/gen_layout.py)" % ", ".join(bad))
        print("layout.conf, skin.css, art/ up to date")
        return
    os.makedirs(os.path.join(ROOT, ART), exist_ok=True)
    for p, b in outs.items():
        if not os.path.exists(p) or open(p, "rb").read() != b:
            open(p, "wb").write(b)
    print("wrote layout.conf, skin.css, %d pictures" % (len(outs) - 2))


if __name__ == "__main__":
    main()
