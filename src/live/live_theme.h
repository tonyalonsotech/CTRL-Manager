// CTRL Manager's live picture (1.7.2): the PRESETS page in CTRL Giant's style, the whole page drawn by the plugin over MPC's screen
// (src/bpage_draw.h; overlay.cpp is CTRL Hymn 1.3's). tools/gen_layout.py reads the `constexpr int` and `constexpr uint32_t` lines below,
// so MPC's page, the marker strips and the picture agree. One painted page kind, one area, one look (CTRL Manager has no skins).
#pragma once
#include <cstdint>

namespace ctrm {
namespace theme {

constexpr int kPresetX = 14;                  // page pixels: the plugin's page is 1280 x 628 (layout y = page y + 86)
constexpr int kPresetY = 14;
constexpr int kPresetW = 1250;                // = BPG_W, BPG_H (src/bpage_geom.h)
constexpr int kPresetH = 600;
constexpr int kSkinPreset = 1;                // the area lies over a page picture of its own (art/preset_page.png: the page with nothing in it)
constexpr int kRadius = 6;                    // the area's corners (the copy leaves the corners outside it alone)
constexpr int kBorder = 5;

// ---- marker strips: drawn by MPC from a 64-frame filmstrip whose frame is the instance number, inside the area near its top left (A) and
// bottom right (B); the picture covers them once found. 12 cells of 8 x 3 px: 4 swatches, 6 id bits, parity, a guard. The swatches are
// unlike every other CTRL plugin's, so none claims another's page.
constexpr int kTagW = 96;
constexpr int kTagH = 3;
constexpr int kTagCell = 8;
constexpr int kTagAX = 12;
constexpr int kTagAY = 2;
constexpr int kTagBDX = 108;
constexpr int kTagBDY = 5;
constexpr uint32_t kTagBit1 = 0xe6c200;
constexpr uint32_t kTagBit0 = 0x101a3a;
constexpr int kTagTolerance = 8;              // per channel
constexpr uint32_t kPresetSw0 = 0xbee2da;
constexpr uint32_t kPresetSw1 = 0xf769cd;
constexpr uint32_t kPresetSw2 = 0x5ae5ef;
constexpr uint32_t kPresetSw3 = 0x18db37;

constexpr uint32_t kStill = 0x060c1c;         // the picture's own ground (bpage_draw.h BC_BG)
constexpr uint32_t kMenuNone = 0x01fe03;      // overlay.cpp's "an open MPC menu's plate": this page has none

// (1.7.6) the other tabs' marker strips: nothing is painted there, they only say that the plugin's screen is open. Both strips side by side
// in the page's top left corner, over everything, in dark blues of the page's own (hardly seen). Page pixels, as above.
constexpr int kWatchX = 0;
constexpr int kWatchY = 0;
constexpr int kWatchW = 220;
constexpr int kWatchH = 9;
constexpr uint32_t kWatchSw0 = 0x0c1f48;
constexpr uint32_t kWatchSw1 = 0x26103a;
constexpr uint32_t kWatchSw2 = 0x042c34;
constexpr uint32_t kWatchSw3 = 0x1a2258;
constexpr uint32_t kWatchBit1 = 0x0a1a5c;
constexpr uint32_t kWatchBit0 = 0x0a1024;

enum Kind { kKindPreset, kKindWatch, kKinds };
struct Rect { int x, y, w, h; };
constexpr int kMaxAreas = 1;
struct PageGeom { int n; Rect r[kMaxAreas]; uint32_t sw[4]; unsigned skin; uint32_t bit1, bit0; bool painted; };
constexpr PageGeom kPages[kKinds] = {
    {1, {{kPresetX, kPresetY, kPresetW, kPresetH}}, {kPresetSw0, kPresetSw1, kPresetSw2, kPresetSw3}, kSkinPreset, kTagBit1, kTagBit0, true},
    {1, {{kWatchX, kWatchY, kWatchW, kWatchH}}, {kWatchSw0, kWatchSw1, kWatchSw2, kWatchSw3}, 0, kWatchBit1, kWatchBit0, false}};
inline void pageBox(int kind, int& w, int& h) { w = kPages[kind].r[0].w; h = kPages[kind].r[0].h; }
inline uint32_t menuColour(int) { return kMenuNone; }

}  // namespace theme
}  // namespace ctrm
