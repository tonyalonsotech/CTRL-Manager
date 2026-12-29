#include "overlay.h"
#include "mgr_live.h"
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace ctrm {

using namespace theme;

namespace {
double monoNow() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}
double threadCpuNow() {
    timespec ts;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return double(ts.tv_sec) + 1e-9 * double(ts.tv_nsec);
}
void sleepUs(int us) {
    timespec ts{us / 1000000, long(us % 1000000) * 1000};
    nanosleep(&ts, nullptr);
}
// time since the most recent refresh (fmod would pull in a glibc 2.38 symbol)
inline double phaseOf(double t, double ref, double period) {
    const double d = std::max(0.0, t - ref);
    return d - period * std::floor(d / period);
}
inline bool near(uint32_t a, uint32_t b, int tol) {
    const int dr = int((a >> 16) & 0xff) - int((b >> 16) & 0xff);
    const int dg = int((a >> 8) & 0xff) - int((b >> 8) & 0xff);
    const int db = int(a & 0xff) - int(b & 0xff);
    return dr <= tol && dr >= -tol && dg <= tol && dg >= -tol && db <= tol && db >= -tol;
}
void setThreadNice(int nice) {
#if defined(__linux__)
    setpriority(PRIO_PROCESS, pid_t(syscall(SYS_gettid)), nice);
#else
    (void)nice;
#endif
}
// SCHED_FIFO at the lowest real-time priority: above every ordinary thread, below MPC's audio. false = refused
bool setThreadRealtime(bool on) {
#if defined(__linux__)
    sched_param sp{};
    sp.sched_priority = on ? 1 : 0;
    return pthread_setschedparam(pthread_self(), on ? SCHED_FIFO : SCHED_OTHER, &sp) == 0;
#else
    (void)on;
    return false;
#endif
}
constexpr int kMaxBadProbes = 12;
// (CTRL EQ 1.1.2) how far a pixel may be from the still colour and still count as the area's: the open menus' lists are dark colours
// a few steps from it (tools/gen_ash_art.py keeps them at least 5 away)
constexpr int kProbeTolerance = 2;
}  // namespace

// probe k of a page kind: the points spread over its areas (half each when two), 14 px inside each area's edges (clear of the rounded
// corners and of the marker strips at the top and bottom). (CTRL Ultra 1.1.8) an area under kProbeMinH tall (FILTER & AMP's strip:
// only its marker) takes none.
constexpr int kProbeMinH = 28;
int Overlay::probeArea(int kind, int k, int* jOut, int* perOut) {
    const PageGeom& g = kPages[kind];
    int m = 0, idx[kMaxAreas];
    for (int a = 0; a < g.n; ++a) if (g.r[a].h >= kProbeMinH) idx[m++] = a;
    if (!m) { idx[0] = 0; m = 1; }
    const int per = kProbes / m, i = std::min(k / per, m - 1);
    if (jOut) *jOut = k - i * per;
    if (perOut) *perOut = per;
    return idx[i];
}
void Overlay::probePoint(int kind, int k, int& x, int& y) {
    const PageGeom& g = kPages[kind];
    int j, per;
    const int a = probeArea(kind, k, &j, &per);
    const Rect& r = g.r[a];
    // (1.0.9) a grid shaped as its area (a tall meter area: few columns, many rows); points past the grid's last row repeat it
    const int cols = std::max(2, std::min(32, int(std::lround(std::sqrt(double(per) * r.w / r.h))))), rows = std::max(2, per / cols);
    const int i = j % cols, row = std::min(j / cols, rows - 1);
    x = r.x - g.r[0].x + 14 + i * (r.w - 28) / (cols - 1);
    y = r.y - g.r[0].y + 14 + row * (r.h - 28) / (rows - 1);
}

int Overlay::cornerInset(int a, int len) {
    const int R = kRadius;
    int d = a < R ? a : (a >= len - R ? len - 1 - a : -1);
    if (d < 0) return 0;
    const float t = float(R) - (float(d) + 0.5f);
    const float in = float(R) - std::sqrt(std::max(0.f, float(R * R) - t * t));
    return int(std::ceil(in - 0.25f));
}

std::mutex Overlay::globalMu_;
Overlay* Overlay::instance_ = nullptr;
int Overlay::refs_ = 0;
std::function<ScreenDevice*()> Overlay::factory_;

// ---------------------------------------------------------------- lifetime

Overlay& Overlay::acquire() {
    std::lock_guard<std::mutex> g(globalMu_);
    if (!instance_) {
        instance_ = new Overlay();
        instance_->start();
    }
    ++refs_;
    return *instance_;
}

void Overlay::release() {
    Overlay* dead = nullptr;
    {
        std::lock_guard<std::mutex> g(globalMu_);
        if (refs_ > 0 && --refs_ == 0) { dead = instance_; instance_ = nullptr; }
    }
    if (dead) { dead->stop(); delete dead; }
}

void Overlay::setDeviceFactory(std::function<ScreenDevice*()> f) {
    std::lock_guard<std::mutex> g(globalMu_);
    factory_ = std::move(f);
}

Overlay::Overlay() {
    for (auto& l : liveSeen_) l.store(-1);
    back_.reset(new Canvas());
    ready_.reset(new Canvas());
    front_.reset(new Canvas());
}

Overlay::~Overlay() = default;

void Overlay::start() {
    ScreenDevice* d = nullptr;
    if (factory_) d = factory_();
    else {
#if defined(__aarch64__) || defined(__arm__)
        const bool allowed = std::getenv("CTRM_NO_OVERLAY") == nullptr;
#else
        const bool allowed = std::getenv("CTRM_FORCE_OVERLAY") != nullptr;  // desktop test builds: off by default
#endif
        if (allowed) d = createDrmDevice();
    }
    dev_.reset(d);
    log("CTRL Manager live pictures: %s", dev_ ? dev_->name() : "disabled");
    quit_ = false;
    outThread_ = std::thread([this] { outputLoop(); });
    renderThread_ = std::thread([this] { renderLoop(); });
}

void Overlay::stop() {
    quit_ = true;
    renderCv_.notify_all();
    if (outThread_.joinable()) outThread_.join();
    if (renderThread_.joinable()) renderThread_.join();
    flushDiagnostics(true);
}

int Overlay::attach(OverlayClient* c) {
    std::lock_guard<std::mutex> g(regMu_);
    for (int i = 0; i < 64; ++i)
        if (!clients_[i]) { clients_[i] = c; live_[i] = false; liveSeen_[i].store(-1); return i; }
    return -1;
}

void Overlay::detach(int id) {
    if (id < 0 || id >= 64) return;
    std::lock_guard<std::mutex> g(regMu_);
    clients_[id] = nullptr;
    live_[id] = false;
    liveSeen_[id].store(-1);
    if (visibleInstance_.load() == id) visibleInstance_ = -1;
}

bool Overlay::isLive(int id) const {
    if (id < 0 || id >= 64) return false;
    std::lock_guard<std::mutex> g(regMu_);
    return live_[id];
}

void Overlay::setLive(int id, bool live) {
    if (id < 0 || id >= 64) return;
    // (2.1.1, the user: the PRESETS page flickered) nothing new: no lock. The render thread holds it while it draws, and this call after
    // every copy waited for it, past the MPC's next page flip
    if (liveSeen_[id].load(std::memory_order_relaxed) == (live ? 1 : 0)) return;
    std::lock_guard<std::mutex> g(regMu_);
    liveSeen_[id].store(live ? 1 : 0, std::memory_order_relaxed);
    if (live_[id] == live) return;
    live_[id] = live;
    if (clients_[id]) clients_[id]->liveChanged(live);
}

void Overlay::setFolder(const std::string& folder) {
    std::lock_guard<std::mutex> g(logMu_);
    folder_ = folder;
}

// (1.1.1) livebg/<skin>.txt: one line per area, "<kind> <area> <file>"; each file the area's pixels, RGB, row by row
// (CTRL Manager 1.7.2) the page as MPC shows it under the area: drawn by the code that made its picture (tools/gen_layout.py), no file read
std::shared_ptr<const Canvas> Overlay::background(int kind, int area) {
    if (kind < 0 || kind >= kKinds || area < 0 || area >= kPages[kind].n || !kPages[kind].painted) return nullptr;
    std::lock_guard<std::mutex> g(bgMu_);
    if (!bg_[kind][area]) {
        auto c = std::make_shared<Canvas>(kPages[kind].r[area].w, kPages[kind].r[area].h);
        mgr_page_bare(c->data(), c->width());
        bg_[kind][area] = c;
    }
    return bg_[kind][area];
}

// ---------------------------------------------------------------- geometry

void Overlay::mapToFb(const FrameBuffer& fb, int turn, int lx, int ly, int& fx, int& fy) {
    switch (turn & 3) {
        case 0: fx = lx; fy = ly; break;
        case 1: fx = fb.width - 1 - ly; fy = lx; break;
        case 2: fx = fb.width - 1 - lx; fy = fb.height - 1 - ly; break;
        default: fx = ly; fy = fb.height - 1 - lx; break;
    }
}

void Overlay::mapFromFb(const FrameBuffer& fb, int turn, int fx, int fy, int& lx, int& ly) {
    switch (turn & 3) {
        case 0: lx = fx; ly = fy; break;
        case 1: lx = fy; ly = fb.width - 1 - fx; break;
        case 2: lx = fb.width - 1 - fx; ly = fb.height - 1 - fy; break;
        default: lx = fb.height - 1 - fy; ly = fx; break;
    }
}

static inline bool logicalPixel(const FrameBuffer& fb, int turn, int lx, int ly, uint32_t& v) {
    int fx, fy;
    Overlay::mapToFb(fb, turn, lx, ly, fx, fy);
    if (unsigned(fx) >= unsigned(fb.width) || unsigned(fy) >= unsigned(fb.height)) return false;
    v = fb.get(fx, fy) & 0xffffff;
    return true;
}

bool Overlay::decodeTag(const FrameBuffer& fb, int turn, int tx, int ty, bool reversed, const PageGeom& g, int& id) {
    const uint32_t* const sw = g.sw;
    auto cell = [&](int k, uint32_t& v) { return logicalPixel(fb, turn, tx + k * kTagCell + kTagCell / 2, ty + 1, v); };
    uint32_t v;
    for (int k = 0; k < 4; ++k) {
        const uint32_t want = sw[reversed ? 3 - k : k];
        if (!cell(k, v) || !near(v, want, kTagTolerance)) return false;
    }
    int bits = 0, ones = 0;
    for (int k = 0; k < 7; ++k) {
        if (!cell(4 + k, v)) return false;
        const bool one = near(v, g.bit1, kTagTolerance * 3);
        const bool zero = near(v, g.bit0, kTagTolerance * 3);
        if (one == zero) return false;
        if (k < 6) bits = (bits << 1) | (one ? 1 : 0);
        ones += one;
    }
    if (ones & 1) return false;  // even parity over 6 bits + parity cell
    if (!cell(11, v) || !near(v, sw[reversed ? 3 : 0], kTagTolerance)) return false;
    id = bits;
    return true;
}

// tag B's top left, from the first area's (theme.h: inside the last area, near its bottom right)
static void tagB(int kind, int& x, int& y) {
    const PageGeom& g = kPages[kind];
    const Rect& a = g.r[0];
    const Rect& b = g.r[g.n - 1];
    x = b.x - a.x + b.w - kTagBDX;
    y = b.y - a.y + b.h - kTagBDY;
}

bool Overlay::findPage(const FrameBuffer& fb, PageLocation& out) {
    for (int fy = 0; fy < fb.height; fy += 2) {
        const uint32_t* row = fb.px + size_t(fy) * fb.stride;
        for (int fx = 0; fx < fb.width; ++fx) {
            const uint32_t px = row[fx] & 0xffffff;
            int kind = -1;
            for (int k = 0; k < kKinds && kind < 0; ++k) if (near(px, kPages[k].sw[0], kTagTolerance)) kind = k;
            if (kind < 0) continue;
            const uint32_t s0 = kPages[kind].sw[0];
            for (int turn = 0; turn < 4; ++turn) {
                int lx, ly;
                mapFromFb(fb, turn, fx, fy, lx, ly);
                uint32_t v;
                for (int k = 0; k < kTagCell && logicalPixel(fb, turn, lx - 1, ly, v) && near(v, s0, kTagTolerance); ++k) --lx;
                for (int k = 0; k < kTagH && logicalPixel(fb, turn, lx, ly - 1, v) && near(v, s0, kTagTolerance); ++k) --ly;
                int id;
                if (!decodeTag(fb, turn, lx, ly, false, kPages[kind], id)) continue;
                const int gx = lx - kTagAX, gy = ly - kTagAY;
                int bw, bh;
                pageBox(kind, bw, bh);
                const int lw = (turn & 1) ? fb.height : fb.width, lh = (turn & 1) ? fb.width : fb.height;
                if (gx < 0 || gy < 0 || gx + bw > lw || gy + bh > lh) continue;
                int bx, by, idB;
                tagB(kind, bx, by);
                if (!decodeTag(fb, turn, gx + bx, gy + by, true, kPages[kind], idB) || idB != id) continue;
                out.valid = true; out.kind = kind; out.turn = turn; out.gx = gx; out.gy = gy; out.instance = id;
                return true;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------- probing + copying

Overlay::ProbeRecord& Overlay::recordFor(uint32_t fbId) {
    for (auto& r : records_) if (r.fbId == fbId) return r;
    ProbeRecord& r = records_[nextRecord_++ % 6];
    r.fbId = fbId;
    r.seq = 0;
    r.kind = -1;
    r.shot.reset();
    std::memset(r.v, 0xff, sizeof r.v);
    return r;
}

int Overlay::probe(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord* rec, uint32_t* firstBad) {
    const uint32_t menu = menuColour(skin_.load(std::memory_order_relaxed));
    const bool recOk = rec && rec->kind == p.kind;
    const PageGeom& g = kPages[p.kind];
    std::shared_ptr<const Canvas> bg[kMaxAreas];
    for (int a = 0; a < g.n; ++a) bg[a] = background(p.kind, a);
    int bad = 0;
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(p.kind, k, x, y);
        uint32_t v;
        if (!logicalPixel(fb, p.turn, p.gx + x, p.gy + y, v)) { ++bad; continue; }
        // (1.1.1) an area over the skin's own page: that page's pixel there (a texture: its own colour at each point)
        const int a = probeArea(p.kind, k, nullptr, nullptr);
        const bool skinned = g.skin >> a & 1;
        uint32_t b = kStill;
        bool menuLike = false;
        if (skinned && bg[a]) {
            b = bg[a]->at(x - (g.r[a].x - g.r[0].x), y - (g.r[a].y - g.r[0].y)) & 0xffffff;
            menuLike = near(b, menu, 3);   // there the skin's page looks like a menu's plate: the page's own colour decides
        }
        // (CTRL EQ 1.1.4) a menu list's plate is never the picture
        if (!menuLike && near(v, menu, 1)) { if (!bad && firstBad) *firstBad = v; ++bad; continue; }
        if (v == (pic.at(x, y) & 0xffffff)) continue;
        if (recOk && v == rec->v[k]) continue;
        if (skinned && !bg[a]) continue;   // (no background files: only a menu's plate can be told)
        if (near(v, b, kProbeTolerance)) continue;
        if (!bad && firstBad) *firstBad = v;
        ++bad;
    }
    return bad;
}

bool Overlay::picturePresent(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic) {
    for (int k = 3; k < kProbes; k += 21) {
        int x, y;
        probePoint(p.kind, k, x, y);
        uint32_t v;
        if (!logicalPixel(fb, p.turn, p.gx + x, p.gy + y, v) || v != (pic.at(x, y) & 0xffffff)) return false;
    }
    return true;
}

void Overlay::copyPicture(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord& rec) {
    const PageGeom& g = kPages[p.kind];
    const ptrdiff_t S = pic.width();
    const bool side = p.turn & 1;
    // each area in buffer order: its first buffer row, its rows and columns, where buffer element (r, c) comes from in the picture
    struct Run { uint32_t* dst; const uint32_t* src; ptrdiff_t ar, ac; int fy, rows, cols, next; };
    Run run[kMaxAreas];
    for (int a = 0; a < g.n; ++a) {
        const int W = g.r[a].w, H = g.r[a].h, rx0 = g.r[a].x - g.r[0].x, ry0 = g.r[a].y - g.r[0].y;
        Run& u = run[a];
        u.rows = side ? W : H; u.cols = side ? H : W; u.next = 0;
        // picture index of buffer-order element (r, c) = base + r * ar + c * ac
        ptrdiff_t base = ptrdiff_t(ry0) * S + rx0;
        u.ar = S; u.ac = 1;
        int lx = p.gx + rx0, ly = p.gy + ry0;  // logical point that lands on the area's top-left buffer corner
        switch (p.turn & 3) {
            case 1: base = ptrdiff_t(ry0 + H - 1) * S + rx0; u.ar = 1; u.ac = -S; ly += H - 1; break;
            case 2: base = ptrdiff_t(ry0 + H - 1) * S + rx0 + W - 1; u.ar = -S; u.ac = -1; lx += W - 1; ly += H - 1; break;
            case 3: base = ptrdiff_t(ry0) * S + rx0 + W - 1; u.ar = -1; u.ac = S; lx += W - 1; break;
            default: break;
        }
        int fx, fy;
        mapToFb(fb, p.turn, lx, ly, fx, fy);
        u.fy = fy;
        u.dst = fb.px + ptrdiff_t(fy) * fb.stride + fx;
        u.src = pic.data() + base;
    }
    // (1.1.3, the user: the DJ EQ's picture flickered) every area's rows together, top buffer row first, as the scan-out goes: area
    // by area, the last one's rows near the top were written after the beam had passed them (the MPC's own box shown a frame). Rows
    // in bands of 16 (a turned screen's picture reads stay in cache); a row's rounded corners (cornerInset) are left as the MPC drew them.
    constexpr int TR = 16;
    for (;;) {
        int a = -1;
        for (int k = 0; k < g.n; ++k)
            if (run[k].next < run[k].rows && (a < 0 || run[k].fy + run[k].next < run[a].fy + run[a].next)) a = k;
        if (a < 0) break;
        Run& u = run[a];
        int r1 = std::min(u.next + TR, u.rows);
        for (int k = 0; k < g.n; ++k)   // stop where another area's next row comes first
            if (k != a && run[k].next < run[k].rows) r1 = std::min(r1, std::max(u.next + 1, run[k].fy + run[k].next - u.fy + 1));
        for (int r = u.next; r < r1; ++r) {
            const int in = cornerInset(r, u.rows);
            uint32_t* d = u.dst + ptrdiff_t(r) * fb.stride;
            const uint32_t* q = u.src + ptrdiff_t(r) * u.ar;
            if (u.ac == 1) std::memcpy(d + in, q + in, sizeof(uint32_t) * size_t(u.cols - 2 * in));
            else if (!side) for (int c = in; c < u.cols - in; ++c) d[c] = q[-c];
            else for (int c = in; c < u.cols - in; ++c) d[c] = q[c * u.ac];
        }
        u.next = r1;
    }
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(p.kind, k, x, y);
        rec.v[k] = pic.at(x, y) & 0xffffff;
    }
    rec.kind = p.kind;
    rec.shot.reset();
}

// ---- (2.1.1) the whole-page pictures (theme::kKindPreset)

// a picture as the buffer holds it: row r, column c of the buffer from picture index base + r ar + c ac (as copyPicture)
static void turned(const uint32_t* s, int W, int H, int turn, uint32_t* d) {
    const bool side = turn & 1;
    const int rows = side ? W : H, cols = side ? H : W;
    ptrdiff_t base = 0, ar = W, ac = 1;
    switch (turn & 3) {
        case 1: base = ptrdiff_t(H - 1) * W; ar = 1; ac = -ptrdiff_t(W); break;
        case 2: base = ptrdiff_t(H) * W - 1; ar = -ptrdiff_t(W); ac = -1; break;
        case 3: base = W - 1; ar = -1; ac = W; break;
        default: break;
    }
    constexpr int B = 16;                           // 16 rows at a time: the picture's lines stay in cache
    for (int r0 = 0; r0 < rows; r0 += B) {
        const int r1 = std::min(rows, r0 + B);
        for (int c0 = 0; c0 < cols; c0 += B) {
            const int c1 = std::min(cols, c0 + B);
            for (int c = c0; c < c1; ++c) {
                const uint32_t* q = s + base + ptrdiff_t(c) * ac + ptrdiff_t(r0) * ar;
                uint32_t* o = d + size_t(r0) * cols + c;
                for (int r = r0; r < r1; ++r, q += ar, o += cols) *o = *q;
            }
        }
    }
}

std::shared_ptr<const Shot> Overlay::makeShot(const Canvas& pic, int kind, int turn) {
    const auto bg = background(kind, 0);
    const int W = pic.width(), H = pic.height();
    if (!bg || bg->width() != W || bg->height() != H) return nullptr;
    const int rows = (turn & 1) ? W : H, cols = (turn & 1) ? H : W;
    if (bg != shotBg_ || turn != shotBgTurn_) {
        Canvas m;
        m.copyFrom(*bg);                            // what MPC draws there: the page, and the marker strips, which no picture matches
        m.fillRect(kTagAX, kTagAY, kTagW, kTagH, 0xff000000u);
        m.fillRect(W - kTagBDX, H - kTagBDY, kTagW, kTagH, 0xff000000u);
        shotBgPx_.resize(size_t(W) * H);
        turned(m.data(), W, H, turn, shotBgPx_.data());
        shotBg_ = bg;
        shotBgTurn_ = turn;
    }
    std::shared_ptr<Shot> s;
    for (auto& x : shotPool_) if (x.use_count() == 1) { s = x; break; }
    std::atomic_thread_fence(std::memory_order_acquire);
    if (!s) { s = std::make_shared<Shot>(); shotPool_.push_back(s); }
    s->bg = bg;
    s->turn = turn; s->rows = rows; s->cols = cols;
    s->px.resize(size_t(W) * H);
    turned(pic.data(), W, H, turn, s->px.data());
    s->at.clear();
    s->run.clear();
    for (int r = 0; r < rows; ++r) {
        s->at.push_back(uint32_t(s->run.size()));
        const uint32_t* a = s->px.data() + size_t(r) * cols;
        const uint32_t* b = shotBgPx_.data() + size_t(r) * cols;
        for (int c = 0; c < cols;) {
            if (a[c] == b[c]) { ++c; continue; }
            int e = c + 1;                          // a run: to the last pixel with fewer than 12 alike after it
            for (int k = e; k < cols && k - e < 12; ++k) if (a[k] != b[k]) e = k + 1;
            s->run.emplace_back(uint16_t(c), uint16_t(e));
            c = e;
        }
    }
    s->at.push_back(uint32_t(s->run.size()));
    return s;
}

void Overlay::copyShot(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, const std::shared_ptr<const Shot>& shot, ProbeRecord& rec) {
    const Rect& a = kPages[p.kind].r[0];
    int x0, y0, x1, y1;                             // the area's two ends in the buffer
    mapToFb(fb, p.turn, p.gx, p.gy, x0, y0);
    mapToFb(fb, p.turn, p.gx + a.w - 1, p.gy + a.h - 1, x1, y1);
    uint32_t* const d0 = fb.px + ptrdiff_t(std::min(y0, y1)) * fb.stride + std::min(x0, x1);
    const Shot& s = *shot;
    const Shot* old = rec.shot && rec.shot->turn == s.turn && rec.shot->rows == s.rows && rec.kind == p.kind ? rec.shot.get() : nullptr;
    // another skin's picture was here: where that one differed from its own page says nothing about this page. All of it, once
    const bool whole = old && old->bg != s.bg;
    for (int r = 0; r < s.rows; ++r) {
        const int in = cornerInset(r, s.rows), lo = in, hi = s.cols - in;
        uint32_t* d = d0 + ptrdiff_t(r) * fb.stride;
        const uint32_t* q = s.px.data() + size_t(r) * s.cols;
        auto put = [&](const Shot& m) {
            for (uint32_t i = m.at[size_t(r)]; i < m.at[size_t(r) + 1]; ++i) {
                const int c0 = std::max(lo, int(m.run[i].first)), c1 = std::min(hi, int(m.run[i].second));
                if (c1 > c0) std::memcpy(d + c0, q + c0, sizeof(uint32_t) * size_t(c1 - c0));
            }
        };
        if (whole) { if (hi > lo) std::memcpy(d + lo, q + lo, sizeof(uint32_t) * size_t(hi - lo)); continue; }
        if (old && old != &s) put(*old);            // where this buffer may still hold the picture before
        put(s);
    }
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(p.kind, k, x, y);
        rec.v[k] = pic.at(x, y) & 0xffffff;
    }
    rec.kind = p.kind;
    rec.shot = shot;
    ++shots_;
}

// (CTRL EQ 1.1.4) the picture never holds the skin's menu-list colour at a probe point (the probe takes that colour for an open list):
// such a pixel moves 4 steps in blue, which nobody can see
void Overlay::unmarkPicture(Canvas& pic, int kind) {
    const uint32_t menu = menuColour(skin_.load(std::memory_order_relaxed));
    uint32_t* px = pic.data();
    for (int k = 0; k < kProbes; ++k) {
        int x, y;
        probePoint(kind, k, x, y);
        uint32_t& v = px[size_t(y) * size_t(pic.width()) + size_t(x)];
        if (near(v & 0xffffff, menu, 2)) {
            const uint32_t b = v & 0xff;
            v = (v & 0xffffff00u) | (b >= 0x80 ? b - 4 : b + 4);
        }
    }
}

// ---------------------------------------------------------------- threads

void Overlay::outputLoop() {
    auto logfn = [this](const char* s) { log("%s", s); };
    bool devOk = false, announced = false, blocked = false, raised = false, realtime = false;
    int openFails = 0;
    double lastOpenTry = -100, lastScan = -100, lastPaint = 0, lastFlip = 0, lastPresentCheck = 0, blockedSince = 0;
    uint32_t lastFb = 0;
    int lastFoundInstance = -2, lastFoundTurn = -1, lastFoundX = -1, lastFoundY = -1, lastFoundKind = -1;
    double vblankEst = -1;   // time of some recent refresh (-1 = unknown)
    bool vblankFromDevice = false, vblankLogged = false;
    double lastPoll = 0;
    setThreadNice(10);
    while (!quit_) {
        const double now = monoNow();
        flushDiagnostics(false);
        if (!dev_) { sleepUs(200000); continue; }
        if (!devOk) {
            if (now - lastOpenTry > (openFails < 3 ? 2.0 : 15.0)) {
                lastOpenTry = now;
                devOk = dev_->open(logfn);
                if (!devOk) ++openFails;
                if (devOk || !announced) {
                    log(devOk ? "display: reachable, live pictures available" : "display: not reachable, still pictures only");
                    announced = true;
                }
            }
            if (!devOk) { sleepUs(100000); continue; }
        }
        const double period = dev_->refreshPeriod();
        {
            double lv;
            if (dev_->lastVblank(lv) && std::fabs(lv - now) < 1.0) { vblankEst = lv; vblankFromDevice = true; }
            if (!vblankLogged && page_.valid) {
                log(vblankFromDevice ? "timing: vblank times from the display" : "timing: no vblank times, estimated from flips");
                vblankLogged = true;
                stats_.vblankDevice = vblankFromDevice;
            }
        }
        const double sinceV = vblankEst < 0 ? 1.0 : phaseOf(now, vblankEst, period);
        const bool fresh = vblankFromDevice && sinceV < 0.0015;  // the scan-out is still near the top
        const uint32_t fbId = dev_->currentBuffer();
        const double seen = monoNow();
        const double pollGap = lastPoll > 0 ? seen - lastPoll : 0;
        lastPoll = seen;
        if (!fbId) {
            log("display: no buffer shown (graphics mode changed), reopening");
            dev_->close();
            devOk = false;
            page_.valid = false;
            continue;
        }
        const bool flip = fbId != lastFb;
        if (flip) {
            if (lastFb && page_.valid) {
                ++stats_.flips;
                if (lastFlip > 0) stats_.longestGap = std::max(stats_.longestGap, (now - lastFlip) * 1000.0);
            }
            lastFb = fbId;
            lastFlip = seen;
            if (page_.valid) {
                if (vblankFromDevice) {
                    const double ph = phaseOf(seen, vblankEst, period);
                    const int bin = int(ph * 1000.0);
                    ++stats_.phaseHist[bin >= 0 && bin < 17 ? bin : 17];
                    if (ph > period - 0.0015) ++stats_.early;
                }
                const double g = std::min(pollGap, 0.1) * 1000.0;
                stats_.flipGapMs += (g - stats_.flipGapMs) * 0.05;
                stats_.flipGapMax = std::max(stats_.flipGapMax, g);
            }
            if (!vblankFromDevice) vblankEst = seen - 0.0002;
        }
        FrameBuffer* fb = dev_->map(fbId, logfn);
        if (!fb) { sleepUs(100000); continue; }

        // ---- where is the page? Its marker strips lie under the picture: read them only in a buffer the MPC has just drawn
        bool pageOk = false;
        if (page_.valid) {
            if (flip || !kPages[page_.kind].painted) {   // (1.7.6: a page only watched keeps its strips: read them every time)
                int id;
                pageOk = decodeTag(*fb, page_.turn, page_.gx + kTagAX, page_.gy + kTagAY, false, kPages[page_.kind], id) &&
                         id == page_.instance;
                if (!pageOk) {
                    page_.valid = false;
                    ++stats_.pageLost;
                    visibleInstance_ = -1;
                    visibleKind_ = -1;
                }
            } else pageOk = true;
        }
        if (!pageOk && now - lastScan > 0.25) {     // (a whole-screen read: never more often)
            lastScan = now;
            PageLocation p;
            if (findPage(*fb, p)) {
                bool known;
                {
                    std::lock_guard<std::mutex> g(regMu_);
                    known = clients_[p.instance] != nullptr;
                }
                if (known) {
                    page_ = p;
                    pageOk = true;
                    if (p.instance != lastFoundInstance || p.turn != lastFoundTurn || p.gx != lastFoundX || p.gy != lastFoundY ||
                        p.kind != lastFoundKind)
                        log("page found: buffer %dx%d turn %d kind %d at %d,%d instance %d", fb->width, fb->height, p.turn * 90, p.kind,
                            p.gx, p.gy, p.instance);
                    lastFoundInstance = p.instance; lastFoundTurn = p.turn; lastFoundX = p.gx; lastFoundY = p.gy; lastFoundKind = p.kind;
                    visibleTurn_ = p.turn;
                    visibleKind_ = p.kind;
                    visibleInstance_ = p.instance;
                    requestRedraw();
                    renderCv_.notify_one();
                }
            }
        }
        if (!pageOk) {
            if (realtime) { setThreadRealtime(false); realtime = false; }
            if (raised) { setThreadNice(10); raised = false; }
            if (now - lastPaint > 1.0) for (int i = 0; i < 64; ++i) setLive(i, false);
            sleepUs(40000);
            continue;
        }
        if (!kPages[page_.kind].painted) {          // (1.7.6) another tab of ours: only that it is there
            if (realtime) { setThreadRealtime(false); realtime = false; }
            if (raised) { setThreadNice(10); raised = false; }
            if (now - lastPaint > 1.0) for (int i = 0; i < 64; ++i) setLive(i, false);
            sleepUs(40000);
            continue;
        }
        if (!raised) {
            raised = true;
            setThreadNice(-8);
        }
        // (2.1.1, CTRL Brick 1.2.9's) the whole-page picture: MPC redraws it at every touch, so the copy must never be late
        if ((page_.kind == kKindPreset) != realtime) {
            realtime = !realtime;
            const bool ok = std::getenv("CTRM_NO_RT") == nullptr && setThreadRealtime(realtime);
            static bool told = false;
            if (realtime && !told) { told = true; log(ok ? "output thread: real-time while PRESETS shows" : "output thread: no real-time, nice -8"); }
        }

        // ---- newest picture (of the kind on show)
        {
            std::lock_guard<std::mutex> g(picMu_);
            if (readySeq_ != frontSeq_) { std::swap(ready_, front_); std::swap(readyKind_, frontKind_); std::swap(readyShot_, frontShot_); frontSeq_ = readySeq_; }
        }
        if (!frontSeq_ || frontKind_ != page_.kind) {
            sleepUs(2000);
            continue;
        }
        ProbeRecord& rec = recordFor(fbId);
        bool need = flip || (rec.seq != frontSeq_ && (fresh || (!vblankFromDevice && now - lastFlip > 0.04)));
        if (!need && (fresh || (!vblankFromDevice && now - lastFlip > 0.04)) && now - lastPresentCheck > 0.05) {
            lastPresentCheck = now;
            need = !picturePresent(*fb, page_, *front_);
        }
        if (need) {
            uint32_t firstBad = 0;
            const double tp = monoNow(), cp = threadCpuNow();
            const int bad = probe(*fb, page_, *front_, &rec, &firstBad);
            const double probeMs = (monoNow() - tp) * 1000.0;
            if (bad > kMaxBadProbes) {
                ++stats_.notFree;
                if (!blocked) {
                    log("instance %d: area not free (%d of %d probes, e.g. %06x): live picture paused", page_.instance, bad, kProbes, firstBad);
                    blocked = true;
                    blockedSince = now;
                }
                if (now - blockedSince > 0.5) setLive(page_.instance, false);
            } else {
                if (blocked) { log("instance %d: area free again", page_.instance); blocked = false; }
                const double t0 = monoNow();
                if (frontShot_ && frontShot_->turn == (page_.turn & 3)) copyShot(*fb, page_, *front_, frontShot_, rec);
                else copyPicture(*fb, page_, *front_, rec);
                const double t1 = monoNow();
                if (vblankFromDevice && !flip && sinceV > 0.004) ++stats_.late;
                if (flip) {
                    const double cm = (t1 - t0) * 1000.0, wall = t1 - tp, cpu = threadCpuNow() - cp;
                    stats_.probeMs += (probeMs - stats_.probeMs) * 0.05;
                    stats_.probeMax = std::max(stats_.probeMax, probeMs);
                    stats_.flipCopyMs += (cm - stats_.flipCopyMs) * 0.05;
                    stats_.flipCopyMax = std::max(stats_.flipCopyMax, cm);
                    if (wall > 0) stats_.cpuShare += (std::min(1.0, cpu / wall) - stats_.cpuShare) * 0.05;
                }
                rec.seq = frontSeq_;
                ++stats_.copies;
                stats_.copyMs += ((t1 - t0) * 1000.0 - stats_.copyMs) * 0.05;
                if (flip) {
                    ++stats_.frames;
                    const double ans = (t1 - seen) * 1000.0;
                    stats_.answerMs += (ans - stats_.answerMs) * 0.05;
                    stats_.answerMax = std::max(stats_.answerMax, ans);
                }
                lastPaint = now;
                setLive(page_.instance, true);
            }
        }
        const double since = vblankEst < 0 ? 0.0 : phaseOf(monoNow(), vblankEst, period);
        sleepUs(since < 0.001 || since > period - 0.0015 ? 200 : 600);
    }
    if (dev_) dev_->close();
}

void Overlay::renderLoop() {
    setThreadNice(5);
    uint32_t lastVersion = 0, lastRedraw = 0;
    int lastId = -1, lastKind = -1;
    double lastT = monoNow();
    while (!quit_) {
        {
            std::unique_lock<std::mutex> lk(renderMu_);
            renderCv_.wait_for(lk, std::chrono::milliseconds(visibleInstance_.load() >= 0 ? 33 : 100));
        }
        if (quit_) break;
        const int id = visibleInstance_.load(), kind = visibleKind_.load();
        if (id < 0 || kind < 0 || kind >= kKinds || !kPages[kind].painted) continue;
        const double now = monoNow();
        if (now - lastT < 0.030 && redraw_.load() == lastRedraw && kind == lastKind) continue;  // cap at ~30 fps
        bool rendered = false;
        {
            std::lock_guard<std::mutex> g(regMu_);
            OverlayClient* c = clients_[id];
            if (!c) continue;
            const uint32_t ver = c->graphVersion(), rd = redraw_.load();
            if (c->animating(kind) || ver != lastVersion || rd != lastRedraw || id != lastId || kind != lastKind) {
                const double t0 = monoNow(), c0 = threadCpuNow();
                int w, h;
                pageBox(kind, w, h);
                if (back_->width() != w || back_->height() != h) back_->resize(w, h);
                c->renderPicture(*back_, kind, float(std::min(0.1, now - lastT)));
                unmarkPicture(*back_, kind);
                backKind_ = kind;
                backShot_.reset();
                if (kind == kKindPreset) backShot_ = makeShot(*back_, kind, visibleTurn_.load() & 3);
                stats_.renderMs += ((monoNow() - t0) * 1000.0 - stats_.renderMs) * 0.05;
                stats_.renderCpuMs += ((threadCpuNow() - c0) * 1000.0 - stats_.renderCpuMs) * 0.05;
                ++stats_.renders;
                lastVersion = ver; lastRedraw = rd; lastId = id; lastKind = kind; lastT = now;
                rendered = true;
            }
        }
        if (rendered) {
            std::lock_guard<std::mutex> g(picMu_);
            std::swap(back_, ready_);
            std::swap(backKind_, readyKind_);
            std::swap(backShot_, readyShot_);
            ++readySeq_;
            if (!readySeq_) readySeq_ = 1;
        }
    }
}

// ---------------------------------------------------------------- diagnostics

void Overlay::log(const char* fmt, ...) {
    char msg[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    static const double t0 = monoNow();
    char line[440];
    snprintf(line, sizeof line, "[%8.3f] %s", monoNow() - t0, msg);
    std::lock_guard<std::mutex> g(logMu_);
    if (logLines_.size() < 400) logLines_.push_back(line);
    else if (logLines_.size() == 400) logLines_.push_back("... (log full)");
    logDirty_ = true;
    if (std::getenv("CTRM_LOG_STDERR")) fprintf(stderr, "ctrl-manager: %s\n", msg);
}

void Overlay::statsLine(char* buf, size_t n) const {
    snprintf(buf, n, "flips %u (seen early %u) frames %u copies %u late %u | copy %.2f ms render %.2f ms flip answered in %.2f ms (longest %.2f)",
             stats_.flips, stats_.early, stats_.frames, stats_.copies, stats_.late, stats_.copyMs, stats_.renderMs, stats_.answerMs, stats_.answerMax);
}

void Overlay::flushDiagnostics(bool force) {
    const double now = monoNow();
    std::lock_guard<std::mutex> g(logMu_);
    if (folder_.empty()) return;
    if (!force && (now - lastFlush_ < 5.0)) return;
    if (!force && !logDirty_ && stats_.copies == 0) return;
    lastFlush_ = now;
    logDirty_ = false;
    const std::string path = folder_ + "/ctrl-manager-diagnose.txt";
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return;
    fprintf(f, "CTRL Manager diagnostics (send this file with any report)\n\n");
    fprintf(f, "flips %u (seen just before their refresh %u)  frames %u  copies %u  not-free %u  page-lost %u  renders %u\n", stats_.flips, stats_.early, stats_.frames,
            stats_.copies, stats_.notFree, stats_.pageLost, stats_.renders);
    fprintf(f, "copy %.2f ms  render %.2f ms (CPU %.2f ms)  flip answered in %.2f ms (longest %.2f)  late copies %u  longest flip gap %.1f ms\n",
            stats_.copyMs, stats_.renderMs, stats_.renderCpuMs, stats_.answerMs, stats_.answerMax, stats_.late, stats_.longestGap);
    fprintf(f, "per flip: seen %.2f ms after the previous look (longest %.2f)  probe %.2f ms (longest %.2f)  copy %.2f ms (longest %.2f)  CPU share %.0f%%\n",
            stats_.flipGapMs, stats_.flipGapMax, stats_.probeMs, stats_.probeMax, stats_.flipCopyMs, stats_.flipCopyMax, stats_.cpuShare * 100.0);
    if (stats_.vblankDevice) {
        fprintf(f, "flips seen, by ms after the display's vblank:");
        for (int i = 0; i < 18; ++i) fprintf(f, " %s%u", i == 17 ? ">16:" : "", stats_.phaseHist[i]);
        fprintf(f, "\n");
    }
    fprintf(f, "\n");
    for (auto& l : logLines_) fprintf(f, "%s\n", l.c_str());
    fclose(f);
}

}  // namespace ctrm
