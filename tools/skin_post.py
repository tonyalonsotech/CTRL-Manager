#!/usr/bin/env python3
"""Post-process CTRL Manager's built skin (vst.json "skin_post": the platform runs `python3 tools/skin_post.py <skin dir>` after
building the skin; a non-zero exit fails the build).

  (1.1.7, the user) tab groups: gen_layout.py TAB_GROUPS's pages share one function key as its sub-tabs (Akai's fnKeySubIndex; each
  press of the key steps to the next page of the group), named after the group: the PRESETS tab is the presets list, pressed again
  the UPLOAD page. CTRL Giant's tab_groups() (its tools/skin_post.py, 1.5.1), with the Q-Link maps following.

    tools/skin_post.py "<skin dir>"     (the folder that holds "Plugin Skins/TUI.json")
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_layout as G  # noqa: E402


def tab_groups(tui, skin_dir):
    """gen_layout TAB_GROUPS: a group's pages share one function key as its sub-tabs (up to 8 a key), named after the group. The pages
    keep their order; the Q-Link maps (Tab = key + 1, SubTab = sub-tab + 1) follow. Returns the number of keys."""
    groups = getattr(G, "TAB_GROUPS", ())
    owner = {page: (name, i) for name, pages in groups for i, page in enumerate(pages)}
    tabs = tui["pageData"]["tabs"]
    names = [t["tabName"] for t in tabs]
    for name, pages in groups:
        if len(pages) > 8:
            sys.exit("skin_post: tab group %s has %d pages (MPC: 8 at most)" % (name, len(pages)))
        idx = [names.index(p) if p in names else sys.exit("skin_post: tab group %s: no page %s" % (name, p)) for p in pages]
        if idx != list(range(idx[0], idx[0] + len(idx))):
            sys.exit("skin_post: tab group %s: its pages must be next to each other, in order" % name)
    where, key, last = {}, -1, None           # old (Tab, SubTab) -> new
    for t in tabs:
        g = owner.get(t["tabName"])
        if g is None or g[1] == 0 or last != g[0]:
            key += 1
        sub = g[1] if g else 0
        last = g[0] if g else None
        where[(t["fnKeyIndex"] + 1, t["fnKeySubIndex"] + 1)] = (key + 1, sub + 1)
        t["fnKeyIndex"], t["fnKeySubIndex"] = key, sub
        if g:
            t["tabName"] = g[0]
    for f in ("Q-Links.json", "Q-Links - 8by1.json"):
        p = os.path.join(skin_dir, f)
        if not os.path.exists(p):
            continue
        q = json.load(open(p, encoding="utf-8"))
        for m in q["Screen Mode Q-Links"]["map"]:
            m["Tab"], m["SubTab"] = where[(m["Tab"], m["SubTab"])]
        json.dump(q, open(p, "w", encoding="utf-8"), indent=1)
    return key + 1


TOUCH_IMG = "sh_touch.png"


def touch_pad(tui, skin_dir):
    """(1.7.2, CTRL Hymn's) an MPC touch pad (XYPad) over the PRESETS page, its X and Y written to two parameters (gen_layout TOUCH_PAD); its
    puck a clear picture. Just above the page's background."""
    from PIL import Image
    spec = G.TOUCH_PAD
    Image.new("RGBA", (2, 2), (0, 0, 0, 0)).save(os.path.join(skin_dir, TOUCH_IMG))
    keys = [p["key"] for p in json.load(open(os.path.join(G.ROOT, "params.json"), encoding="utf-8"))["params"]]
    byname = {d["key"]: d for d in tui["pageData"]["componentDefinitions"]["localComponentDefinitions"]}
    tab = next((t for t in tui["pageData"]["tabs"] if t["tabName"] == spec["page"]), None)
    if tab is None:
        sys.exit("skin_post: no page %s" % spec["page"])
    page = tab["componentDefinition"] if "componentDefinition" in tab else byname[tab["componentName"]]["value"]
    comps = page["componentsData"]
    at = next((i + 1 for i, c in enumerate(comps) if c["componentData"].get("name") == "Background"), 0)
    comps.insert(at, {
        "version": 2,
        "componentData": {"version": 1, "name": "touch", "type": "XYPad",
                          "data": {"version": 1, "xPositionHandle": "Parameter %d" % keys.index(spec["x"]),
                                   "yPositionHandle": "Parameter %d" % keys.index(spec["y"]), "image": TOUCH_IMG}},
        "handle remapping": {"version": 1, "map": []},
        "bounds": {"version": 2, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always",
                   "boundsType": "Absolute", "bounds": "%d %d %d %d" % tuple(spec["box"]), "additionalInvalidatingHandles": []}})


def main():
    ps = os.path.join(sys.argv[1], "Plugin Skins")
    path = os.path.join(ps, "TUI.json")
    tui = json.load(open(path, encoding="utf-8"))
    touch_pad(tui, ps)
    keys = tab_groups(tui, ps)
    open(path, "w", encoding="utf-8").write(json.dumps(tui, separators=(",", ":")))
    print("skin_post: %d pages on %d function keys" % (len(tui["pageData"]["tabs"]), keys))


if __name__ == "__main__":
    main()
