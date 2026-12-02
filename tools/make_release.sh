#!/usr/bin/env bash
# Package the built plugin into install zips for Plugin Manager G2 / install.sh, plus the folder-only zips for MPC OS 3.10.1's
# VST2 Plugins folder (run tools/build_device.sh first).
#   tools/make_release.sh            both zips: dist/CTRL-Manager-<version>-mpc-aarch64.zip (Gen 2) and -mpc-armv7.zip (Gen 1)
#   tools/make_release.sh aarch64    just the Gen 2 zip
# The version comes from vst.json ("version": major*1000 + minor*100 + patch*10, e.g. 1030 = 1.0.3), so the zip, the
# plugin's own version and the skin's version.xml always agree. A CPU bench result in build/bench.txt (mpc-vst-plugins
# tools/bench.sh -j, run on a Gen 1 device) goes into the zips' manifests and the catalog card. It also points the catalog
# entry's screenshot (catalog/ctrl-manager.json) at the release tag v<version), so the Open MPC card shows the picture of that
# release: commit docs/preview.png before tagging, and send the changed entry with the catalog PR for the release.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
SUB="${MPC_VST_PLUGINS:-}"
if [ -z "$SUB" ]; then
  for c in third_party/mpc-vst-plugins ../mpc-vst-plugins; do [ -f "$c/tools/release.py" ] && SUB="$c" && break; done
fi
[ -n "$SUB" ] || { echo "mpc-vst-plugins checkout not found (set MPC_VST_PLUGINS)" >&2; exit 1; }

ABOUT="$(cat ABOUT.txt)"   # the Plugin Manager description (manifest "about"): edit ABOUT.txt
VERSION="$(python3 -c 'import json; v = json.load(open("vst.json"))["version"]; print("%d.%d.%d" % (v // 1000, v // 100 % 10, v // 10 % 10))')"
SKIN="build/skin/CTRL - VST - CTRL Manager"
BENCH=(); [ -f build/bench.txt ] && BENCH=(--bench build/bench.txt)

targets="${1:-aarch64 armv7}"
for t in $targets; do
  case "$t" in
    aarch64) so=build/aarch64/ctrl_manager.so ;;
    armv7)   so=build/ctrl_manager.so ;;
    *) echo "unknown target $t (aarch64 or armv7)" >&2; exit 1 ;;
  esac
  [ -f "$so" ] || { echo "$so missing: run tools/build_device.sh first" >&2; exit 1; }
  # the bench is measured on Gen 1 (release.py labels it so): it goes into the armv7 zip only
  b=(); [ "$t" = armv7 ] && b=("${BENCH[@]}")
  python3 "$SUB/tools/release.py" --so "$so" --skin "$SKIN" --entry build/pluginlist-entry.xml --extra LICENSE:LICENSE --extra NOTICE.md:NOTICE.md \
    --version "$VERSION" --about "$ABOUT" --repo tonyalonsotech/CTRL-Manager --license AGPL-3.0-only --id ctrl-manager ${b[@]+"${b[@]}"} -o dist
done

# MPC OS 3.10.1 and later (Akai's plugin folder format): plugin.json gets "format": "vst2", each zip is checked against the
# catalog spec, and a folder-only zip (<Name>-<ver>-Gen2.zip / -Gen1.zip) is written for copying into <drive>/VST2 Plugins/
STEM="$(printf %s "${SKIN##* - VST - }" | sed -E 's/[^A-Za-z0-9]+/-/g; s/^-+|-+$//g')"   # release.py's zip name
zips=(); for t in $targets; do zips+=("dist/$STEM-$VERSION-mpc-$t.zip"); done
python3 tools/vst2_zips.py "$SUB" "${zips[@]}"

# (2026-11-28, the user) every build ships with CTRL Manager's picture: docs/preview.png is the Open MPC catalog card's screenshot and the
# Plugin Manager's thumbnail (catalog "screenshot", at the release tag). It must be there, 1280 x 628 PNG, and committed before tagging.
[ -f docs/preview.png ] || { echo "docs/preview.png is missing: the Plugin Manager would show no picture for CTRL Manager" >&2; exit 1; }
python3 -c 'import sys; from PIL import Image; im = Image.open("docs/preview.png"); sys.exit(0 if im.format == "PNG" and im.size == (1280, 628) else 1)' \
  || { echo "docs/preview.png must be a 1280 x 628 PNG (the catalog card's shape)" >&2; exit 1; }
if ! git ls-files --error-unmatch docs/preview.png >/dev/null 2>&1 || ! git diff --quiet -- docs/preview.png; then
  echo "WARNING: docs/preview.png is not committed as it is now: commit it before tagging v$VERSION, or the Plugin Manager shows no picture" >&2
fi

# the catalog card's screenshot follows the release tag, never main (Open MPC maintainers' rule)
sed -i -E "s#(raw\.githubusercontent\.com/tonyalonsotech/CTRL-Manager/)[^/]+(/docs/preview\.png)#\1v$VERSION\2#" catalog/ctrl-manager.json
grep -q "/v$VERSION/docs/preview.png" catalog/ctrl-manager.json || { echo "catalog/ctrl-manager.json: screenshot not set to v$VERSION" >&2; exit 1; }
echo "catalog screenshot: v$VERSION (tag v$VERSION must contain docs/preview.png; include catalog/ctrl-manager.json in the catalog PR)"
echo "next: tested.json entries for $VERSION (a Gen 2 device name must contain \"Gen2\")"
