// CTRL Manager live-picture overlay (1.7.2, from CTRL Hymn 1.3.1): CTRL Ultra 1.2.1's (CTRL EQ 2.0's, itself CTRL Wave's, from the standalone CTRL EQ's screen technique), for pages with
// one or two live areas (src/live/live_theme.h kPages) and three page kinds told apart by their marker colours.
//
// One process-wide Overlay serves every plugin instance. Two threads:
//   * output thread: watches which buffer the display shows (page flips), finds a plugin page on screen by its marker strips (also
//     giving the page kind, the rotation and the instance number), checks the areas are not covered (probe grid), and copies the
//     latest picture into the shown buffer right after each flip, area by area, leaving the rounded corners alone;
//   * render thread: draws the picture of the page on show, up to 30 fps.
// Neither thread ever blocks the audio thread: they only read atomics and copies the instance makes without waiting.
//
// The marker strips sit inside the areas (the picture paints over them): they are read only in a buffer the MPC has just drawn,
// right after a page flip; between flips nothing but this overlay writes the shown buffer.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "canvas.h"
#include "live_theme.h"
#include "screen.h"

namespace ctrm {

class OverlayClient {
public:
    virtual ~OverlayClient() = default;
    // Draw page kind `kind`'s picture (theme::pageBox() in size, from its first area's top left) into c. dt = seconds since the
    // previous call. Called on the overlay's render thread, only while this instance's page of that kind shows.
    virtual void renderPicture(Canvas& c, int kind, float dt) = 0;
    // true while the picture moves on its own (redraw every frame); false = redraw on version change.
    virtual bool animating(int kind) = 0;
    // Changes whenever something affecting the picture changes.
    virtual uint32_t graphVersion() = 0;
    // Overlay -> instance: live painting on/off for this instance (called from the overlay's threads).
    virtual void liveChanged(bool live) = 0;
};

struct PageLocation {
    bool valid = false;
    int kind = 0;        // theme::Kind
    int turn = 0;        // 0..3 quarter turns between the UI and the scan-out buffer
    int gx = 0, gy = 0;  // the first area's top left in UI (logical) coordinates
    int instance = -1;
};

// (2.1.1) a whole page's picture ready for the screen: turned as the screen's buffer is, with the runs of each buffer row that differ
// from the skin's own page (what MPC draws there). A buffer MPC has just drawn needs only those: a few percent of the pixels, read and
// written in order, so the copy stays ahead of the scan-out
struct Shot {
    int turn = -1, rows = 0, cols = 0;
    std::shared_ptr<const Canvas> bg;               // the page it was compared with
    std::vector<uint32_t> px;
    std::vector<uint32_t> at;                       // row r's runs: at[r] .. at[r + 1]
    std::vector<std::pair<uint16_t, uint16_t>> run; // from, to (columns)
};

class Overlay {
public:
    uint32_t shotsCopied() const { return shots_.load(); }
    static Overlay& acquire();   // first call starts the threads
    static void release();       // last call stops them
    // Testing: replace the device factory (must be called before the first acquire()).
    static void setDeviceFactory(std::function<ScreenDevice*()> f);

    int attach(OverlayClient* c);  // returns instance number 0..63 (-1 if full)
    void detach(int id);
    void requestRedraw() { redraw_.fetch_add(1, std::memory_order_relaxed); }
    bool isLive(int id) const;
    // (2.0.9) the page kind on screen if it is instance id's, or -1 (any thread, never waits)
    int shownKind(int id) const {
        return id >= 0 && visibleInstance_.load(std::memory_order_relaxed) == id ? visibleKind_.load(std::memory_order_relaxed) : -1;
    }
    void setFolder(const std::string& folder);
    // the skin on show (theme.h order): its menus' plate colour is never taken for the picture. One for the process: MPC shows every
    // instance of a plugin in the skin its Plugin Skins/ui.txt names.
    void setSkin(int s) { skin_.store(s, std::memory_order_relaxed); }
    // (1.1.1) the skin's own page under area `area` of a page kind (theme::kPages[].skin), as the MPC draws it: livebg/<skin>.txt and
    // its files in the plugin folder (tools/gen_live_art.py). nullptr when that area has none or the files are missing.
    std::shared_ptr<const Canvas> background(int kind, int area);
    int skin() const { return skin_.load(std::memory_order_relaxed); }
    const PageLocation& lastPage() const { return page_; }
    uint32_t lateCopies() const { return stats_.late; }
    void statsLine(char* buf, size_t n) const;

    // ---- exposed for tests
    static bool decodeTag(const FrameBuffer& fb, int turn, int tx, int ty, bool reversed, const theme::PageGeom& g, int& id);
    static bool findPage(const FrameBuffer& fb, PageLocation& out);
    static void mapToFb(const FrameBuffer& fb, int turn, int lx, int ly, int& fx, int& fy);
    static void mapFromFb(const FrameBuffer& fb, int turn, int fx, int fy, int& lx, int& ly);
    static int cornerInset(int a, int len);   // pixels a rounded corner leaves out of line a (of len) of an area
    static constexpr int kProbes = 320;
    static void probePoint(int kind, int k, int& x, int& y);
    static int probeArea(int kind, int k, int* j, int* per);   // (1.1.8) the area probe k falls in   // probe k of a page kind, from its first area's top left

private:
    Overlay();
    ~Overlay();
    void start();
    void stop();
    void outputLoop();
    void renderLoop();
    void log(const char* fmt, ...);
    void flushDiagnostics(bool force);
    void setLive(int id, bool live);

    struct ProbeRecord { uint32_t fbId = 0; uint32_t seq = 0; int kind = -1; uint32_t v[kProbes]; std::shared_ptr<const Shot> shot; };
    int probe(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord* rec, uint32_t* firstBad);
    void copyPicture(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, ProbeRecord& rec);
    bool picturePresent(const FrameBuffer& fb, const PageLocation& p, const Canvas& pic);
    void unmarkPicture(Canvas& pic, int kind);
    void copyShot(FrameBuffer& fb, const PageLocation& p, const Canvas& pic, const std::shared_ptr<const Shot>& shot, ProbeRecord& rec);
    std::shared_ptr<const Shot> makeShot(const Canvas& pic, int kind, int turn);   // the render thread's
    std::shared_ptr<const Shot> backShot_, readyShot_, frontShot_;                 // beside the pictures
    std::vector<std::shared_ptr<Shot>> shotPool_;
    std::shared_ptr<const Canvas> shotBg_;
    int shotBgTurn_ = -1;
    std::vector<uint32_t> shotBgPx_;
    std::atomic<int> visibleTurn_{0};
    std::atomic<signed char> liveSeen_[64];         // setLive()'s last answer: the output thread must not wait for a picture being drawn
    ProbeRecord& recordFor(uint32_t fbId);

    static std::mutex globalMu_;
    static Overlay* instance_;
    static int refs_;
    static std::function<ScreenDevice*()> factory_;

    std::unique_ptr<ScreenDevice> dev_;
    std::thread outThread_, renderThread_;
    std::atomic<bool> quit_{false};

    mutable std::mutex regMu_;
    OverlayClient* clients_[64] = {};
    bool live_[64] = {};

    // pictures: render thread fills back_, swaps into ready_; output thread takes ready_ -> front_. Each canvas is one page kind's
    // (its kind beside it).
    std::mutex picMu_;
    std::unique_ptr<Canvas> back_, ready_, front_;
    int backKind_ = -1, readyKind_ = -1, frontKind_ = -1;
    uint32_t readySeq_ = 0, frontSeq_ = 0;
    std::atomic<int> visibleInstance_{-1}, visibleKind_{-1};
    std::atomic<uint32_t> redraw_{0};
    std::atomic<int> skin_{2};
    std::mutex bgMu_;
    int bgSkin_ = -1;
    std::string bgFolder_;
    std::shared_ptr<const Canvas> bg_[theme::kKinds][theme::kMaxAreas];
    std::mutex renderMu_;
    std::condition_variable renderCv_;

    PageLocation page_;
    ProbeRecord records_[6];
    int nextRecord_ = 0;

    // diagnostics
    std::mutex logMu_;
    std::string folder_;
    std::vector<std::string> logLines_;
    bool logDirty_ = false;
    double lastFlush_ = 0;
    std::atomic<uint32_t> shots_{0};                // copies that wrote only the runs (copyShot)
    struct Stats {
        uint32_t flips = 0, frames = 0, copies = 0, notFree = 0, pageLost = 0, renders = 0, late = 0, early = 0;
        double copyMs = 0, renderMs = 0, renderCpuMs = 0, answerMs = 0, answerMax = -1e9, longestGap = 0;
        double flipGapMs = 0, flipGapMax = 0, probeMs = 0, probeMax = 0, flipCopyMs = 0, flipCopyMax = 0, cpuShare = 1;
        uint32_t phaseHist[18] = {};  // flips by ms after the display's vblank (device clock)
        bool vblankDevice = false;
    } stats_;
};

}  // namespace ctrm
