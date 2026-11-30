"""CTRL Manager's colours, in one place: the website's (tonyalonso.tech /wiki/plugins/styles/main.css :root), not the other CTRL plugins' purple.
CTRL Manager looks like the website it browses. tools/gen_layout.py writes
them into layout.conf (theme_*), skin.css and every picture it draws, so change a colour here, then rerun tools/gen_layout.py."""

BG = "0b121f"          # --bg-dark: the page
PANEL = "111927"       # --panel-main: list rows, panels
PANEL_ALT = "1a2332"   # --panel-alt: the column headings, alternate rows
PANEL_DEEP = "0f1724"  # --panel-deep: wells (the progress bar), disabled buttons
PURPLE = "b44be1"      # --purple: buttons, the selected row
PURPLE_SOFT = "d28cf0" # --purple-soft: highlights
YELLOW = "ffd23f"      # --yellow: the accent (UPDATE, the sort arrow, the sign-in code)
TEXT = "ffffff"        # --text
MUTED = "a4b1cd"       # --muted: secondary text
BORDER = "4b2869"      # --border-soft (#b44be1 at 38 %) flattened onto BG, for pictures drawn without alpha
ERROR = "ff8f8f"       # the site's error text (presets.css)
OK = "7fd6a8"          # a finished step

# buttons keep the other CTRL plugins' shape and behaviour (rounded, flat, no gradient or shadow), in the site's colours
BTN_RADIUS = 8
BTN_ON = PURPLE        # a trigger button, or an action that can be taken
BTN_ON_TEXT = TEXT
BTN_OFF = "3e2359"     # a dimmed button (PURPLE 30 % over BG)
BTN_OFF_TEXT = MUTED
BTN_PRESS = PURPLE_SOFT


def rgb(hexstr):
    return tuple(int(hexstr[i:i + 2], 16) for i in (0, 2, 4))
