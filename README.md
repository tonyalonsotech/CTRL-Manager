# CTRL Manager

An MPC plugin (MPC One, Live, X, Force: Gen 1 and Gen 2, MPC OS 3.10.1) that installs and updates the CTRL plugins from the MPC's
own screen, and browses, previews, downloads and uploads presets from tonyalonso.tech.

Built on [mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins). UID `CtRm`.

## Install

Through the Open MPC Plugin Manager, or by hand: copy the `CTRL - VST - CTRL Manager` folder from the release's `-Gen1.zip` or
`-Gen2.zip` into `VST2 Plugins` on your MPC's drive (Preferences > Enhancements: Enable Enhancements and External Plugin Support
on). The internal drive needs one MPC restart for it to appear. CTRL Manager needs an internet connection on the MPC.

## Build

Needs Docker (with QEMU/binfmt for arm32/arm64) and Python 3 with Pillow. With
[mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) checked out beside this folder (or `MPC_VST_PLUGINS` set):

```
python3 tools/gen_params.py && python3 tools/gen_layout.py   # params.json, layout.conf, skin.css, art/ (only after a change)
tools/build_device.sh                                         # both Gens
tools/make_release.sh                                         # the release zips in dist/
```

## Licence

AGPL-3.0-only (`LICENSE`). Credits: [NOTICE.md](NOTICE.md).
