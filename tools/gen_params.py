#!/usr/bin/env python3
"""Generate params.json (the plugin's parameters) and src/version.h (the plugin's own version text, from vst.json).

    tools/gen_params.py           write both
    tools/gen_params.py --check   exit 1 if either is out of date

CTRL Manager's parameters are its screen, as in the Plugin Manager: tap buttons (triggers), the text the page shows (readouts:
"display": "string") and the states its pictures switch on (option lists). The engine (src/manager.c) computes every value; "live"
marks the ones it changes by itself. The order here is the VST parameter index: once released, only append (params.lock).
Run tools/gen_layout.py after a change here, and after every version bump (vst.json), then build."""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "params.json")
VER_H = os.path.join(ROOT, "src", "version.h")

ROWS = 10             # PLUGINS rows (src/manager.c ROWS, tools/gen_layout.py; 1.2.8: 7, for CTRL Hymn and CTRL MultiBand; 1.3.8: 8, CTRL Ogre; 1.4.1: 9, CTRL Mini; 1.5.2: 10, CTRL Ultra)
PAGE_ROWS = 7         # (1.6.1, the user) PLUGINS rows shown on one page (src/manager.c PAGE_ROWS); rows 8-10 stay as parameters
ROWS_1 = 6            # the rows before 1.2.8: row 7's parameters are appended at the end (params.lock)
CONFIRM_LINES = 6     # item lines in the APPLY dialog (src/manager.c CONFIRM_LINES)
PROG_FRAMES = 21      # the progress bar's pictures (src/manager.c PROG_FRAMES)
ICONS = ["none", "giant", "mixbus", "duck", "manager", "generic", "dj", "hymn", "multiband", "ogre", "mini", "ultra", "brick", "eq", "wave", "1776", "deres", "lama", "space", "wide", "peak", "deck", "deckroute", "tile"]   # (1.6.1: "brick", "eq"; 1.6.2: "wave"; 1.6.5: 1776, deres, lama, space, wide; 1.7.0: peak, deck, deckroute) src/manager.c icon_index() ("dj": 1.2.5, "hymn", "multiband": 1.2.8, appended)
STATES = ["none", "install", "update", "installed", "q_install", "q_update", "unavailable"]         # src/manager.c row_state()
OFFON = ["off", "on"]
# the PRESETS page (src/presets.inc.c)
PS_ROWS = 8           # rows per page (PS_ROWS)
PICK_CELLS = 18       # the picker's cells (PICK_CELLS), 3 x 6
PSTATES = ["none", "download", "downloaded", "not_installed", "needs_giant", "tables_missing", "busy"]   # ps_row_state()
PV = ["none", "play", "stop", "loading"]
TABS = ["none", "t1", "t2", "t3"]
SORTIND = ["none", "up", "down"]
HEADS = ["name", "artist", "plugin", "type", "tables", "rel"]
# the UPLOAD page (was ACCOUNT; src/account.inc.c)
ACC_ROWS = 6          # MY PRESETS rows (ACC_ROWS)
ACC_STATES = ["out", "pairing", "confirm", "in", "up_pick", "up_form", "up_wav", "up_trim"]   # 4-7: uploading (1.1.1)
UP_ROWS = 8           # upload lists' rows (src/upload.inc.c UP_ROWS)
KEYS = list("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
WT_ST = ["hidden", "empty", "used", "sel"]
# (1.2.4, the user: a tap must show) the buttons that light briefly when tapped: the engine lights "<key>_fl" ~180 ms on a tap
# (src/manager.c flash), the layout draws them as a picture (normal, lit) under a tap area (tools/gen_layout.py btn())
TRIM_KEYS = ["up_%s_%s%s" % (side, d, st) for side in ("st", "en") for st in ("01", "1", "5") for d in "mp"]
FLASH = (["ps_refresh", "ps_prev", "ps_next", "pick_prev", "pick_next", "pick_close", "confirm_ok", "confirm_cancel",
          "acc_signin", "acc_cancel", "acc_yes", "acc_no", "acc_refresh", "acc_signout",
          "up_open", "up_back", "up_nopv", "up_prev", "up_next", "up_cancel", "up_send"] + TRIM_KEYS +
         ["up_play", "up_stop", "up_use", "up_trim_cancel",
          "wt_reload", "wt_write", "wt_up", "wt_down", "wt_to1", "wt_to2", "wt_to3", "wt_del", "wt_c_ok", "wt_c_cancel"] +
         ["kb_" + c for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"] +
         ["kb_space", "kb_sh", "kb_back", "kb_clear", "kb_done", "kb_cancel"])
FLASH_2 = ["pl_prev", "pl_next"]   # (1.6.1) lit when tapped too; their "_fl" parameters appended at the end   # (1.1.5) a WAVETABLES slot (src/wavetables.inc.c wt_get)


def version():
    v = json.load(open(os.path.join(ROOT, "vst.json")))["version"]
    return "%d.%d.%d" % (v // 1000, v // 100 % 10, v // 10 % 10)


def trigger(key, name):
    return {"key": key, "name": name, "type": "trigger", "momentary": True}


def readout(key, name):
    return {"key": key, "name": name, "type": "readout", "display": "string", "live": True}


def options(key, name, opts):
    return {"key": key, "name": name, "options": list(opts), "live": True}


def params():
    P = [trigger("noop", "Nothing"),   # parameter 0: the wrapper holds it for MPC's STOP toggle, so it does nothing
         readout("status", "Status"), readout("status_err", "Status error"), options("st_kind", "Status kind", ["ok", "err"]),
         options("prog", "Progress", ["p%02d" % i for i in range(PROG_FRAMES)]),
         trigger("refresh", "Refresh"), trigger("update_all", "Update all"), trigger("apply", "Apply"),
         options("refresh_vis", "Refresh shown", OFFON), options("updall_vis", "Update all shown", OFFON),
         options("apply_vis", "Apply shown", OFFON),
         options("confirm", "Apply dialog", OFFON), trigger("confirm_ok", "Apply OK"), trigger("confirm_cancel", "Apply cancel")]
    P += [readout("c_l%d" % i, "Apply line %d" % i) for i in range(1, CONFIRM_LINES + 1)]
    for r in range(1, ROWS_1 + 1):
        P += row_params(r)
    # ---- PRESETS (appended: the indices above stay as they were)
    P += [readout("ps_status", "Presets status"), readout("ps_status_err", "Presets error"),
          options("ps_kind", "Presets status kind", ["ok", "err"]), options("ps_bar", "Presets bar shown", OFFON),
          trigger("ps_refresh", "Presets refresh"),
          trigger("f_plugin_btn", "Plugin filter"), trigger("f_type_btn", "Type filter"), trigger("f_artist_btn", "Artist filter"),
          readout("f_plugin_txt", "Plugin filter text"), readout("f_type_txt", "Type filter text"),
          readout("f_artist_txt", "Artist filter text"),
          trigger("excl_btn", "Exclude custom tables"), options("excl", "Exclude custom tables on", ["hidden", "off", "on"])]
    P += [options("h_" + h, "Sort %s shown" % h, SORTIND) for h in HEADS]
    P += [trigger("s_" + h, "Sort by %s" % h) for h in HEADS]
    for r in range(1, PS_ROWS + 1):
        k = "p%d_" % r
        P += [options(k + "vis", "Preset %d shown" % r, OFFON), options(k + "icon", "Preset %d icon" % r, ICONS),
              readout(k + "name", "Preset %d name" % r), readout(k + "artist", "Preset %d artist" % r),
              readout(k + "plugin", "Preset %d plugin" % r), readout(k + "type", "Preset %d type" % r),
              options(k + "tabs", "Preset %d tables" % r, TABS), readout(k + "rel", "Preset %d released" % r),
              options(k + "state", "Preset %d state" % r, PSTATES), trigger(k + "act", "Preset %d button" % r),
              options(k + "pv", "Preset %d preview" % r, PV), trigger(k + "pvbtn", "Preset %d play" % r)]
    P += [trigger("ps_prev", "Presets page back"), trigger("ps_next", "Presets page on"),
          options("ps_prev_vis", "Page back shown", OFFON), options("ps_next_vis", "Page on shown", OFFON),
          readout("ps_page", "Presets page"),
          options("pick", "Picker shown", OFFON), readout("pick_title", "Picker title")]
    for c in range(1, PICK_CELLS + 1):
        k = "pk%d_" % c
        P += [options(k + "state", "Pick %d state" % c, ["hidden", "off", "on"]), readout(k + "txt", "Pick %d text" % c),
              trigger(k + "act", "Pick %d" % c)]
    P += [trigger("pick_prev", "Picker back"), trigger("pick_next", "Picker on"), trigger("pick_close", "Picker close"),
          options("pick_prev_vis", "Picker back shown", OFFON), options("pick_next_vis", "Picker on shown", OFFON)]
    # ---- ACCOUNT (1.0.7, appended)
    P += [options("acc_state", "Account state", ACC_STATES), options("acc_kind", "Account status kind", ["ok", "err"]),
          readout("acc_status", "Account status"), readout("acc_status_err", "Account error"),
          options("qr", "Sign-in QR", ["none"] + ["q%02d" % i for i in range(100)]),
          readout("acc_code", "Sign-in code"), readout("acc_link", "Sign-in where"), readout("acc_wait", "Sign-in waiting"),
          readout("acc_who", "Signed in as"), readout("acc_left", "Uploads left"), readout("acc_more", "More presets"),
          readout("acc_intro", "Sign-in note"), readout("acc_head", "My presets heading"),
          trigger("acc_signin", "Sign in"), trigger("acc_cancel", "Sign-in cancel"), trigger("acc_yes", "It is me"),
          trigger("acc_no", "Not me"), trigger("acc_signout", "Sign out"), trigger("acc_refresh", "Account refresh")]
    for r in range(1, ACC_ROWS + 1):
        k = "m%d_" % r
        P += [options(k + "vis", "My preset %d shown" % r, OFFON), readout(k + "name", "My preset %d name" % r),
              readout(k + "plugin", "My preset %d plugin" % r), readout(k + "status", "My preset %d status" % r)]
    # ---- uploading (1.1.1, appended)
    HNY = ["hidden", "no", "yes"]
    P += [trigger(t, n) for t, n in (("up_open", "Upload a preset"), ("up_back", "Upload back"), ("up_cancel", "Upload cancel"),
                                     ("up_prev", "Upload list back"), ("up_next", "Upload list on"), ("up_name", "Upload name"),
                                     ("up_type", "Upload type"), ("up_pv", "Upload preview"), ("up_nopv", "Upload no preview"),
                                     ("up_agree", "Upload agree"), ("up_st_m1", "Start -1 s"), ("up_st_m01", "Start -0.1 s"),
                                     ("up_st_p01", "Start +0.1 s"), ("up_st_p1", "Start +1 s"), ("up_play", "Preview play"),
                                     ("up_use", "Use preview"), ("up_send", "Upload"))]
    P += [readout(k, n) for k, n in (("up_title", "Upload title"), ("up_file", "Upload file"), ("up_name_txt", "Upload name text"),
                                     ("up_type_txt", "Upload type text"), ("up_tabs_txt", "Upload tables"), ("up_pv_txt", "Upload preview text"),
                                     ("up_wav_txt", "Preview file"), ("up_start_txt", "Preview start"), ("up_page_txt", "Upload page"),
                                     ("kb_text", "Typed text"))]
    P += [options("up_hastype", "Upload has type", HNY), options("up_agree_st", "Upload agreed", HNY), options("up_can", "Upload ready", HNY),
          options("up_playing", "Preview playing", HNY), options("up_prev_vis", "Upload back shown", OFFON),
          options("up_next_vis", "Upload on shown", OFFON), options("kb", "Keyboard shown", OFFON),
          options("kb_shift", "Keyboard case", ["hidden", "lower", "upper"])]
    for r in range(1, UP_ROWS + 1):
        k = "u%d_" % r
        P += [options(k + "vis", "Upload row %d shown" % r, OFFON), readout(k + "txt", "Upload row %d" % r), trigger(k + "act", "Upload row %d tap" % r)]
    P += [trigger("kb_" + c, "Key %s" % c) for c in KEYS]
    P += [trigger("kb_" + k, n) for k, n in (("space", "Key space"), ("sh", "Key shift"), ("back", "Key back"), ("clear", "Key clear"),
                                             ("done", "Key done"))]
    P += [trigger("kb_cancel", "Key cancel")]   # (1.1.2, appended)
    # (1.1.3, appended) the trim page: START and END by 0.1, 1 and 5 s, STOP, CANCEL, the END and length texts
    P += [trigger("up_st_m5", "Start -5 s"), trigger("up_st_p5", "Start +5 s")]
    P += [trigger("up_en_%s%s" % (d, s_), "End %s%s s" % ("-" if d == "m" else "+", v)) for d in "mp" for s_, v in (("01", "0.1"), ("1", "1"), ("5", "5"))]
    P += [trigger("up_stop", "Preview stop"), trigger("up_trim_cancel", "Trim cancel"),
          readout("up_end_txt", "Preview end"), readout("up_len_txt", "Preview length")]
    # (1.1.4, appended) the ABOUT page's file locations: CHANGE (opens the drive picker) and the folder used, each
    P += [trigger("loc_%s_btn" % k, "%s location" % n) for k, n in (("pv", "Previews"), ("ps", "Presets"), ("pl", "Plugins"))]
    P += [readout("loc_%s_txt" % k, "%s folder" % n) for k, n in (("pv", "Previews"), ("ps", "Presets"), ("pl", "Plugins"))]
    # (1.1.5, appended) the WAVETABLES page, ON THIS MPC (src/wavetables.inc.c): CTRL Giant's three user lists of ten
    HNY = ["hidden", "no", "yes"]
    P += [trigger("wt_" + k, n) for k, n in (("reload", "Tables reload"), ("write", "Tables write"), ("up", "Table up"),
                                             ("down", "Table down"), ("to1", "Table to USER 1"), ("to2", "Table to USER 2"),
                                             ("to3", "Table to USER 3"), ("del", "Table delete"), ("c_ok", "Delete OK"),
                                             ("c_cancel", "Delete cancel"))]
    P += [readout("wt_" + k, n) for k, n in (("status", "Tables status"), ("status_err", "Tables error"), ("head1", "USER 1 heading"),
                                             ("head2", "USER 2 heading"), ("head3", "USER 3 heading"), ("sel_txt", "Selected table"),
                                             ("c1", "Delete line 1"), ("c2", "Delete line 2"), ("c3", "Delete line 3"))]
    P += [options("wt_kind", "Tables status kind", ["ok", "err"]), options("wt_confirm", "Delete dialog", OFFON)]
    P += [options("wt_can_" + k, "Table %s shown" % n, HNY) for k, n in (("up", "up"), ("dn", "down"), ("1", "to 1"), ("2", "to 2"),
                                                                         ("3", "to 3"), ("del", "delete"), ("write", "write"))]
    for g in range(1, 4):
        for k in range(1, 11):
            w = "w%d%02d_" % (g, k)
            P += [options(w + "st", "USER %d-%d state" % (g, k), WT_ST), readout(w + "txt", "USER %d-%d name" % (g, k)),
                  trigger(w + "act", "USER %d-%d tap" % (g, k))]
    # (1.1.8, appended) the PLUGINS page's BETA: beta versions (ending in 1-9) offered too
    P += [trigger("beta", "Beta versions"), options("beta_st", "Beta versions on", OFFON)]
    # (1.1.9, appended) REMOVE on each PLUGINS row: hidden (not installed, or CTRL Manager), off, on (queued for APPLY)
    for r in range(1, ROWS_1 + 1):
        P += [trigger("r%d_rm" % r, "Row %d remove" % r), options("r%d_rm_st" % r, "Row %d remove queued" % r, ["hidden", "off", "on"])]
    # (1.2.4, appended) a tapped button's light (FLASH)
    P += [options(k + "_fl", "%s lit" % k, OFFON) for k in FLASH]
    # (1.2.6, appended) a PLUGINS row's description in three lines when it is longer than two (src/manager.c desc_line)
    for r in range(1, ROWS_1 + 1):
        P += [readout("r%d_d3%s" % (r, c), "Row %d text 3%s" % (r, c)) for c in "abc"]
    # (1.2.7, appended) the ABOUT page's Default Plugin Skin: CHANGE, the skin, what applying it did
    P += [trigger("dskin_btn", "Default plugin skin"), readout("dskin_txt", "Default plugin skin name"),
          readout("dskin_msg", "Default plugin skin result")]
    # (1.2.8, appended) the PLUGINS page's rows after ROWS_1, each with every row parameter above, in the same order
    for r in range(ROWS_1 + 1, ROWS + 1):
        P += row_params(r)
        P += [trigger("r%d_rm" % r, "Row %d remove" % r), options("r%d_rm_st" % r, "Row %d remove queued" % r, ["hidden", "off", "on"])]
        P += [readout("r%d_d3%s" % (r, c), "Row %d text 3%s" % (r, c)) for c in "abc"]
    # (1.6.1, appended) the PLUGINS page's pages: PAGE_ROWS rows each, back / on and "Page x of y", as the PRESETS page
    P += [trigger("pl_prev", "Plugins page back"), trigger("pl_next", "Plugins page on"),
          options("pl_prev_vis", "Plugins page back shown", OFFON), options("pl_next_vis", "Plugins page on shown", OFFON),
          readout("pl_page", "Plugins page")]
    P += [options(k + "_fl", "%s lit" % k, OFFON) for k in FLASH_2]
    # (1.7.2, appended) the PRESETS page in CTRL Giant's style, drawn live (src/live/): the instance number its marker strips show, the touch pad
    P += [{"key": "tag", "name": "Page Tag", "min": 0.0, "max": 1.0, "default": 0.0, "live": True}]
    P += [{"key": k, "name": n, "min": 0.0, "max": 1.0, "default": 0.0, "dynamic_display": True} for k, n in (("pr_tx", "Preset X"), ("pr_ty", "Preset Y"))]
    # (1.7.3, appended) which APPLY dialog: MPC restarts, or (only the launcher tile queued) it does not
    P += [options("c_live", "Apply dialog kind", ["off", "live", "restart", "ask", "msg"])]   # (1.7.5: "ask", the question about the launcher tile)
    return P


def row_params(r):
    k = "r%d_" % r
    return [options(k + "vis", "Row %d shown" % r, OFFON), options(k + "icon", "Row %d icon" % r, ICONS),
            readout(k + "name", "Row %d name" % r), readout(k + "desc1", "Row %d text 1" % r), readout(k + "desc2", "Row %d text 2" % r),
            readout(k + "type", "Row %d type" % r), readout(k + "ver", "Row %d version" % r),
            options(k + "state", "Row %d state" % r, STATES), trigger(k + "act", "Row %d button" % r)]


def triggers_h(P):
    """(1.2.4) src/triggers.h: every tap button's key, sorted (src/manager.c: a lone "off" from an out-of-step button is a tap;
    the light after a tap)."""
    keys = sorted(p["key"] for p in P if p.get("type") == "trigger")
    texts = sorted(p["key"] for p in P if p.get("type") == "readout")
    return ("/* generated by tools/gen_params.py from its parameter list -- edit that, not this file */\n#pragma once\n"
            "static const char *const TRIGGERS[] = {\n" + "".join('    "%s",\n' % k for k in keys) + "};\n"
            "#define NTRIGGERS %d\n" % len(keys) +
            "/* (1.7.6) every text's key, sorted: blanked under the question about the tile */\nstatic const char *const READOUTS[] = {\n" +
            "".join('    "%s",\n' % k for k in texts) + "};\n#define NREADOUTS %d\n" % len(texts))


def outputs():
    pj = json.dumps({"name": "CTRL Manager", "params": params()}, indent=1) + "\n"
    vh = ("/* generated by tools/gen_params.py from vst.json -- edit those, not this file */\n"
          "#pragma once\n#define CTRLM_VERSION_TEXT \"%s\"\n" % version())
    return {OUT: pj, VER_H: vh, os.path.join(ROOT, "src", "triggers.h"): triggers_h(params())}


def main():
    outs = outputs()
    if "--check" in sys.argv:
        bad = [os.path.relpath(p, ROOT) for p, t in outs.items() if not os.path.exists(p) or open(p, encoding="utf-8").read() != t]
        if bad:
            sys.exit("%s out of date (run tools/gen_params.py)" % ", ".join(bad))
        print("params.json, src/version.h, src/triggers.h up to date (%d params)" % len(params()))
        return
    for p, t in outs.items():
        open(p, "w", encoding="utf-8", newline="\n").write(t)
    print("wrote params.json, src/version.h (%d params)" % len(params()))


if __name__ == "__main__":
    main()
