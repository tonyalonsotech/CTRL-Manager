# CTRL Manager

An MPC plugin (MPC One, Live, X, Force: Gen 1 and Gen 2), built on [mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins).

<!-- PluginTemplate: this README is both the template's guide and the new plugin's README. new_plugin.sh fills in the
{{...}} names; replace this comment and "Making the plugin" with the plugin's own description once it is written. -->

## Starting a new plugin (in PluginTemplate)

```
cd /home/ubuntu/Projects/MPC/PluginTemplate
./new_plugin.sh "CTRL Echo" CtEc
```

This makes `../CTRL Echo/` in the house style, already working with the CTRL standard controls (below), fills in the names, generates its files, runs the tests and makes the first git commit. The second argument
is the plugin's **UID**: 4 letters or digits, different for every plugin and never changed once released. The MPC and the
installer recognise a plugin by its UID, so a new plugin with another one's UID would replace that plugin on the device.
`new_plugin.sh` refuses UIDs it has already handed out (CTRL MixBus's `DjUS` included).

Optional arguments: vendor (default `CTRL`) and GitHub owner (default `tonyalonsotech`).
It derives the rest: `CTRL Echo` gets the repo and zip name `CTRL-Echo`, catalog id `ctrl-echo` and library `ctrl_echo.so`.

## The CTRL standard controls (every effect has them)

On the first page, MAIN:

| Column | Controls, top to bottom | Behaves like CTRL MixBus |
|---|---|---|
| far left | IN and OUT meters with their dB numbers | IN after the input gain, OUT at the plugin's output |
| first column (Q-Link bank A: IN GAIN, BASS FREQ, -, OUTPUT) | IN GAIN, BASS FREQ, BASS WIDTH ON/OFF (a tap switch, no Q-Link), OUTPUT | -inf..+24 dB (0 dB at 0.70); bass mono below 40..400 Hz, off at Init; output -inf..+12 dB (0 dB at 0.80) |
| second and third columns (banks B, C) | the plugin's own, up to four each | more go on a second page |

The OUTPUT knob sits at the bottom of the first column, but in the sound it is still the last stage (after the plugin's own).

The code is the CTRL house library in `src/ctrl/` (CTRL MixBus's own DSP, renamed `ctrl_*`): `ctrl_simple` (gain, and the
phase, width and balance stages for when a plugin wants them), `ctrl_bassmono`, `ctrl_taper` (knob ranges and their
on-screen text), `ctrl_meter`, `ctrl_readout`. Init (the defaults) leaves the sound untouched.

## The house style (keep these the same in every plugin)

| What | Where |
|---|---|
| Colours | `tools/palette.py`, the only place colours are set |
| Knobs | `art/knob_strip.png` (value ring), `art/knob_center_strip.png` (centre-origin ring for controls whose middle is "nothing", an EQ band or a pan: a dot at 12 o'clock, an arc growing left or right of it; `tools/gen_knob_center.py`) and `art/knob_plain_strip.png` (no ring), drawn at radius 35 |
| Meters | `art/meter*.png`, 3 dB LED steps with the red clip border (`tools/gen_meter_strip.py`), always the IN and OUT pair at the far left of a page |
| dB numbers | `art/readout_*.png` under each meter pair (`tools/gen_readout_strip.py`, Titillium Web) |
| Page layout | `tools/gen_layout.py`: up to three columns, each one a Q-Link bank of four controls stacked top to bottom |
| Switches | `SW` parameters named `_on`, drawn as rounded square tap buttons reading ON (`art/switch_*.png`, `tools/gen_switch_art.py`; since 2026-11-12): a tap turns it on or off; on (bright, white letters) = the stage works, off (dimmed) = bypassed; labelled "... ON/OFF". Touchscreen only: never on a Q-Link ("-" in its place in the page's `qlinks` line) |
| Control names | The page draws each knob's and switch's name itself (`knob()` / `switch()` in `tools/gen_layout.py`: `ns=0` plus a `text` line, Titillium Web SemiBold, where MPC's own label was), saying only what the control does ("THRESHOLD"). MPC's own label would show the VST parameter's name ("Comp Thresh"); that stays the parameter's name, for MPC's Q-Link and automation lists and the OLED screens, so make it stand on its own. House rule since 2026-11-11 (from CTRL Giant) |
| Q-Link rings | MPC rings the Q-Link column in use (layout `qlink_bounds=column`); `tools/skin_post.py` sizes each ring around its knobs with their names and value readouts (`tools/qlink_rings.py`; `gen_layout.py` `QLINK_RING_FULL`, `RING_EXTRA` to add e.g. a column's button grid). MPC draws the ring over everything, open menus included (since 2026-11-13, from CTRL Giant) |
| Q-Links follow the buttons | A tap on a button, option button or menu field selects its column's Q-Link bank, as a touch on a knob does (MPC's "Q-Link" tap action pointed at the column's first Q-Link control). `tools/qlink_follow.py`, from `tools/skin_post.py`: a control belongs to the nearest Q-Link column whose knobs stand left of it (or up to 120 px right of it, for controls centred under a knob); `gen_layout.py` `QLINK_BUTTONS` fixes a page where that picks wrong, `QLINK_FOLLOW_OFF` turns a page off (since 2026-11-13, from CTRL MixBus 2.1.5) |
| Page pictures | optional: 1280 x 628 backgrounds with the panels and titles, as in `docs/style/` (CTRL MixBus's pages, for reference) |

If you change the style itself, do it here in PluginTemplate first, then copy the changed files into each plugin.

## Making the plugin

1. **Parameters:** `src/engine/params.def`. Add yours where it says "the plugin's own parameters", in the order they sit on
   the screen. Keep the standard ones. Once released, only add new parameters at the end of the list; never reorder or
   rename one.
2. **Sound:** `src/engine/plugin.c`. Add your stages to the stage list between `S_BASS` and `S_OUT`, and a case for each
   to `apply()`, `reset_stage()`, `run_dsp()` and `fmt()`. The bass width stage shows the pattern for a stage with an
   ON/OFF switch (a click-free true bypass).
3. **Pages:** `tools/gen_layout.py` `build()`: fill the second and third columns and give them titles (and add its keys to the page's
   `qlinks` line), then `python3 tools/gen_params.py && python3 tools/gen_layout.py`.
4. **Tests:** `tests/test_engine.c`, then `tests/run_tests.sh`.
5. **Build for the MPC:** `tools/build_device.sh` (Docker). The first build writes `params.lock`; commit it.
6. **Words:** `ABOUT.txt` (Plugin Manager's description), `CHANGELOG.md`, `catalog/<id>.json` (summary, tags).

Needs Docker and Python 3 with Pillow. The mpc-vst-plugins checkout is found as `../mpc-vst-plugins` (or set `MPC_VST_PLUGINS`).
`tools/build_device.sh` pins it to upstream 20f91bf (2026-11-13): a git checkout is checked out there, a plain download is
checked by its content hash (`PIN_SUM`), and the build record says which.

## Releasing

1. Set `"version"` in `vst.json` (`major*1000 + minor*100 + patch*10`: 2100 = 2.1.0). A new plugin starts at 1.0.1 (`"version": 1010`).
   Test builds go up in the third digit (2.0.1, 2.0.2, ...); a release goes up in the second and resets the third (2.1.0, 2.2.0, ...)
   (the user's rule, 2026-11-13). Add a `CHANGELOG.md` entry.
2. `tools/build_device.sh`, then `tools/make_release.sh`: it writes both zips to `dist/` and points the catalog screenshot at the
   new tag. If you have a CPU bench result, put it in `build/bench.txt` first (Gen 1 device only). It also makes the MPC OS 3.10.1
   parts (`tools/vst2_zips.py`): the plugin folder's `plugin.json` gets `"format": "vst2"`, each zip is checked with upstream's
   `catalog_check.py --catalog`, and the folder-only zips `<Name>-<ver>-Gen2.zip` / `-Gen1.zip` are written. On MPC OS 3.10.1
   or later the user copies that folder into `<drive>/VST2 Plugins/` (Preferences > Enhancements: Enable Enhancements and
   External Plugin Support on); the internal drive's folder needs an MPC restart, a USB stick or SD card does not.
3. Commit `docs/preview.png` and the rest, tag `v<version>`, and publish the GitHub release with both zips (and the two
   folder-only zips, for 3.10.1 users installing by hand).
4. Add `tested.json` entries for the devices you tested this version on. A Gen 2 device name must contain "Gen2", e.g.
   `{ "version": "2.0.0", "device": "MPC One (Gen2)", "firmware": "3.10", "date": "2026-11-09" }`
   (on MPC OS 3.10.1: `"firmware": "3.10.1"`).
5. First release only: open a PR to open-mpc/mpc-vst-plugins adding `catalog/<id>.json` as `catalog/plugins/<id>.json`.
   Later releases: a PR with the new screenshot tag.

## Licence

AGPL-3.0-only (`LICENSE`), like CTRL MixBus. To use another licence, change `LICENSE`, `catalog/<id>.json` and
`tools/make_release.sh` `--license` together.
