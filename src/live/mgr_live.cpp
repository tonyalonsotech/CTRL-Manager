// mgr_live.cpp: see mgr_live.h. The overlay's client: src/bpage_draw.h draws the page straight into the overlay's canvas.
#include "mgr_live.h"
#include <cstdlib>
#include <dlfcn.h>
#include <new>
#include <string>
#include "live_theme.h"
#include "overlay.h"

using namespace ctrm;
using namespace ctrm::theme;

struct mgr_live final : OverlayClient {
    void* engine;
    Overlay* overlay;
    int id;
    explicit mgr_live(void* e) : engine(e), overlay(&Overlay::acquire()) {
        Dl_info info{};
        std::string p;
        if (dladdr(reinterpret_cast<void*>(&mgr_live_create), &info) && info.dli_fname) p = info.dli_fname;
        const size_t s = p.find_last_of('/');
        if (s != std::string::npos && s > 0) overlay->setFolder(p.substr(0, s));   // (where its diagnose file is asked for)
        id = overlay->attach(this);
    }
    ~mgr_live() override {
        overlay->detach(id);
        Overlay::release();
    }
    void renderPicture(Canvas& c, int, float) override { if (c.width() >= kPresetW && c.height() >= kPresetH) mgr_page_draw(engine, c.data(), c.width()); }
    bool animating(int) override { return false; }
    uint32_t graphVersion() override { return mgr_page_version(engine); }
    void liveChanged(bool) override {}
};

extern "C" {
mgr_live_t* mgr_live_create(void* engine) { return new (std::nothrow) mgr_live(engine); }
void mgr_live_destroy(mgr_live_t* l) { delete l; }
int mgr_live_instance(const mgr_live_t* l) { return l ? l->id : -1; }
int mgr_live_shown(const mgr_live_t* l) { return l && l->overlay->shownKind(l->id) == kKindPreset ? 1 : 0; }
int mgr_live_open(const mgr_live_t* l) { return l && l->overlay->shownKind(l->id) >= 0 ? 1 : 0; }
}
