# Building CTRL Manager from source

The user manual of the CTRL Manager App is [README.md](../README.md). This file is for building the CTRL Manager plugin (1.8.0, its last
version) from this repository.

The CTRL Manager App's complete source, with its own build steps (`BUILDING.md`), is a zip in the same release as its download:
[CTRL-Manager-Tile-2.4.0-source.zip](https://github.com/tonyalonsotech/CTRL-Manager/releases/download/app-v2.4.0/CTRL-Manager-Tile-2.4.0-source.zip).

CTRL Manager is built on [mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) (UID `CtRm`).

## What you need

- Docker, with QEMU/binfmt for arm32 and arm64
- Python 3 with Pillow
- mpc-vst-plugins checked out beside this folder as `../mpc-vst-plugins`, or `MPC_VST_PLUGINS` set to it. Without either, the
  build clones it into `third_party/`. The plugin is built at upstream commit 20f91bf, which the build script checks out.

## Building

```
tools/build_device.sh        # both Gens: build/ctrl_manager.so (Gen 1), build/aarch64/ctrl_manager.so (Gen 2), and the skin
```

`build/BUILD_RECORD.txt` then holds the compiler versions and the SHA-256 of each binary.

`params.json`, `layout.conf`, `skin.css`, `src/version.h` and the pictures in `art/` are generated and already in the repository. Only
after a change to `vst.json`, `tools/gen_params.py` or `tools/gen_layout.py`, write them again:

```
python3 tools/gen_params.py && python3 tools/gen_layout.py
```

## Release zips

The zips are packaged with upstream's current `main`, so that they carry its current install scripts:

```
MPC_VST_PLUGINS=<a checkout of main> tools/make_release.sh
```

It writes to `dist/`, for each Gen, the Plugin Manager zip (`-mpc-armv7.zip`, `-mpc-aarch64.zip`) and a zip with only the plugin folder
(`-Gen1.zip`, `-Gen2.zip`) for copying into `VST2 Plugins`. It checks each zip with upstream's `catalog_check.py --catalog` and points
the screenshot in `catalog/ctrl-manager.json` at the release tag.
