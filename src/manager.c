/* CTRL Manager: CTRL plugins, presets and wavetables from the MPC's own screen.
 *
 * The screen (layout.conf, tools/gen_layout.py) is drawn by MPC from pictures and parameters: every value it shows or switches on
 * is a parameter computed in get_param() from the state below, and "display_rev" tells the wrapper when to read them again
 * (HAS_DISPLAY_REV). Nothing slow happens in set_param/get_param: a worker thread reads the drives and the download pages, and
 * downloads, checks and unpacks zips.
 *
 * Installing works as the OpenMPC Plugin Manager's does (MIT; credited in ABOUT and NOTICE.md): every zip is downloaded and
 * checked while MPC runs, then a script started with systemd-run (so it lives outside MPC's service and survives MPC stopping)
 * stops MPC, swaps the staged plugin folders in (the old folder kept until the new one is in place), and starts MPC again.
 * HTTPS goes through the system libcurl (dlopen, nothing bundled); unzip runs as a child with a clean environment.
 *
 * Test hooks (environment, never set on an MPC): CTRLM_BASE (the plugins page, default the website), CTRLM_ROOTS (drive roots,
 * ':'-separated), CTRLM_OWN_VST2 (this plugin's VST2 Plugins folder), CTRLM_GEN (1 or 2), CTRLM_WORK (the work folder). On a
 * computer (not ARM) the apply script is written but never started. */
#define _GNU_SOURCE   /* dladdr */
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <math.h>
#include <pthread.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "json.h"
#include "sha256.h"
#include "version.h"   /* CTRLM_VERSION_TEXT, from vst.json (tools/gen_params.py) */
#ifndef CTRLM_TILE
#include "live/mgr_live.h"   /* the PRESETS page's live picture */
#endif
#include "triggers.h"  /* (1.2.4) every tap button's key, sorted (tools/gen_params.py) */

/* mpc-vst-plugins wrapper/engine.h, positional */
typedef struct {
    void *(*create)(const char *data_dir);
    void (*destroy)(void *inst);
    void (*midi)(void *inst, const uint8_t *msg, int len);
    void (*set_param)(void *inst, const char *key, const char *val);
    int (*get_param)(void *inst, const char *key, char *buf, int buf_len);
    void (*render)(void *inst, int16_t *out_lr, int frames);
    void (*process)(void *inst, const int16_t *in_lr, int16_t *out_lr, int frames);
    void (*song_pos)(void *inst, double ppq, double bpm, int playing, int frames);
} mpc_engine_t;

#define SITE_URL "https://tonyalonso.tech/"   /* the website; "CTRL Manager Data/site.txt" or CTRLM_SITE points elsewhere (testing) */
#define WORK_DIR "/tmp/ctrl-manager"
#ifdef CTRLM_TILE
#define PAGE_ROWS 8      /* the tile's page is taller (tile/gen_pack.py) */
#else
#define PAGE_ROWS 7      /* (1.6.1, the user) PLUGINS rows on one page (tools/gen_params.py PAGE_ROWS); turn pages for the rest */
#endif
#define ROWS 10          /* row parameters r1..r10 (only the first PAGE_ROWS drawn since 1.6.1); rows on the PLUGINS page (tools/gen_params.py ROWS; 1.2.8: 7; 1.3.8: 8, for CTRL Ogre; 1.4.1: 9, CTRL Mini; 1.5.2: 10, CTRL Ultra) */
#define CONFIRM_LINES 6  /* item lines in the APPLY dialog (tools/gen_layout.py) */
#define PROG_FRAMES 21   /* the progress bar's pictures (tools/gen_layout.py) */
#define PATHN 1024
#define LOC_DRIVES 16   /* drives the location picker lists (locations.inc.c) */

/* ---- the CTRL plugins CTRL Manager knows (the public ones) ---- */

typedef struct {
    const char *name;    /* display name = the folder's "CTRL - VST - <name>" and plugin.json "name" */
    const char *zip;     /* zip base: <zip>-<x.y.z>-Gen<n>.zip on the download pages */
    const char *desc;
    const char *type;
    const char *icon;    /* an icon option of rN_icon (tools/gen_params.py ICONS) */
    int self;            /* CTRL Manager itself (1.2.9: always listed, so it can update itself; never REMOVE) */
    const char *with;    /* (1.7.0) installing or updating it installs or updates this plugin too (not the other way round) */
} known_t;

static const known_t KNOWN[] = {
    {"CTRL Giant", "CTRL-Giant", "Multi Oscillator Wavetable Synthesizer", "Instrument", "giant", 0, NULL},
    {"CTRL MixBus", "CTRL-MixBus", "Essential mixing and processing tools unified in one plugin", "Mixing", "mixbus", 0, NULL},
    {"CTRL Duck", "CTRL-Duck", "Sidechain ducking plugin with send, receive, EQ and filter controls", "Mixing", "duck", 0, NULL},
    {"CTRL DJ", "CTRL-DJ", "A multi-FX plugin inspired by the effects found on industry standard club DJ mixers.", "FX", "dj", 0, NULL},   /* (1.2.6, the user's text) */
    {"CTRL Hymn", "CTRL-Hymn", "A fully synthesized 64-voice string machine", "Instrument", "hymn", 0, NULL},   /* (1.2.8, from its catalog text) */
    {"CTRL MultiBand", "CTRL-MultiBand", "A 3-band compressor that pushes each band down above the threshold and pulls it up below it",
     "Compressor", "multiband", 0, NULL},   /* (1.3.4, the user) */
    {"CTRL Ogre", "CTRL-Ogre", "A compact synth with three VCO models, a sub, noise, filters, FX and deep modulation", "Instrument",
     "ogre", 0, NULL},   /* (1.3.8; 1.3.9: the user's text, shortened to fit) */
    {"CTRL Mini", "CTRL-Mini", "A compact wavetable synth with a sub, noise, per-voice filters, FX and deep modulation", "Instrument",
     "mini", 0, NULL},   /* (1.4.1, the user) */
    {"CTRL Ultra", "CTRL-Ultra", "A warm virtual analog synth with two oscillators, digital waves, a sub, a filter, FX and a patch bay",
     "Instrument", "ultra", 0, NULL},   /* (1.5.2, the user) */
    {"CTRL Brick", "CTRL-Brick", "Maximum loudness. Zero unwanted distortion. Pushes your sound to the limit, clarity intact",
     "Mastering", "brick", 0, NULL},   /* (1.6.1, the user's text, shortened to fit) */
    {"CTRL EQ", "CTRL-EQ", "A 7-band visual parametric EQ with custom filter slopes, sidechaining and visual controls", "Mixing",
     "eq", 0, NULL},   /* (1.6.1, the user's text, shortened to fit) */
    {"CTRL Wave", "CTRL-Wave", "A live waveform of your track, coloured by frequency and synced to the beat, drawn on the MPC screen",
     "Utility", "wave", 0, NULL},   /* (1.6.2: its logo and docs/preview.png in) */
    {"CTRL 1776", "CTRL-1776", "A FET compressor with two live VU meters, the classic ratios and ALL, and a detector you can EQ",
     "Compressor", "1776", 0, NULL},   /* (1.6.5: from its catalog summary, shortened to fit) */
    {"CTRL Deres", "CTRL-Deres", "Finds harsh resonances and turns down just those frequencies, live, on a graph", "Mixing",
     "deres", 0, NULL},   /* (1.6.5: from its manual) */
    {"CTRL Lama", "CTRL-Lama", "Distortion, bit crusher, 33 filters, flanger, bass boost and compressor, with tempo-synced LFOs",
     "FX", "lama", 0, NULL},   /* (1.6.5: from its catalog summary) */
    {"CTRL Space", "CTRL-Space", "Reverb with a tempo-synced echo in front: ROOM, HALL and SPACE types, freeze and movement", "FX",
     "space", 0, NULL},   /* (1.6.5: from its catalog summary) */
    {"CTRL Wide", "CTRL-Wide", "Stereo widener that disappears in mono: size, speed, cuts, width, bass mono and a mono check",
     "Mixing", "wide", 0, NULL},   /* (1.6.5: from its catalog summary) */
    {"CTRL Peak", "CTRL-Peak", "A four-band transient shaper: more or less punch in each band, with a live display", "Mixing",
     "peak", 0, NULL},   /* (1.7.0) */
    {"CTRL Deck", "CTRL-Deck", "Four DJ decks and a mixer in sync with your project: hot cues, loops, stems and effects", "Instrument",
     "deck", 0, "CTRL Deck Route"},   /* (1.7.0) */
    {"CTRL Deck Route", "CTRL-Deck-Route", "Sends a track to one or two CTRL Duck buses and plays another bus in its place", "Utility",
     "deckroute", 0, NULL},   /* (1.7.0) */
    {"CTRL Manager", "CTRL-Manager", "Install CTRL plugins, presets and wavetables", "Utility", "manager", 1, NULL},
#ifndef CTRLM_TILE   /* (1.7.3, the user) the launcher tile: not a plugin, see is_tile(). The tile itself updates on its UTILITY page */
    {"CTRL Manager App", "CTRL-Manager-Tile", "CTRL Manager over your open project, from MPC's mode menu (needs MPC OS 3.11)", "Utility", "tile", 0, NULL},
#endif
};
#define NKNOWN ((int)(sizeof KNOWN / sizeof KNOWN[0]))

/* (1.7.3) CTRL Manager's launcher tile: one zip for both Gens (no "-Gen<n>" in its name), <drive>/Launchers/CTRL Manager instead of a folder in
 * VST2 Plugins (its inst_vst2 is that folder itself), and no MPC restart: MPC reads the Launchers folders when its mode menu opens */
static int is_tile(int k) { return !strcmp(KNOWN[k].icon, "tile"); }

/* (1.3.9) a CTRL plugin CTRL Manager knows as an instrument (its KNOWN type): uploads ask for a TYPE, presets go to Instruments
 * (1.3.8 listed CTRL Giant and CTRL Hymn by name, so CTRL Ogre's uploads said "Not needed for effects") */
static int known_instrument(const char *name)
{
    for (int i = 0; i < NKNOWN; i++) if (!strcmp(KNOWN[i].name, name)) return !strcmp(KNOWN[i].type, "Instrument");
    return 0;
}

/* (1.5.2: ten rows, "r10_" too) a PLUGINS row's key "r<n>_<field>", n 1..ROWS: the row's index (0-based), *field after the '_';
 * -1 if key is not one */
static int row_key(const char *key, const char **field)
{
    if (key[0] != 'r' || !isdigit((unsigned char)key[1])) return -1;
    int n = 0, i = 1;
    while (isdigit((unsigned char)key[i]) && i < 4) n = n * 10 + (key[i++] - '0');
    if (key[i] != '_' || n < 1 || n > ROWS) return -1;
    *field = key + i + 1;
    return n - 1;
}

typedef struct { int a, b, c; } ver_t;

typedef struct {
    char inst[16];          /* installed version text, "" = not installed */
    char inst_vst2[PATHN];  /* the VST2 Plugins folder holding the copy we manage */
    int ncopies;            /* copies found on all drives */
    ver_t online;           /* newest zip for this MPC's Gen the PLUGINS page offers (a = -1: none found): online_rel or online_any */
    char url[PATHN];
    ver_t online_rel, online_any;   /* (1.1.8) the newest release (version ending in 0) and the newest of all (betas: 1-9) */
    char url_rel[PATHN], url_any[PATHN];
    int queued;
    int along;              /* (1.7.0) queued because the plugin it comes with is (known_t with) */
    int remove;             /* (1.1.9) queued for removal (REMOVE): every copy of its folder goes at APPLY */
} pstate_t;

enum { J_NONE, J_REFRESH, J_PREPARE, J_DOWNLOAD, J_PREVIEW, J_ACCOUNT, J_UPLOAD, J_WTLOAD, J_WTWRITE, J_SKIN, J_LOCAL, J_HEAR, J_PDEL, J_APP, J_TSAVE, J_TREAD, J_TUPD };   /* (J_APP: YES to the question about the tile; the last three: the tile's CREATOR, its own update) */
enum { K_OK, K_ERR };

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    pthread_t th;
    int th_on, quit, job, busy;
    unsigned rev;

    int gen;                 /* 1 = Gen 1 (armv7), 2 = Gen 2 (aarch64) */
    char base[PATHN];        /* the plugins page */
    char work[PATHN];
    char own_vst2[PATHN];    /* the VST2 Plugins folder this plugin runs from ("" unknown) */
    char roots[PATHN];       /* CTRLM_ROOTS, or "" for the MPC's drives */
    int online;              /* the download pages were read */
    int beta;                /* (1.1.8) the PLUGINS page's BETA: offer beta versions (ending in 1-9) too; off by default; kept in
                              * CTRL Manager Data/beta.txt (there = on) */
    pstate_t p[NKNOWN];
    int rows[PAGE_ROWS], nrows;   /* KNOWN index shown on each row of the page */
    int page;                /* (1.6.1) the PLUGINS page shown (kept over REFRESH, BETA, UPDATE ALL and APPLY) */

    char status[200];
    int kind;
    float progress;          /* < 0: no bar */
    int confirm;             /* the APPLY dialog is open */
    int ask;                 /* (1.7.5; 1.7.6: over every page) the question about the launcher tile: 1 asked, 2 answered YES: how it goes */
    int app_no, app_go, app_only, app_done;   /* NOT NOW until the screen closes; YES waits for the worker; do_prepare() does only the tile; 0 at work, 1 added, 2 failed */
    char cline[CONFIRM_LINES][100];
    char fetch_err[160];
    char after[200];         /* the last APPLY's result, shown again once the first refresh is done */
    int after_kind;
    char site[PATHN];        /* the website, ending in "/" */
    long long created_ms;    /* when this instance was made (a project restoring its values comes right after) */
    long long fld_on_ms[3], fld_act_ms[3];   /* the filter fields: the last "on" seen, the last tap acted on (see mgr_set_param) */
    long long trig_on_ms[NTRIGGERS], trig_act_ms[NTRIGGERS];   /* (1.2.4) every tap button: the same, see mgr_set_param */
    long long flash_until[NTRIGGERS];   /* (1.2.4) a tapped button lit until then ("<key>_fl"; 0 = not lit) */
    struct ps_state *ps;     /* the PRESETS page (presets.inc.c) */
    struct acc_state *acc;   /* the ACCOUNT page (account.inc.c) */
    struct up_state *up;     /* uploading (upload.inc.c) */
    struct wt_state *wt;     /* the WAVETABLES page (wavetables.inc.c) */
    struct bp_state *bp;     /* the PRESETS page in CTRL Giant's style (bpage.inc.c) */
    char loc[3][PATHN];      /* the ABOUT page's file locations (locations.inc.c): a chosen drive each, "" default */
    char loc_drv[LOC_DRIVES][PATHN];   /* the drives the location picker lists */
    int nloc_drv, loc_which;
    char dskin[16];          /* (1.2.7) the Default Plugin Skin ("asheville", "beta", "manager"; "" not chosen): CTRL Manager Data/skin.txt */
    char dskin_msg[200];     /* what applying it did (the ABOUT page) */
    int dskin_pending;       /* chosen while the worker was busy: done after its job */
#ifdef CTRLM_TILE
    int t_restart, t_new;    /* the launcher tile (tile/): the open dialog's APPLY restarts MPC; it installs a plugin new to this MPC */
    char t_note[2][120];     /* the dialog's note */
    struct { ver_t any, rel; char url_any[PATHN], url_rel[PATHN]; } t_on, t_read;   /* the newest tiles on the website, as KNOWN's (a = -1: none); t_read: the worker's, being read */
    int t_ready, t_err;      /* a newer tile is unpacked and waits for REOPEN; t_msg is an error */
    char t_msg[220];         /* UTILITY: what the update did */
#endif
} mgr_t;

/* ---- small helpers ---- */

static void bump(mgr_t *m) { m->rev++; }

static void say_locked(mgr_t *m, int kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->status, sizeof m->status, fmt, ap);
    va_end(ap);
    m->kind = kind;
    bump(m);
}

static void say(mgr_t *m, int kind, const char *fmt, ...) {
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&m->mu);
    say_locked(m, kind, "%s", b);
    pthread_mutex_unlock(&m->mu);
}

static void logf_(const mgr_t *m, const char *fmt, ...) {
    char path[PATHN + 32];
    snprintf(path, sizeof path, "%s/manager.log", m->work);
    FILE *f = fopen(path, "a");
    if (!f) return;
    time_t t = time(NULL);
    char ts[32];
    strftime(ts, sizeof ts, "%F %T", localtime(&t));
    fprintf(f, "%s ", ts);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static int is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
static int is_file(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }
static int shell_safe(const char *s) { return !strpbrk(s, "'\\\n`$\""); }   /* fits in a single-quoted shell word */

static char *slurp(const char *path, size_t max, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = malloc(max + 1);
    size_t n = b ? fread(b, 1, max, f) : 0;
    fclose(f);
    if (!b) return NULL;
    b[n] = 0;
    if (len) *len = n;
    return b;
}

/* A child with MPC's LD_PRELOAD and the rest of its environment dropped; its output goes to `out` (or the log). */
static int run_to(const mgr_t *m, char *const argv[], const char *out) {
    static char *const env[] = {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/root", NULL};
    char logp[PATHN + 32];
    snprintf(logp, sizeof logp, "%s/manager.log", m->work);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, out ? out : logp, O_WRONLY | O_CREAT | (out ? O_TRUNC : O_APPEND), 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    pid_t pid;
    int rc = posix_spawnp(&pid, argv[0], &fa, NULL, argv, env);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) { logf_(m, "spawn %s: %s", argv[0], strerror(rc)); return -1; }
    int st;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static int rm_rf(const mgr_t *m, const char *path) {
    if (!path[0] || !strcmp(path, "/")) return -1;
    char *argv[] = {"rm", "-rf", (char *)path, NULL};
    return run_to(m, argv, NULL);
}

static void dirname_of(const char *path, char *out, size_t n) {
    snprintf(out, n, "%s", path);
    char *s = strrchr(out, '/');
    if (s && s != out) *s = 0;
    else if (s) s[1] = 0;
}

/* ---- versions ---- */

static int parse_ver(const char *s, ver_t *v) {
    int a, b, c, k = 0;
    if (sscanf(s, "%d.%d.%d%n", &a, &b, &c, &k) != 3 || a < 0 || b < 0 || c < 0) return 0;
    v->a = a, v->b = b, v->c = c;
    return k;
}
static int ver_cmp(ver_t x, ver_t y) { return x.a != y.a ? (x.a < y.a ? -1 : 1) : x.b != y.b ? (x.b < y.b ? -1 : 1) : x.c != y.c ? (x.c < y.c ? -1 : 1) : 0; }
static void ver_text(ver_t v, char *b, size_t n) { snprintf(b, n, "%d.%d.%d", v.a, v.b, v.c); }

static int has_update(const pstate_t *p) {
    ver_t iv;
    return p->inst[0] && p->online.a >= 0 && parse_ver(p->inst, &iv) && ver_cmp(iv, p->online) < 0;
}
static int can_install(const pstate_t *p) { return !p->inst[0] && p->online.a >= 0; }

/* ---- just enough JSON for plugin.json: the string value of a top-level key ---- */

static int json_str(const char *js, const char *key, char *out, size_t n) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(js, pat);
    out[0] = 0;
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p++ != ':') return 0;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p++ != '"') return 0;
    size_t o = 0;
    for (; *p && *p != '"' && o + 1 < n; p++) {
        if (*p == '\\' && p[1]) p++;
        out[o++] = *p;
    }
    out[o] = 0;
    return *p == '"';
}

/* ---- the drives ---- */

static void own_vst2_dir(char *out, size_t n) {
    const char *e = getenv("CTRLM_OWN_VST2");
    if (e) { snprintf(out, n, "%s", e); return; }
    Dl_info di;
    out[0] = 0;
    if (dladdr((void *)own_vst2_dir, &di) && di.dli_fname && di.dli_fname[0] == '/') {
        char d[PATHN];
        dirname_of(di.dli_fname, d, sizeof d);   /* .../VST2 Plugins/CTRL - VST - CTRL Manager */
        dirname_of(d, out, n);                   /* .../VST2 Plugins */
        if (strcmp(strrchr(out, '/') ? strrchr(out, '/') + 1 : out, "VST2 Plugins")) out[0] = 0;
    }
}

/* every "<root>/VST2 Plugins" folder, root by root */
static int vst2_dirs(const mgr_t *m, char out[][PATHN], int max) {
    static const char *def[] = {"/storage", "/nvme", "/media/*", "/mnt/*"};
    char list[PATHN];
    const char *pats[32];
    int np = 0;
    if (m->roots[0]) {
        snprintf(list, sizeof list, "%s", m->roots);
        for (char *s = strtok(list, ":"); s && np < 32; s = strtok(NULL, ":")) pats[np++] = s;
    } else
        for (int i = 0; i < 4; i++) pats[np++] = def[i];
    int k = 0;
    for (int i = 0; i < np && k < max; i++) {
        glob_t g;
        if (glob(pats[i], GLOB_NOSORT, NULL, &g) != 0) continue;
        for (size_t j = 0; j < g.gl_pathc && k < max; j++) {
            char d[PATHN];
            snprintf(d, sizeof d, "%s/VST2 Plugins", g.gl_pathv[j]);
            int dup = 0;
            for (int q = 0; q < k; q++) dup |= !strcmp(out[q], d);
            if (!dup && is_dir(d)) snprintf(out[k++], PATHN, "%s", d);
        }
        globfree(&g);
    }
    return k;
}

static int drive_roots(const mgr_t *m, char out[][PATHN], int max);   /* locations.inc.c */
typedef struct { char dir[PATHN], ver[16]; } tilecopy_t;
#define MAX_TILES 8
/* every copy of the tile: a folder in a Launchers folder MPC looks in (a drive's own, or its MPC/Force Documents') */
static int find_tiles(const mgr_t *m, tilecopy_t *out, int max) {
    static const char *const IN[] = {"", "/MPC Documents", "/Force Documents"};
    char roots[16][PATHN];
    int nr = drive_roots(m, roots, 16), n = 0;
    for (int i = 0; i < nr * 3 && n < max; i++) {
        char d[PATHN * 2], p[PATHN * 3], name[64];
        snprintf(d, sizeof d, "%s%s/Launchers", roots[i / 3], IN[i % 3]);
        DIR *dp = opendir(d);
        struct dirent *e;
        while (dp && n < max && (e = readdir(dp))) {
            tilecopy_t *t = &out[n];
            ver_t v;
            if (e->d_name[0] == '.' || snprintf(t->dir, PATHN, "%s/%s", d, e->d_name) >= PATHN) continue;
            snprintf(p, sizeof p, "%s/tile.json", t->dir);
            char *js = slurp(p, 65536, NULL);
            if (js) n += json_str(js, "name", name, sizeof name) && !strcmp(name, "CTRL Manager tile") && json_str(js, "version", t->ver, sizeof t->ver) && parse_ver(t->ver, &v);
            else {   /* the test tiles before 1.0.8 had no number */
                snprintf(p, sizeof p, "%s/tile-gen1", t->dir);
                int old = is_file(p);
                snprintf(p, sizeof p, "%s/pages.bin", t->dir);
                if (old && is_file(p)) snprintf(t->ver, sizeof t->ver, "1.0.7"), n++;
            }
            free(js);
        }
        if (dp) closedir(dp);
    }
    return n;
}

static void scan_installed(mgr_t *m) {
    char dirs[16][PATHN];
    int nd = vst2_dirs(m, dirs, 16);
    for (int i = 0; i < NKNOWN; i++) {
        pstate_t *p = &m->p[i];
        char inst[16] = "", where[PATHN] = "";
        int copies = 0;
        if (is_tile(i)) {
            tilecopy_t *t = calloc(MAX_TILES, sizeof *t);
            char own[PATHN];
            dirname_of(m->own_vst2, own, sizeof own);
            copies = t ? find_tiles(m, t, MAX_TILES) : 0;
            for (int d = 0; d < copies; d++)
                if (!where[0] || (!strncmp(t[d].dir, own, strlen(own)) && t[d].dir[strlen(own)] == '/' && strncmp(where, own, strlen(own))))
                    memcpy(inst, t[d].ver, sizeof inst), memcpy(where, t[d].dir, sizeof where);
            free(t);
        }
        for (int d = 0; d < nd && !is_tile(i); d++) {
            char pj[PATHN * 2];
            snprintf(pj, sizeof pj, "%s/CTRL - VST - %s/plugin.json", dirs[d], KNOWN[i].name);
            char *js = slurp(pj, 65536, NULL);
            if (!js) continue;
            char name[64], ver[16];
            ver_t v;
            if (json_str(js, "name", name, sizeof name) && !strcmp(name, KNOWN[i].name) && json_str(js, "version", ver, sizeof ver) &&
                parse_ver(ver, &v)) {
                copies++;
                /* the copy on this plugin's own drive wins, else the first found */
                if (!where[0] || !strcmp(dirs[d], m->own_vst2)) {
                    snprintf(inst, sizeof inst, "%s", ver);
                    snprintf(where, sizeof where, "%s", dirs[d]);
                }
            }
            free(js);
        }
        pthread_mutex_lock(&m->mu);
        snprintf(p->inst, sizeof p->inst, "%s", inst);
        snprintf(p->inst_vst2, sizeof p->inst_vst2, "%s", where);
        p->ncopies = copies;
        bump(m);
        pthread_mutex_unlock(&m->mu);
    }
}

/* ---- fetching: file:// read directly (testing), anything else over HTTPS with the system libcurl ---- */

typedef void CURL;
static struct {
    int tried, ok;
    CURL *(*init)(void);
    int (*setopt)(CURL *, int, ...);
    int (*perform)(CURL *);
    void (*cleanup)(CURL *);
    const char *(*strerror)(int);
    void *(*slist_append)(void *, const char *);   /* (1.0.7: the website's API: headers, POST bodies, status codes) */
    void (*slist_free_all)(void *);
    int (*getinfo)(CURL *, int, ...);
} cu;
static pthread_mutex_t cu_mu = PTHREAD_MUTEX_INITIALIZER;
enum { CU_WRITEDATA = 10001, CU_URL = 10002, CU_USERAGENT = 10018, CU_CAINFO = 10065, CU_WRITEFUNCTION = 20011,
       CU_XFERINFOFUNCTION = 20219, CU_XFERINFODATA = 10057, CU_NOPROGRESS = 43, CU_FAILONERROR = 45,
       CU_FOLLOWLOCATION = 52, CU_CONNECTTIMEOUT = 78, CU_TIMEOUT = 13, CU_LOW_SPEED_LIMIT = 19, CU_LOW_SPEED_TIME = 20,
       CU_RESUME_FROM_LARGE = 30116, CU_HTTPHEADER = 10023, CU_POSTFIELDS = 10015, CU_POSTFIELDSIZE = 60,
       CU_INFO_RESPONSE_CODE = 0x200002 };

static int curl_load(void) {
    pthread_mutex_lock(&cu_mu);
    if (!cu.tried) {
        cu.tried = 1;
        void *h = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
        if (h) {
            cu.init = (CURL * (*)(void)) dlsym(h, "curl_easy_init");
            cu.setopt = (int (*)(CURL *, int, ...))dlsym(h, "curl_easy_setopt");
            cu.perform = (int (*)(CURL *))dlsym(h, "curl_easy_perform");
            cu.cleanup = (void (*)(CURL *))dlsym(h, "curl_easy_cleanup");
            cu.strerror = (const char *(*)(int))dlsym(h, "curl_easy_strerror");
            cu.slist_append = (void *(*)(void *, const char *))dlsym(h, "curl_slist_append");
            cu.slist_free_all = (void (*)(void *))dlsym(h, "curl_slist_free_all");
            cu.getinfo = (int (*)(CURL *, int, ...))dlsym(h, "curl_easy_getinfo");
            cu.ok = cu.init && cu.setopt && cu.perform && cu.cleanup && cu.strerror && cu.slist_append && cu.slist_free_all && cu.getinfo;
        }
    }
    pthread_mutex_unlock(&cu_mu);
    return cu.ok;
}

typedef struct { char *buf; size_t len, cap; FILE *f; } sink_t;

static size_t on_data(char *p, size_t sz, size_t n, void *ud) {
    sink_t *s = ud;
    size_t k = sz * n;
    if (s->f) return fwrite(p, 1, k, s->f);
    if (s->len + k + 1 > s->cap) {
        if (s->len + k > (16u << 20)) return 0;   /* a page is never this big */
        size_t cap = (s->len + k + 1) * 2;
        char *b = realloc(s->buf, cap);
        if (!b) return 0;
        s->buf = b, s->cap = cap;
    }
    memcpy(s->buf + s->len, p, k);
    s->len += k;
    s->buf[s->len] = 0;
    return k;
}

typedef struct { mgr_t *m; const char *label; long long base; int pct; } prog_t;

static int on_progress(void *ud, long long total, long long now, long long ut, long long un) {
    prog_t *g = ud;
    (void)ut, (void)un;
    if (g->label && total > 0) {
        int pct = (int)((g->base + now) * 100 / (g->base + total));
        if (pct != g->pct) {
            g->pct = pct;
            pthread_mutex_lock(&g->m->mu);
            g->m->progress = pct / 100.0f;
            say_locked(g->m, K_OK, "Downloading %s  \xc2\xb7  %d%%", g->label, pct);
            pthread_mutex_unlock(&g->m->mu);
        }
    }
    return g->m->quit;
}

/* url to memory (s->f NULL) or a file, resuming from byte `from`; 0 on success. `page`: a short timeout. */
static int fetch(mgr_t *m, const char *url, sink_t *s, const char *label, long long from, int page) {
    m->fetch_err[0] = 0;
    if (!strncmp(url, "file://", 7)) {
        char path[PATHN];
        snprintf(path, sizeof path, "%s%s", url + 7, url[strlen(url) - 1] == '/' ? "index.html" : "");
        for (char *q = strstr(path, "%20"); q; q = strstr(path, "%20")) { *q = ' '; memmove(q + 1, q + 3, strlen(q + 3) + 1); }
        FILE *f = fopen(path, "rb");   /* streamed: a plugin's zip can be well over 100 MB (CTRL Giant 1.7.1: 136 MB) */
        if (!f) { snprintf(m->fetch_err, sizeof m->fetch_err, "not found"); return -1; }
        if (from > 0) fseek(f, (long)from, SEEK_SET);
        static char chunk[1 << 16];
        size_t k;
        int ok = 1;
        while (ok && (k = fread(chunk, 1, sizeof chunk, f)) > 0) ok = on_data(chunk, 1, k, s) == k;
        fclose(f);
        return ok ? 0 : -1;
    }
    if (!curl_load()) { snprintf(m->fetch_err, sizeof m->fetch_err, "no internet library on this MPC (libcurl)"); return -1; }
    prog_t g = {m, label, from, -1};
    CURL *c = cu.init();
    if (!c) return -1;
    char ua[64];
    snprintf(ua, sizeof ua, "CTRL Manager/%s (MPC; Gen%d)", CTRLM_VERSION_TEXT, m->gen);
    cu.setopt(c, CU_URL, url);
    cu.setopt(c, CU_FOLLOWLOCATION, 1L);
    cu.setopt(c, CU_FAILONERROR, 1L);
    cu.setopt(c, CU_USERAGENT, ua);
    if (is_file("/etc/ssl/certs/ca-certificates.crt")) cu.setopt(c, CU_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    cu.setopt(c, CU_CONNECTTIMEOUT, 15L);
    cu.setopt(c, CU_TIMEOUT, page ? 15L : 1800L);
    cu.setopt(c, CU_LOW_SPEED_LIMIT, 100L);
    cu.setopt(c, CU_LOW_SPEED_TIME, 60L);
    if (from > 0) cu.setopt(c, CU_RESUME_FROM_LARGE, (long long)from);
    cu.setopt(c, CU_WRITEFUNCTION, on_data);
    cu.setopt(c, CU_WRITEDATA, s);
    cu.setopt(c, CU_NOPROGRESS, 0L);
    cu.setopt(c, CU_XFERINFOFUNCTION, on_progress);
    cu.setopt(c, CU_XFERINFODATA, &g);
    int rc = cu.perform(c);
    if (rc) {
        logf_(m, "fetch %s: %s", url, cu.strerror(rc));
        snprintf(m->fetch_err, sizeof m->fetch_err, "%s", cu.strerror(rc));
    }
    cu.cleanup(c);
    return rc ? -1 : 0;
}

/* ---- the download pages: which zips exist ---- */
#ifdef CTRLM_TILE
static void tile_offer(mgr_t *m, const char *url);   /* tile/src/tile_engine.inc.c: is it the tile's own zip? */
#endif

/* link relative to page, spaces as %20 */
static void resolve(const char *page, const char *link, char *out, size_t n) {
    char abs[PATHN * 2];
    const char *sch = strstr(page, "://");
    size_t host_end = sch ? (size_t)(strchr(sch + 3, '/') ? strchr(sch + 3, '/') - page : (long)strlen(page)) : 0;
    if (strstr(link, "://")) snprintf(abs, sizeof abs, "%s", link);
    else if (link[0] == '/' && link[1] == '/') snprintf(abs, sizeof abs, "https:%s", link);
    else if (link[0] == '/') snprintf(abs, sizeof abs, "%.*s%s", (int)host_end, page, link);
    else {
        const char *slash = strrchr(page, '/');
        int keep = slash && (size_t)(slash - page) >= host_end ? (int)(slash - page + 1) : (int)strlen(page);
        snprintf(abs, sizeof abs, "%.*s%s%s", keep, page, keep == (int)strlen(page) ? "/" : "", link);
    }
    /* the path: drop "./" and resolve "../" */
    char *path = strstr(abs, "://");
    path = path ? strchr(path + 3, '/') : abs;
    if (path) {
        char seg[PATHN * 2], *parts[256];
        int np = 0;
        snprintf(seg, sizeof seg, "%s", path + 1);
        char *q = strpbrk(seg, "?#");
        if (q) *q = 0;
        int trail = seg[0] && seg[strlen(seg) - 1] == '/';
        for (char *t = strtok(seg, "/"); t && np < 256; t = strtok(NULL, "/")) {
            if (!strcmp(t, ".")) continue;
            if (!strcmp(t, "..")) { if (np) np--; continue; }
            parts[np++] = t;
        }
        char tail[PATHN * 2] = "/";
        for (int i = 0; i < np; i++) {
            strncat(tail, parts[i], sizeof tail - strlen(tail) - 1);
            if (i + 1 < np || trail) strncat(tail, "/", sizeof tail - strlen(tail) - 1);
        }
        snprintf(path, sizeof abs - (size_t)(path - abs), "%s", tail);
    }
    size_t o = 0;
    for (const char *s = abs; *s && o + 4 < n; s++) {
        if (*s == ' ') { memcpy(out + o, "%20", 3); o += 3; }
        else if (!strncmp(s, "&amp;", 5)) { out[o++] = '&'; s += 4; }
        else out[o++] = *s;
    }
    out[o] = 0;
}

/* "CTRL-Giant-1.7.1-Gen2.zip" (spaces as %20 or + allowed after the base) -> known index, version, gen (0: any); -1 if not one */
static int match_zip(const char *url, ver_t *v, int *gen) {
    const char *b = strrchr(url, '/');
    b = b ? b + 1 : url;
    char name[256];
    size_t o = 0;
    for (const char *s = b; *s && *s != '?' && *s != '#' && o + 1 < sizeof name; s++) {
        if (!strncmp(s, "%20", 3)) { name[o++] = ' '; s += 2; }
        else name[o++] = *s == '+' ? ' ' : *s;
    }
    name[o] = 0;
    for (int i = 0; i < NKNOWN; i++) {
        size_t zl = strlen(KNOWN[i].zip);
        if (strncasecmp(name, KNOWN[i].zip, zl) || name[zl] != '-') continue;
        const char *s = name + zl + 1;
        while (*s == ' ') s++;
        int k = parse_ver(s, v);
        if (!k) continue;
        s += k;
        if (is_tile(i)) {   /* (1.7.3) one zip for both */
            if (strcasecmp(s, ".zip")) continue;
            *gen = 0;
            return i;
        }
        if (strncasecmp(s, "-Gen", 4) || (s[4] != '1' && s[4] != '2') || strcasecmp(s + 5, ".zip")) continue;
        *gen = s[4] - '0';
        return i;
    }
    return -1;
}

static void read_links(mgr_t *m, const char *page, const char *html, ver_t *best, char urls[][PATHN], ver_t *rel, char rurls[][PATHN]) {
    for (const char *p = html; (p = strcasestr(p, "href")); ) {
        p += 4;
        while (*p == ' ') p++;
        if (*p != '=') continue;
        p++;
        while (*p == ' ') p++;
        char q = *p;
        if (q != '"' && q != '\'') continue;
        const char *e = strchr(++p, q);
        if (!e || e - p >= PATHN) continue;
        char link[PATHN], url[PATHN];
        snprintf(link, sizeof link, "%.*s", (int)(e - p), p);
        resolve(page, link, url, sizeof url);
        ver_t v;
        int gen = -1, i = match_zip(url, &v, &gen);
#ifdef CTRLM_TILE
        tile_offer(m, url);
#endif
        if (!gen) gen = m->gen;
        if (i >= 0 && gen == m->gen && (best[i].a < 0 || ver_cmp(v, best[i]) > 0)) {
            best[i] = v;
            snprintf(urls[i], PATHN, "%s", url);
        }
        if (i >= 0 && gen == m->gen && v.c == 0 && (rel[i].a < 0 || ver_cmp(v, rel[i]) > 0)) {   /* a release: x.y.0 */
            rel[i] = v;
            snprintf(rurls[i], PATHN, "%s", url);
        }
        p = e + 1;
    }
}

/* (1.1.8) what the PLUGINS page offers: the newest release, or with BETA on the newest of all; mu held */
static void pick_online(mgr_t *m) {
    for (int i = 0; i < NKNOWN; i++) {
        pstate_t *p = &m->p[i];
        p->online = m->beta ? p->online_any : p->online_rel;
        snprintf(p->url, sizeof p->url, "%s", m->beta ? p->url_any : p->url_rel);
    }
}

/* (1.2.1) the site's list of every plugin zip in /wiki/plugins/download/ (mpc.php?action=plugins):
 * betas are there but not linked on the page (testers get emailed links; every CTRL Manager user may have them, the user's call).
 * Tolerant: every quoted string in the answer that is a plugin zip's name (or ends in one) counts, found in download/. */
static int read_listing(mgr_t *m, const char *js, ver_t *best, char urls[][PATHN], ver_t *rel, char rurls[][PATHN]) {
    int found = 0;
    for (const char *p = js; (p = strchr(p, '"')); ) {
        const char *e = strchr(++p, '"');
        if (!e) break;
        if (e - p < PATHN / 2) {
            char str[PATHN], url[PATHN * 2];
            snprintf(str, sizeof str, "%.*s", (int)(e - p), p);
            ver_t v;
            int gen = -1, i = match_zip(str, &v, &gen);
            const char *bn = strrchr(str, '/') ? strrchr(str, '/') + 1 : str;
            snprintf(url, sizeof url, "%sdownload/%s", m->base, bn);
#ifdef CTRLM_TILE
            tile_offer(m, url);
#endif
            if (i >= 0 && (gen == m->gen || !gen)) {
                if (best[i].a < 0 || ver_cmp(v, best[i]) > 0) { best[i] = v; snprintf(urls[i], PATHN, "%s", url); }
                if (v.c == 0 && (rel[i].a < 0 || ver_cmp(v, rel[i]) > 0)) { rel[i] = v; snprintf(rurls[i], PATHN, "%s", url); }
                found++;
            }
        }
        p = e + 1;
    }
    return found;
}

static void read_online(mgr_t *m) {
    ver_t best[NKNOWN], rel[NKNOWN];
    char (*urls)[PATHN] = calloc(NKNOWN, PATHN), (*rurls)[PATHN] = calloc(NKNOWN, PATHN);
    if (!urls || !rurls) { free(urls); free(rurls); return; }
    for (int i = 0; i < NKNOWN; i++) best[i].a = rel[i].a = -1;
#ifdef CTRLM_TILE
    m->t_read.any.a = m->t_read.rel.a = -1;
#endif
    char pages[2][PATHN];
    snprintf(pages[0], PATHN, "%s", m->base);
    snprintf(pages[1], PATHN, "%sdownload/", m->base);   /* the folder, in case it lists its files */
    int read = 0;
    for (int k = 0; k < 2; k++) {
        sink_t s = {0};
        if (fetch(m, pages[k], &s, NULL, 0, 1) == 0 && s.buf) {
            read++;
            read_links(m, pages[k], s.buf, best, urls, rel, rurls);
        } else if (k == 0)
            logf_(m, "plugins page: %s", m->fetch_err);
        free(s.buf);
    }
    {   /* (1.2.1) the site's list of all the zips, betas included (a site without it yet: the page's links only) */
        char api[PATHN * 2];
        const char *e = getenv("CTRLM_PLUGINS");
        if (e) snprintf(api, sizeof api, "%s", e);
        else snprintf(api, sizeof api, "%splugins/presets/api/mpc.php?action=plugins", m->site);
        sink_t s = {0};
        if (fetch(m, api, &s, NULL, 0, 1) == 0 && s.buf) {
            int k = read_listing(m, s.buf, best, urls, rel, rurls);
            if (k) read++;
            logf_(m, "plugins list: %d zips for this Gen", k);
        } else
            logf_(m, "plugins list: not there (%s)", m->fetch_err);
        free(s.buf);
    }
    pthread_mutex_lock(&m->mu);
    m->online = read > 0;
#ifdef CTRLM_TILE
    m->t_on = m->t_read;
#endif
    for (int i = 0; i < NKNOWN; i++) {
        m->p[i].online_any = best[i], m->p[i].online_rel = rel[i];
        snprintf(m->p[i].url_any, sizeof m->p[i].url_any, "%s", urls[i]);
        snprintf(m->p[i].url_rel, sizeof m->p[i].url_rel, "%s", rurls[i]);
    }
    pick_online(m);
    bump(m);
    pthread_mutex_unlock(&m->mu);
    free(urls), free(rurls);
}

/* ---- what the rows show ---- */

/* (1.3.5, the user's fixed order, not changeable) by type, Instrument first and the other types alphabetically, then by name
 * alphabetically within each type. (1.6.5, the user) plugins with a release version always come first, each group in that order */
static int row_cmp(const void *a, const void *b) {
    const known_t *x = &KNOWN[*(const int *)a], *y = &KNOWN[*(const int *)b];
    int xi = !strcmp(x->type, "Instrument"), yi = !strcmp(y->type, "Instrument");
    if (xi != yi) return yi - xi;
    int c = strcasecmp(x->type, y->type);
    return c ? c : strcasecmp(x->name, y->name);
}
/* (1.6.5) a plugin with a release version: one on the website (x.y.0, whatever BETA shows), or installed here (offline too) */
static int has_release(const pstate_t *p) {
    ver_t iv;
    return p->online_rel.a >= 0 || (p->inst[0] && parse_ver(p->inst, &iv) && iv.c == 0);
}

#define PL_PAGES ((NKNOWN + PAGE_ROWS - 1) / PAGE_ROWS)

static void build_rows(mgr_t *m) {   /* mu held */
    int all[NKNOWN];
    for (int i = 0; i < NKNOWN; i++) all[i] = i;   /* (1.2.9, the user) every plugin, CTRL Manager too */
    qsort(all, NKNOWN, sizeof all[0], row_cmp);
    int ord[NKNOWN], n = 0;                          /* (1.6.5) the released first, each group kept in row_cmp's order */
    for (int pass = 1; pass >= 0; pass--)
        for (int i = 0; i < NKNOWN; i++) if (has_release(&m->p[all[i]]) == pass) ord[n++] = all[i];
    memcpy(all, ord, sizeof all);
    if (m->page >= PL_PAGES) m->page = PL_PAGES - 1;
    if (m->page < 0) m->page = 0;
    m->nrows = 0;
    for (int i = m->page * PAGE_ROWS; i < NKNOWN && m->nrows < PAGE_ROWS; i++) m->rows[m->nrows++] = all[i];
}

static int count_queued(const mgr_t *m) {   /* installs, updates and (1.1.9) removals waiting for APPLY */
    int n = 0;
    for (int i = 0; i < NKNOWN; i++) n += m->p[i].queued || m->p[i].remove;
    return n;
}
/* (1.7.0) after any change to the queue: a plugin queued brings the one it comes with (known_t with), if that can be installed or
 * updated, and that one is not removed meanwhile; no longer queued, it lets go of what it brought. mu held */
static void queue_along(mgr_t *m) {
    for (int i = 0; i < NKNOWN; i++) {
        for (int k = 0; KNOWN[i].with && k < NKNOWN; k++) {
            if (strcmp(KNOWN[k].name, KNOWN[i].with)) continue;
            pstate_t *p = &m->p[k];
            if (m->p[i].queued) {
                p->remove = 0;
                if (!p->queued && (has_update(p) || can_install(p))) p->queued = p->along = 1;
            } else if (p->along)
                p->queued = p->along = 0;
        }
    }
}
static int count_updates(const mgr_t *m) {
    int n = 0;
    for (int i = 0; i < NKNOWN; i++) n += has_update(&m->p[i]);
    return n;
}

#ifdef CTRLM_TILE
#include "tile_engine.inc.c"   /* tile/src/: CTRL Manager as a launcher tile over the running MPC, built from this same file */
#define STAGE_DIR ".ctrlm-tile-stage"   /* the plugin may be open too */
#else
#define STAGE_DIR ".ctrlm-stage"
#endif

static void start_job(mgr_t *m, int job);
static int icon_index(const char *icon);
static void trace(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static long long now_ms(void);
static void up_set_type(mgr_t *m, int i);
static int up_type_is(int i);
static int acc_view(const mgr_t *m);
#ifndef CTRLM_TILE
static void app_answer(mgr_t *m, int yes);
static void app_screen(mgr_t *m, int open);
static void app_line(const mgr_t *m, int i, char *b, int n);
#endif
#include "locations.inc.c"
#include "presets.inc.c"
#include "account.inc.c"
#include "upload.inc.c"
#include "wavetables.inc.c"
#include "about.inc.c"
#include "bpage.inc.c"
#include "bpage_draw.h"

/* ---- the worker's jobs ---- */

static void start_job(mgr_t *m, int job);
#ifndef CTRLM_TILE
/* (1.7.5) MPC OS 3.11 or later, which has launchers? MPC writes its version at start (Akai's mpc_remote.py reads it there), else the system's
 * own. Not known: no. CTRLM_MPC_OS: the tests */
static int os_has_launchers(void) {
    static const char *const F[] = {"/tmp/com.akaipro.mpc.version", "/usr/share/Akai/SME0/VERSION"};
    const char *e = getenv("CTRLM_MPC_OS");
    for (int i = 0; i < 2; i++) {
        char *t = e ? NULL : slurp(F[i], 256, NULL);
        int a = 0, b = 0, k = sscanf(e ? e : t ? t : "", " %d.%d", &a, &b);
        free(t);
        if (k == 2) return a > 3 || (a == 3 && b >= 11);
    }
    return 0;
}
/* (1.7.6, the user 2026-12-28) every time the plugin's screen opens and the launcher tile is not on this MPC (which can run it): "Would you
 * like to add the CTRL Manager App ...?", at once, over whichever page shows. Reads folders: mu NOT held, never the audio thread */
static int app_wanted(const mgr_t *m) {
    tilecopy_t *t = os_has_launchers() ? calloc(MAX_TILES, sizeof *t) : NULL;
    int want = t && !find_tiles(m, t, MAX_TILES);
    free(t);
    return want;
}
/* the screen opened, or closed (bp_thread()). The question is put up when it closes, so it is already there when it opens; a plugin just
 * loaded has it up from the start (so it also comes, once, where the display can't be read). mu NOT held */
static void app_screen(mgr_t *m, int open) {
    int want = app_wanted(m);
    pthread_mutex_lock(&m->mu);
    if (!open) m->app_no = 0;
    if (m->ask != 2 || (!open && m->app_done)) {   /* (at work: how it goes stays) */
        int ask = want && !m->app_no;
        if (ask != m->ask) { m->ask = ask; bump(m); }
    }
    pthread_mutex_unlock(&m->mu);
}
/* its answer; no: OK under how it went, too. mu held */
static void app_answer(mgr_t *m, int yes) {
    if (!yes) m->app_no = 1, m->ask = 0;
    else if (m->ask == 1) {
        m->ask = 2, m->app_done = 0, m->app_go = 1;
        start_job(m, J_APP);   /* (busy: the worker takes it next) */
    }
    bump(m);
}
/* the dialog's lines after YES. mu held */
static int wrap_line(const char *s, int w, int line, char *b, int n);
static void app_line(const mgr_t *m, int i, char *b, int n) {
    static const char *const T[] = {"Adding the CTRL Manager App\xe2\x80\xa6", "The CTRL Manager App is added.", "The CTRL Manager App couldn't be added."};
    snprintf(b, n, "%s", i ? " " : T[m->app_done]);
    if (i >= 2) wrap_line(m->app_done == 1 ? "It is on the last page of MPC's main menu. Not there? Turn on Launchers in Preferences > Enhancements." : m->app_go ? " " : m->status, 48, i - 2, b, n);
}
#endif

static void do_refresh(mgr_t *m) {
    say(m, K_OK, "Looking for CTRL plugins\xe2\x80\xa6");
    scan_installed(m);
    read_online(m);
    ps_refresh(m);
    wt_reread(m);                                        /* (1.1.5) CTRL Giant's lists, unless changes wait to be written */
#ifndef CTRLM_TILE   /* (the tile has no UPLOAD page so far) */
    if (m->acc && m->acc->state == AC_IN) acc_job(m);   /* signed in: uploads left, my presets */
#endif
    pthread_mutex_lock(&m->mu);
    for (int i = 0; i < NKNOWN; i++) {   /* a queued item that is no longer possible drops out */
        if (m->p[i].queued && !has_update(&m->p[i]) && !can_install(&m->p[i])) m->p[i].queued = 0;
        if (m->p[i].remove && !m->p[i].inst[0]) m->p[i].remove = 0;
    }
    queue_along(m);
    build_rows(m);
    int nup = count_updates(m);
    if (!m->online)
        say_locked(m, K_ERR, "No internet connection: installed versions only. %s", m->fetch_err[0] ? "Tap REFRESH to try again." : "");
    else if (nup)
        say_locked(m, K_OK, "%d update%s available.", nup, nup == 1 ? "" : "s");
    else
        say_locked(m, K_OK, "Everything is up to date.");
    if (m->after[0]) {   /* what the last APPLY did matters more than the refresh's summary */
        say_locked(m, m->after_kind, "%s", m->after);
        m->after[0] = 0;
    }
#ifndef CTRLM_TILE
    for (int i = 0; i < NKNOWN; i++) if (is_tile(i) && m->p[i].inst[0] && m->ask == 1) m->ask = 0;   /* it came meanwhile */
#endif
    pthread_mutex_unlock(&m->mu);
}

/* the names in `unzip -l` output: every one must be inside `top` ("CTRL - VST - <name>/"; no "..", no absolute path) */
static const char *check_listing(const char *list, const char *top) {
    int files = 0;
    for (const char *l = list; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        char line[PATHN];
        const char *e = strchr(l, '\n');
        snprintf(line, sizeof line, "%.*s", (int)(e ? e - l : (long)strlen(l)), l);
        size_t ln = strlen(line);
        if (ln && line[ln - 1] == '\r') line[--ln] = 0;
        long long len;
        char date[32], tm[32];
        int k = 0;
        if (sscanf(line, " %lld %31s %31s %n", &len, date, tm, &k) != 3 || !k || !strchr(date, '-') || !strchr(tm, ':')) continue;
        const char *fn = line + k;
        if (!*fn) continue;
        if (fn[0] == '/' || strstr(fn, "..") || strchr(fn, '\\')) return "it holds a file outside its plugin folder";
        size_t tl = strlen(top);   /* "CTRL - VST - <name>/" itself, or anything inside it */
        if (strncmp(fn, top, tl) && !(strlen(fn) == tl - 1 && !strncmp(fn, top, tl - 1)))
            return "it holds something other than the plugin's folder";
        files++;
    }
    return files ? NULL : "it is empty or not a zip";
}

/* the unpacked folder: plugin.json names this plugin at this version, built for this Gen */
static const char *check_folder(const mgr_t *m, const char *dir, int k, ver_t want) {
    char pj[PATHN + 32];
    snprintf(pj, sizeof pj, "%s/plugin.json", dir);
    char *js = slurp(pj, 65536, NULL);
    if (!js) return "it has no plugin.json";
    char name[64], ver[16], so[128];
    ver_t v;
    int ok_name = json_str(js, "name", name, sizeof name) && !strcmp(name, KNOWN[k].name);
    int ok_ver = json_str(js, "version", ver, sizeof ver) && parse_ver(ver, &v) && !ver_cmp(v, want);
    /* the library, as MPC OS 3.10.1 finds it (Akai's plugin-folder-format.md): "file64" on a Gen 2, "file32" on a Gen 1, else "file";
     * "so" (mpc-plugin.json's) only as a fallback. A relative path inside the folder (subfolders allowed). (1.0.8: 1.0.7 read only
     * "so", which a release's plugin.json doesn't have: "its plugin.json names no library", the user's CTRL Giant update.) */
    int ok_so = (json_str(js, m->gen == 2 ? "file64" : "file32", so, sizeof so) && so[0]) || (json_str(js, "file", so, sizeof so) && so[0]) ||
                (json_str(js, "so", so, sizeof so) && so[0]);
    if (ok_so && (so[0] == '/' || strstr(so, "..") || strchr(so, '\\'))) ok_so = 0;
    free(js);
    if (!ok_name) return "it is a different plugin";
    if (!ok_ver) return "its version is not the one on the download page";
    if (!ok_so) return m->gen == 2 ? "its plugin.json names no Gen 2 library (file64)" : "its plugin.json names no Gen 1 library (file32)";
    char lib[PATHN + 160];
    snprintf(lib, sizeof lib, "%s/%s", dir, so);
    unsigned char h[20];
    FILE *f = fopen(lib, "rb");
    size_t got = f ? fread(h, 1, sizeof h, f) : 0;
    if (f) fclose(f);
    if (got < 20 || memcmp(h, "\x7f" "ELF", 4)) return "its library is missing";
    int mach = h[18] | h[19] << 8;   /* e_machine: 40 ARM (Gen 1), 183 AArch64 (Gen 2) */
    if (mach != (m->gen == 2 ? 183 : 40)) return m->gen == 2 ? "it is built for Gen 1, and this MPC is Gen 2" : "it is built for Gen 2, and this MPC is Gen 1";
    return NULL;
}

typedef struct { int k; char vst2[PATHN], stage[PATHN], newdir[PATHN * 2], dir[PATHN * 2]; char ver[16]; } item_t;   /* dir: where it goes, in vst2 (the tile: in a Launchers folder) */
#define MAX_RM_DIRS 16
typedef struct { int k; char dir[MAX_RM_DIRS][PATHN * 2]; int ndir; char ver[16]; } rm_t;   /* (1.1.9) a removal: every copy */

static void fail_prepare(mgr_t *m, item_t *it, int n, const char *who, const char *why) {
    for (int i = 0; i < n; i++) rm_rf(m, it[i].stage);
    pthread_mutex_lock(&m->mu);
    m->progress = -1;
    say_locked(m, K_ERR, "%s: %s. Nothing on the MPC was changed.", who, why);
    pthread_mutex_unlock(&m->mu);
}

/* download url to the file zip, resuming a stalled transfer (as the Plugin Manager does); 0 on success */
static int get_zip(mgr_t *m, const char *url, const char *zip, const char *label) {
    int ok = 0;
    unlink(zip);
    for (int attempt = 1; attempt <= 4 && !ok && !m->quit; attempt++) {
        struct stat st;
        long long have = attempt > 1 && stat(zip, &st) == 0 ? (long long)st.st_size : 0;
        sink_t s = {0};
        s.f = fopen(zip, have ? "ab" : "wb");
        if (!s.f) { snprintf(m->fetch_err, sizeof m->fetch_err, "the file could not be written"); break; }
        ok = fetch(m, url, &s, label, have, 0) == 0;
        if (fclose(s.f)) ok = 0;
    }
    return ok ? 0 : -1;
}

#include "tilezip.inc.c"

static void read_result(mgr_t *m);
#ifdef CTRLM_TILE
#define TILE_APPLY
#include "tile_engine.inc.c"
#endif

/* apply.sh run at once, MPC running: the tile's installs; the plugin's when it is only the launcher tile (1.7.3). more: said after "Installed ..." */
static void live_swap(mgr_t *m, const char *script, const char *more) {
    say(m, K_OK, "Installing\xe2\x80\xa6");
    char *argv[] = {"/bin/sh", (char *)script, NULL};
    int rc = run_to(m, argv, NULL);
    pthread_mutex_lock(&m->mu);
    m->progress = -1;
    for (int i = 0; i < NKNOWN; i++) if (!m->app_only || is_tile(i)) m->p[i].queued = m->p[i].remove = m->p[i].along = 0;
    m->after[0] = 0;
    read_result(m);
    if (rc || !m->after[0]) say_locked(m, K_ERR, "The install did not finish (%d). Tap REFRESH to see what is installed.", rc);
    else if (more[0] && m->after_kind == K_OK) say_locked(m, K_OK, "%s %s", m->after, more);
    m->after[0] = 0;
    pthread_mutex_unlock(&m->mu);
    scan_installed(m);
    pthread_mutex_lock(&m->mu);
    build_rows(m);
    bump(m);
    pthread_mutex_unlock(&m->mu);
#ifdef CTRLM_TILE
    tile_plugins_changed(m);
#endif
}

static void do_prepare(mgr_t *m) {
    item_t *it = calloc(NKNOWN, sizeof *it);
    rm_t *rm = calloc(NKNOWN, sizeof *rm);
    if (!it || !rm) { free(it); free(rm); return; }
    int n = 0, nrm = 0;
    char dskin[16];
    pthread_mutex_lock(&m->mu);
    snprintf(dskin, sizeof dskin, "%s", m->dskin);
    for (int i = 0; i < NKNOWN; i++)   /* (1.1.9) removals: found below, on every drive */
        if (m->p[i].remove && m->p[i].inst[0] && !KNOWN[i].self && !m->app_only) {
            rm[nrm].k = i;
            snprintf(rm[nrm].ver, sizeof rm[nrm].ver, "%s", m->p[i].inst);
            nrm++;
        }
    for (int i = 0; i < NKNOWN; i++) {
        if (m->app_only ? !is_tile(i) : !m->p[i].queued) continue;
        it[n].k = i;
        if (is_tile(i)) {
            if (m->p[i].inst_vst2[0]) snprintf(it[n].dir, sizeof it[n].dir, "%s", m->p[i].inst_vst2);
            else {
                char v[PATHN], drive[PATHN];
                loc_vst2(m, v, sizeof v, 1);
                dirname_of(v, drive, sizeof drive);
                if (v[0]) snprintf(it[n].dir, sizeof it[n].dir, "%s/Launchers/CTRL Manager", drive);
            }
            dirname_of(it[n].dir, it[n].vst2, PATHN);
        } else if (m->p[i].inst_vst2[0]) snprintf(it[n].vst2, PATHN, "%s", m->p[i].inst_vst2);   /* an update stays where it is */
        else loc_vst2(m, it[n].vst2, PATHN, 1);                                           /* a new install: ABOUT's PLUGINS */
        if (!is_tile(i)) snprintf(it[n].dir, sizeof it[n].dir, "%s/CTRL - VST - %s", it[n].vst2, KNOWN[i].name);
        ver_text(m->p[i].online, it[n].ver, sizeof it[n].ver);
        n++;
    }
    pthread_mutex_unlock(&m->mu);
    if (!n && !nrm) { free(it); free(rm); return; }
    {   /* (1.1.9) each removal: every "CTRL - VST - <name>" folder whose plugin.json names it, on any drive */
        char dirs[16][PATHN];
        int nd = vst2_dirs(m, dirs, 16);
        for (int j = 0; j < nrm; j++) {
            const known_t *K = &KNOWN[rm[j].k];
            if (is_tile(rm[j].k)) {
                tilecopy_t *t = calloc(MAX_TILES, sizeof *t);
                int nt = t ? find_tiles(m, t, MAX_TILES) : 0;
                for (int d = 0; d < nt; d++) if (shell_safe(t[d].dir)) snprintf(rm[j].dir[rm[j].ndir++], PATHN * 2, "%s", t[d].dir);
                free(t);
                continue;
            }
            for (int d = 0; d < nd && rm[j].ndir < MAX_RM_DIRS; d++) {
                char dir[PATHN * 2], pj[PATHN * 3], name[64];
                snprintf(dir, sizeof dir, "%s/CTRL - VST - %s", dirs[d], K->name);
                snprintf(pj, sizeof pj, "%s/plugin.json", dir);
                char *js = slurp(pj, 65536, NULL);
                int match = js && json_str(js, "name", name, sizeof name) && !strcmp(name, K->name);
                free(js);
                if (!match) continue;
                if (!shell_safe(dir)) { fail_prepare(m, it, 0, K->name, "its folder's name has characters CTRL Manager can't use"); free(it); free(rm); return; }
                snprintf(rm[j].dir[rm[j].ndir++], PATHN * 2, "%s", dir);
            }
        }
    }

    for (int i = 0; i < n; i++) {
        const known_t *K = &KNOWN[it[i].k];
        char drive[PATHN];
        if (is_tile(it[i].k) && it[i].dir[0]) {
            mkdir(it[i].vst2, 0755);
            if (!m->p[it[i].k].inst[0] && !access(it[i].dir, F_OK)) { fail_prepare(m, it, i, K->name, "another folder named CTRL Manager is in Launchers"); free(it); free(rm); return; }
            if (!shell_safe(it[i].dir)) { fail_prepare(m, it, i, K->name, "its folder's name has characters CTRL Manager can't use"); free(it); free(rm); return; }
            if (!is_dir(it[i].vst2)) { fail_prepare(m, it, i, K->name, "the Launchers folder could not be made"); free(it); free(rm); return; }
        }
        if (!it[i].vst2[0] || !is_dir(it[i].vst2)) { fail_prepare(m, it, i, K->name, "no VST2 Plugins folder was found to install into"); free(it); free(rm); return; }
        dirname_of(it[i].vst2, drive, sizeof drive);
        snprintf(it[i].stage, PATHN, "%s/" STAGE_DIR, drive);
        if (!shell_safe(it[i].vst2) || !shell_safe(it[i].stage)) { fail_prepare(m, it, i, K->name, "the drive's name has characters CTRL Manager can't use"); free(it); free(rm); return; }
        mkdir(it[i].stage, 0755);
        char zip[PATHN + 64], unpack[PATHN + 64];
        snprintf(zip, sizeof zip, "%s/%s-%s-Gen%d.zip", it[i].stage, K->zip, it[i].ver, m->gen);
        snprintf(unpack, sizeof unpack, "%s/%s.new", it[i].stage, K->zip);

        int ok = 0;
        char url[PATHN];
        pthread_mutex_lock(&m->mu);
        snprintf(url, sizeof url, "%s", m->p[it[i].k].url);
        m->progress = 0;
        bump(m);
        pthread_mutex_unlock(&m->mu);
        ok = get_zip(m, url, zip, K->name) == 0;
        if (!ok) {
            char why[200];
            snprintf(why, sizeof why, "the download failed (%s)", m->fetch_err[0] ? m->fetch_err : "no connection");
            fail_prepare(m, it, i + 1, K->name, why);
            free(it);
            free(rm);
            return;
        }
        say(m, K_OK, "Checking %s %s\xe2\x80\xa6", K->name, it[i].ver);

        char listp[PATHN + 32];
        snprintf(listp, sizeof listp, "%s/list.txt", m->work);
        char *lv[] = {"unzip", "-l", zip, NULL};
        char *list = run_to(m, lv, listp) == 0 ? slurp(listp, 4u << 20, NULL) : NULL;
        char top[128];
        if (is_tile(it[i].k)) snprintf(top, sizeof top, TU_TOP);
        else snprintf(top, sizeof top, "CTRL - VST - %s/", K->name);
        const char *why = list ? check_listing(list, top) : "it is not a zip (or unzip is missing)";
        free(list);
        if (!why) {
            rm_rf(m, unpack);
            mkdir(unpack, 0755);
            char *uv[] = {"unzip", "-q", "-o", zip, "-d", unpack, NULL};
            if (run_to(m, uv, NULL) != 0) why = "it could not be unpacked (is the drive full?)";
        }
        unlink(zip);
        if (!why && is_tile(it[i].k)) {
            snprintf(it[i].newdir, sizeof it[i].newdir, "%s/Launchers/CTRL Manager", unpack);
            why = tu_check(m, it[i].newdir, it[i].ver);
        } else if (!why) {
            snprintf(it[i].newdir, sizeof it[i].newdir, "%s/CTRL - VST - %s", unpack, K->name);
            why = check_folder(m, it[i].newdir, it[i].k, m->p[it[i].k].online);
        }
        if (why) { fail_prepare(m, it, i + 1, K->name, why); free(it); free(rm); return; }
    }

    int live = 0;   /* swap the folders in while MPC runs */
    const char *more = "";
#ifndef CTRLM_TILE
    live = 1;   /* (1.7.3) only the launcher tile: MPC has nothing of it open */
    for (int i = 0; i < n; i++) live &= is_tile(it[i].k);
    for (int j = 0; j < nrm; j++) live &= is_tile(rm[j].k);
    if (n && !m->p[it[0].k].inst[0]) more = "It is on the last page of MPC's main menu (Preferences > Enhancements: Launchers on).";
#else
    if (m->t_new) more = "If it is not listed, restart MPC once.";
    if (tile_before_swap(m, it, n, rm, nrm, &live)) { free(it); free(rm); return; }
#endif
    /* the script: runs outside MPC, stops it, swaps each folder in, starts it again */
    char script[PATHN + 32], res[PATHN + 32], logp[PATHN + 32];
    snprintf(script, sizeof script, "%s/apply.sh", m->work);
    snprintf(res, sizeof res, "%s/result", m->work);
    snprintf(logp, sizeof logp, "%s/apply.log", m->work);
    FILE *f = shell_safe(m->work) ? fopen(script, "w") : NULL;
    if (!f) { fail_prepare(m, it, n, "APPLY", "the install script could not be written"); free(it); free(rm); return; }
    fprintf(f,
            "#!/bin/sh\n# written by CTRL Manager %s; runs as a transient systemd unit, outside MPC\n"
            "exec >>'%s' 2>&1\necho \"== apply $(date)\"\nRES='%s'\n: > \"$RES\"\n%s"
            /* item NAME VER TARGET NEW OLD: the old folder aside, the new one in, the old one deleted; on failure the old one back */
            "item() {\n  rm -rf \"$5\"\n"
            "  if [ -d \"$3\" ] && ! mv \"$3\" \"$5\"; then echo \"$1|fail|the old folder could not be moved\" >> \"$RES\"; return 1; fi\n"
            "  if mv \"$4\" \"$3\"; then rm -rf \"$5\"; echo \"$1|ok|$2\" >> \"$RES\"; return 0; fi\n"
            "  rm -rf \"$3\"; [ -d \"$5\" ] && mv \"$5\" \"$3\"; echo \"$1|fail|the new folder could not be put in place\" >> \"$RES\"; return 1\n}\n"
            /* (1.1.9) gone NAME DIR...: each copy of a plugin's folder deleted (its data beside it, e.g. CTRL Wavetables, stays) */
            "gone() {\n  n=\"$1\"; shift; ok=1\n  for d in \"$@\"; do rm -rf \"$d\"; [ -e \"$d\" ] && ok=0; done\n"
            "  if [ $ok = 1 ]; then echo \"$n|removed|\" >> \"$RES\"; else echo \"$n|fail|its folder could not be deleted\" >> \"$RES\"; fi\n}\n"
            /* (1.2.7) skin DIR NAME: the Default Plugin Skin on a plugin just installed (its zip comes set to its own default) */
            "skin() {\n  d=\"$1/Plugin Skins\"; [ -f \"$d/$2/TUI.json\" ] || return 0\n"
            "  for f in TUI.json Q-Links.json 'Q-Links - 8by1.json'; do [ -f \"$d/$2/$f\" ] && cp \"$d/$2/$f\" \"$d/$f.tmp\" && mv \"$d/$f.tmp\" \"$d/$f\"; done\n"
            "  echo \"$2\" > \"$d/ui.txt\"\n}\n",
            CTRLM_VERSION_TEXT, logp, res,
            live ? "" : "systemctl stop acvs; i=0; while pidof MPC >/dev/null && [ $i -lt 30 ]; do sleep 1; i=$((i + 1)); done\n"
                        "if pidof MPC >/dev/null; then echo \"APPLY|fail|MPC did not stop\" >> \"$RES\"; exit 1; fi\n");
    for (int j = 0; j < nrm; j++) {
        if (!rm[j].ndir) continue;
        fprintf(f, "gone '%s'", KNOWN[rm[j].k].name);
        for (int d = 0; d < rm[j].ndir; d++) fprintf(f, " '%s'", rm[j].dir[d]);
        fputc('\n', f);
    }
    for (int i = 0; i < n; i++) {
        const known_t *K = &KNOWN[it[i].k];
        if (is_tile(it[i].k)) {   /* its own notes stay; the old folder waits outside Launchers, where MPC would list it */
            fprintf(f, "for f in tile.log tile.log.old tile.state; do [ ! -f '%s'/$f ] || cp '%s'/$f '%s'/; done\n", it[i].dir, it[i].dir, it[i].newdir);
            fprintf(f, "item '%s' '%s' '%s' '%s' '%s/old-tile'\n", K->name, it[i].ver, it[i].dir, it[i].newdir, it[i].stage);
            continue;
        }
        fprintf(f, "item '%s' '%s' '%s' '%s' '%s/.ctrlm-old-%s'\n", K->name, it[i].ver, it[i].dir, it[i].newdir, it[i].vst2, K->zip);
        if (dskin[0]) fprintf(f, "skin '%s/CTRL - VST - %s' '%s'\n", it[i].vst2, K->name, dskin);   /* (1.2.7) */
    }
    for (int i = 0; i < n; i++) {
        int dup = 0;
        for (int j = 0; j < i; j++) dup |= !strcmp(it[i].stage, it[j].stage);
        if (!dup) fprintf(f, "rm -rf '%s'\n", it[i].stage);
    }
    /* MPC's skin image cache, a RAM disk only a reboot empties (the Plugin Manager's finding): nothing has it open while MPC is
     * stopped, so empty it before MPC starts again */
    fprintf(f, "%srm -f \"$0\"\necho \"== done $(date)\"\n",
            live ? "" : "rm -f /var/volatile/tmp/filmstrips/temp_*.img 2>/dev/null\npidof MPC >/dev/null || systemctl start acvs\n");
    fclose(f);
    free(it);
    free(rm);
    if (live) { live_swap(m, script, more); return; }

    pthread_mutex_lock(&m->mu);
    m->progress = 1;
    say_locked(m, K_OK, "Restarting MPC\xe2\x80\xa6 it will be back in a few seconds.");
    pthread_mutex_unlock(&m->mu);
    logf_(m, "launching apply.sh");
#if defined(__arm__) || defined(__aarch64__)
    char unit[64];
    snprintf(unit, sizeof unit, "--unit=ctrlm-apply-%ld", (long)time(NULL));
    char *argv[] = {"systemd-run", unit, "--collect", "/bin/sh", script, NULL};
    if (run_to(m, argv, NULL) != 0) {
        pthread_mutex_lock(&m->mu);
        m->progress = -1;
        say_locked(m, K_ERR, "MPC could not be restarted (systemd-run failed). The new versions are unpacked but not installed.");
        pthread_mutex_unlock(&m->mu);
    }
#else
    pthread_mutex_lock(&m->mu);
    m->progress = -1;
    say_locked(m, K_OK, "Ready: apply.sh written (not started on a computer).");
    pthread_mutex_unlock(&m->mu);
#endif
}

#ifndef CTRLM_TILE
/* (1.7.6) YES: the tile alone, whatever else is queued: the newest release, or the newest beta while there is no release (or with BETA on) */
static void do_app(mgr_t *m) {
    scan_installed(m);
    if (!m->online) { say(m, K_OK, "Looking on the website\xe2\x80\xa6"); read_online(m); }
    pthread_mutex_lock(&m->mu);
    pstate_t *p = NULL;
    for (int i = 0; i < NKNOWN; i++) if (is_tile(i)) p = &m->p[i];
    if (p->online.a < 0) p->online = p->online_any, memcpy(p->url, p->url_any, sizeof p->url);
    int go = !p->inst[0] && p->online.a >= 0;
    if (!m->online) say_locked(m, K_ERR, "No internet connection. Connect the MPC, then open CTRL Manager again.");
    else if (!p->inst[0] && !go) say_locked(m, K_ERR, "It is not on the website yet.");
    m->app_only = go;
    pthread_mutex_unlock(&m->mu);
    if (go) do_prepare(m);
    pthread_mutex_lock(&m->mu);
    m->app_only = 0;
    m->app_done = p->inst[0] ? 1 : 2;
    pick_online(m);
    build_rows(m);
    bump(m);
    pthread_mutex_unlock(&m->mu);
}
#endif

/* after the restart: what the last APPLY did */
static void read_result(mgr_t *m) {
    char res[PATHN + 32];
    snprintf(res, sizeof res, "%s/result", m->work);
    char *b = slurp(res, 8192, NULL);
    if (!b) return;
    unlink(res);
    char ok[160] = "", bad[160] = "", gone[160] = "";
    for (char *l = strtok(b, "\n"); l; l = strtok(NULL, "\n")) {
        char *a = strchr(l, '|'), *c = a ? strchr(a + 1, '|') : NULL;
        if (!c) continue;
        *a = *c = 0;
        if (!strcmp(a + 1, "removed"))   /* (1.1.9) */
            snprintf(gone + strlen(gone), sizeof gone - strlen(gone), "%s%s", gone[0] ? ", " : "", l);
        else if (!strcmp(a + 1, "ok"))
            snprintf(ok + strlen(ok), sizeof ok - strlen(ok), "%s%s %s", ok[0] ? ", " : "", l, c + 1);
        else if (!bad[0])
            snprintf(bad, sizeof bad, "%s: %s", l, c + 1);
    }
    free(b);
    if (bad[0]) snprintf(m->after, sizeof m->after, "Not done: %s.", bad), m->after_kind = K_ERR;
    else if (ok[0] && gone[0]) snprintf(m->after, sizeof m->after, "Installed %s. Removed %s.", ok, gone), m->after_kind = K_OK;
    else if (ok[0]) snprintf(m->after, sizeof m->after, "Installed %s.", ok), m->after_kind = K_OK;
    else if (gone[0]) snprintf(m->after, sizeof m->after, "Removed %s.", gone), m->after_kind = K_OK;
    if (m->after[0]) say_locked(m, m->after_kind, "%s", m->after);
}

static void *worker(void *ud) {
    mgr_t *m = ud;
#ifdef CTRLM_TILE
    tile_worker_start();
#endif
    pthread_mutex_lock(&m->mu);
    for (;;) {
        while (!m->quit && m->job == J_NONE) pthread_cond_wait(&m->cv, &m->mu);
        if (m->quit) break;
        int job = m->job;
        m->job = J_NONE;
        m->busy = job;
        if (job == J_APP) m->app_go = 0;
        bump(m);
        pthread_mutex_unlock(&m->mu);
        if (job == J_REFRESH || job == J_LOCAL) bp_scan(m);   /* (the presets on the MPC show before the website answers) */
        if (job == J_REFRESH) { do_refresh(m); bp_scan(m); }
        else if (job == J_PREPARE) do_prepare(m);
        else if (job == J_DOWNLOAD) { ps_download(m); bp_scan(m); }
        else if (job == J_HEAR) bp_hear(m);
        else if (job == J_PDEL) bp_delete(m);
        else if (job == J_PREVIEW) ps_preview(m);
        else if (job == J_ACCOUNT) acc_job(m);
        else if (job == J_UPLOAD) up_job(m);
        else if (job == J_WTLOAD) wt_load(m);
        else if (job == J_WTWRITE) wt_write(m);
        else if (job == J_SKIN) dskin_job(m);
#ifndef CTRLM_TILE
        else if (job == J_APP) do_app(m);
#else
        else if (job == J_TSAVE) tile_save_job(m);
        else if (job == J_TREAD) tile_read_job(m);
        else if (job == J_TUPD) tile_update_job(m);
#endif
        pthread_mutex_lock(&m->mu);
        m->busy = 0;
        if (m->app_go && m->job == J_NONE) m->job = J_APP;
        if (m->dskin_pending && m->job == J_NONE) m->job = J_SKIN;   /* (1.2.7) a Default Plugin Skin picked meanwhile */
        bump(m);
    }
    pthread_mutex_unlock(&m->mu);
    return NULL;
}

static void start_job(mgr_t *m, int job) {   /* mu held */
    if ((m->busy && m->busy != J_LOCAL) || m->job) return;
    m->job = job;
    pthread_cond_signal(&m->cv);
}

/* ---- the diagnostic log: only while "CTRL Manager Data/debug.txt" exists (a test on the MPC) ----
 * Lines go to "CTRL Manager Data/debug.log" beside it: every raw value MPC sends (the platform's WRAP_TRACE hook, by parameter
 * index: params.json's order) and what the engine did with it. Read it over USB (Controller Mode). */
static char trace_path[PATHN * 2];
static int trace_on;
static pthread_mutex_t trace_mu = PTHREAD_MUTEX_INITIALIZER;

static long long now_ms(void) {
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000; }

static void trace(const char *fmt, ...) {
    if (!trace_on) return;
    pthread_mutex_lock(&trace_mu);
    FILE *f = fopen(trace_path, "a");
    if (f) {
        fprintf(f, "%lld ", now_ms());
        va_list ap;
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fclose(f);
    }
    pthread_mutex_unlock(&trace_mu);
}

/* the platform's hook (vst.json "WRAP_TRACE"): kind 0 = a host setParameter, 1 = a getParameter (not logged: too many) */
__attribute__((visibility("default"))) void wrap_trace(int kind, int idx, float value) {
    if (kind == 0) trace("host set #%d = %g", idx, value);
}

static void trace_init(const mgr_t *m) {
    char d[PATHN * 2];
    snprintf(d, sizeof d, "%s/CTRL Manager Data/debug.txt", m->own_vst2[0] ? m->own_vst2 : m->work);
    trace_on = is_file(d);
    snprintf(trace_path, sizeof trace_path, "%s/CTRL Manager Data/debug.log", m->own_vst2[0] ? m->own_vst2 : m->work);
    trace("---- CTRL Manager %s loaded", CTRLM_VERSION_TEXT);
}

#ifndef CTRLM_TILE   /* the live picture's (live/mgr_live.h): the overlay's render thread */
unsigned mgr_page_version(void *inst) { return __atomic_load_n(&((mgr_t *)inst)->bp->ver, __ATOMIC_RELAXED); }
void mgr_page_draw(void *inst, uint32_t *px, int stride) {
    mgr_t *m = inst;
    pthread_mutex_lock(&m->mu);
    bp_draw(m, px, stride, BD_ALL);
    pthread_mutex_unlock(&m->mu);
}
void mgr_page_bare(uint32_t *px, int stride) { bp_bare(px, stride); }
#endif

/* ---- the engine interface ---- */

static void *mgr_create(const char *data_dir) {
    (void)data_dir;
    mgr_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    pthread_mutex_init(&m->mu, NULL);
    pthread_cond_init(&m->cv, NULL);
    const char *e;
    struct utsname u;
    m->gen = (e = getenv("CTRLM_GEN")) ? (atoi(e) == 1 ? 1 : 2)
           : uname(&u) == 0 && !strncmp(u.machine, "arm", 3) && strcmp(u.machine, "arm64") ? 1 : 2;
    snprintf(m->work, sizeof m->work, "%s", (e = getenv("CTRLM_WORK")) ? e : WORK_DIR);
    snprintf(m->roots, sizeof m->roots, "%s", (e = getenv("CTRLM_ROOTS")) ? e : "");
    own_vst2_dir(m->own_vst2, sizeof m->own_vst2);
    if (!m->own_vst2[0]) {   /* the library's path didn't say (1.0.9): the drive whose VST2 Plugins holds CTRL Manager's folder */
        char dirs[16][PATHN], f[PATHN * 2];
        int nd = vst2_dirs(m, dirs, 16);
        for (int i = 0; i < nd && !m->own_vst2[0]; i++) {
            snprintf(f, sizeof f, "%s/CTRL - VST - CTRL Manager/plugin.json", dirs[i]);
            if (is_file(f)) snprintf(m->own_vst2, sizeof m->own_vst2, "%s", dirs[i]);
        }
    }
    {   /* CTRL Manager Data, beside CTRL Manager's folder: made at load, so it is there to put site.txt or debug.txt into (1.0.9) */
        char d[PATHN * 2];
        snprintf(d, sizeof d, "%s/CTRL Manager Data", m->own_vst2[0] ? m->own_vst2 : m->work);
        mkdir(m->work, 0755);
        mkdir(d, 0755);
        logf_(m, "CTRL Manager %s: plugin folder %s, data %s", CTRLM_VERSION_TEXT, m->own_vst2[0] ? m->own_vst2 : "(not found)", d);
    }
    /* the website: CTRLM_SITE (testing), else the first line of CTRL Manager Data/site.txt (testing on the MPC against
     * another server), else the live site */
    snprintf(m->site, sizeof m->site, "%s", SITE_URL);
    if ((e = getenv("CTRLM_SITE"))) snprintf(m->site, sizeof m->site, "%s", e);
    else {
        char sp[PATHN * 2];
        snprintf(sp, sizeof sp, "%s/CTRL Manager Data/site.txt", m->own_vst2);
        char *st = m->own_vst2[0] ? slurp(sp, 1024, NULL) : NULL;
        if (st) {
            st[strcspn(st, "\r\n \t")] = 0;
            if (!strncmp(st, "http://", 7) || !strncmp(st, "https://", 8)) snprintf(m->site, sizeof m->site, "%s", st);
            free(st);
        }
    }
    if (m->site[strlen(m->site) - 1] != '/') strncat(m->site, "/", sizeof m->site - strlen(m->site) - 1);
    /* the plugins page: CTRLM_BASE (testing), else the site's */
    if ((e = getenv("CTRLM_BASE"))) snprintf(m->base, sizeof m->base, "%s", e);
    else snprintf(m->base, sizeof m->base, "%swiki/plugins/", m->site);
    if (m->base[0] && m->base[strlen(m->base) - 1] != '/') strncat(m->base, "/", sizeof m->base - strlen(m->base) - 1);
    loc_load(m);
    dskin_load(m);
    ps_create(m);
    acc_create(m);
    up_create(m);
    wt_create(m);
    bp_create(m);
    m->created_ms = now_ms();
    trace_init(m);
    mkdir(m->work, 0755);
    m->progress = -1;
    for (int i = 0; i < NKNOWN; i++) m->p[i].online.a = m->p[i].online_rel.a = m->p[i].online_any.a = -1;
    {   /* (1.1.8) BETA: off unless CTRL Manager Data/beta.txt is there */
        char bp[PATHN * 2];
        snprintf(bp, sizeof bp, "%s/CTRL Manager Data/beta.txt", m->own_vst2[0] ? m->own_vst2 : m->work);
        m->beta = is_file(bp);
    }
    snprintf(m->status, sizeof m->status, " ");
    read_result(m);
#ifndef CTRLM_TILE
    m->ask = app_wanted(m);
#endif
    m->job = J_REFRESH;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1u << 20);
    m->th_on = pthread_create(&m->th, &at, worker, m) == 0;
    pthread_attr_destroy(&at);
    return m;
}

static void mgr_destroy(void *inst) {
    mgr_t *m = inst;
    if (!m) return;
    pthread_mutex_lock(&m->mu);
    m->quit = 1;
    pthread_cond_signal(&m->cv);
    pthread_mutex_unlock(&m->mu);
    if (m->th_on) pthread_join(m->th, NULL);
    bp_destroy(m);
    ps_destroy(m);
    acc_destroy(m);
    up_destroy(m);
    free(m->wt);
    pthread_mutex_destroy(&m->mu);
    pthread_cond_destroy(&m->cv);
    free(m);
}

static void open_confirm(mgr_t *m) {   /* mu held */
    int n = 0;
    for (int c = 0; c < CONFIRM_LINES; c++) m->cline[c][0] = 0;
    for (int i = 0; i < NKNOWN; i++) {
        if (!m->p[i].queued && !m->p[i].remove) continue;
        char v[16], iv[16];
        ver_text(m->p[i].online, v, sizeof v);
        memcpy(iv, m->p[i].inst, sizeof iv);
        if (n < CONFIRM_LINES - 1 || count_queued(m) == CONFIRM_LINES) {
            if (m->p[i].remove) snprintf(m->cline[n], sizeof m->cline[n], "Remove %s %s", KNOWN[i].name, iv);
            else if (iv[0]) snprintf(m->cline[n], sizeof m->cline[n], "Update %s  %s \xe2\x80\xba %s", KNOWN[i].name, iv, v);
            else snprintf(m->cline[n], sizeof m->cline[n], "Install %s %s", KNOWN[i].name, v);
        } else if (n == CONFIRM_LINES - 1)
            snprintf(m->cline[n], sizeof m->cline[n], "and %d more", count_queued(m) - n);
        n++;
    }
    m->confirm = 1;
#ifdef CTRLM_TILE
    tile_confirm(m);
#endif
    bump(m);
}

/* (1.2.4) a tap button's index in TRIGGERS, or -1 */
static int trig_cmp(const void *k, const void *e) { return strcmp((const char *)k, *(const char *const *)e); }
static int trig_index(const char *key) {
    const char *const *e = bsearch(key, TRIGGERS, NTRIGGERS, sizeof TRIGGERS[0], trig_cmp);
    return e ? (int)(e - TRIGGERS) : -1;
}
#define FLASH_MS 180   /* how long a tapped button stays lit */

static void mgr_set_param(void *inst, const char *key, const char *val) {
    mgr_t *m = inst;
    if (!m || !key || !val) return;
    if (key[0] == 'p' && key[1] == 'r' && key[2] == '_') {   /* the PRESETS page's touch pad: values, not taps */
        pthread_mutex_lock(&m->mu);
        bp_set(m, key, val);
        pthread_mutex_unlock(&m->mu);
        return;
    }
    int press = atof(val) >= 0.5;
    const char *rk = NULL;   /* (a row key's field: row_key()) */
    /* The filter fields (1.0.6): MPC's buttons are toggles, and when one is out of step with the plugin a tap arrives as "off"
     * (ARTIST and TYPE stopped responding after a choice; device, 1.0.5). For these three a lone "off" is a tap too: not the
     * echo of an "on" in the last 400 ms, nor a project restoring values in the first 3 s. One tap acts once (300 ms). */
    static const char *FLD[3] = {"f_plugin_btn", "f_type_btn", "f_artist_btn"};
    int fld = -1;
    for (int i = 0; i < 3; i++) if (!strcmp(key, FLD[i])) fld = i;
    if (fld >= 0) {
        long long t = now_ms();
        int act = press || (t - m->fld_on_ms[fld] > 400 && t - m->created_ms > 3000);
        if (press) m->fld_on_ms[fld] = t;
        if (act && t - m->fld_act_ms[fld] < 300) act = 0;
        trace("set %s = %s -> %s", key, val, act ? (press ? "tap" : "tap (a lone off)") : "ignored");
        if (!act) return;
        m->fld_act_ms[fld] = t;
    } else {
        /* (1.2.4) every tap button as the filter fields (1.0.6): a tap that reaches us as "off" (the button's toggle out of step:
         * taps were lost, the keyboard among them) is a tap, unless it is the echo of an "on" within 400 ms, or a project
         * restoring values in the first 3 s. Option params are the engine's own: only presses of triggers act. */
        int ti = trig_index(key);
        if (ti < 0) { if (trace_on && press) trace("set %s = %s", key, val); if (!press) return; }
        else {
            long long t = now_ms();
            int act = press || (t - m->trig_on_ms[ti] > 400 && t - m->created_ms > 3000 && t - m->trig_act_ms[ti] > 150);
            if (press) m->trig_on_ms[ti] = t;
            if (trace_on) trace("set %s = %s -> %s", key, val, act ? (press ? "tap" : "tap (a lone off)") : "ignored");
            if (!act) return;
            m->trig_act_ms[ti] = t;
            pthread_mutex_lock(&m->mu);
            m->flash_until[ti] = t + FLASH_MS;   /* lit for a moment: "<key>_fl" (a button that has one) */
            bump(m);
            pthread_mutex_unlock(&m->mu);
        }
    }
    pthread_mutex_lock(&m->mu);
    int idle = !m->busy && !m->job;
#ifndef CTRLM_TILE
    if (m->ask) {   /* over every page: nothing under it is tappable */
        if (!strcmp(key, "confirm_ok") || !strcmp(key, "confirm_cancel")) app_answer(m, key[8] == 'o');
        pthread_mutex_unlock(&m->mu);
        return;
    }
#endif
    if (loc_set(m, key)) { /* the ABOUT page's file locations */ }
    else if (dskin_set(m, key)) { /* (1.2.7) the ABOUT page's Default Plugin Skin */ }
    else if (m->wt && wt_set(m, key)) { /* the WAVETABLES page's */ }
    else if (m->up && up_set(m, key)) { /* the upload pages' */ }
    else if (m->acc && acc_set(m, key)) { /* the ACCOUNT page's */ }
    else if (m->ps && ps_set(m, key)) { /* the PRESETS page's */ }
    else if (!strcmp(key, "confirm_cancel")) { m->confirm = 0; bump(m); }
    else if (!strcmp(key, "confirm_ok") && m->confirm) {
        m->confirm = 0;
        bump(m);
        if (idle && count_queued(m)) start_job(m, J_PREPARE);
    } else if ((!strcmp(key, "pl_prev") || !strcmp(key, "pl_next")) && !m->confirm) {
        /* (1.6.1) the pages, also while busy (a REFRESH, an APPLY's downloads); what is queued stays queued */
        m->page += key[3] == 'n' ? 1 : -1;
        build_rows(m);
        bump(m);
    } else if (m->confirm || !idle) {
        /* the dialog is open, or the worker is busy: nothing else is tappable */
    } else if (!strcmp(key, "refresh")) start_job(m, J_REFRESH);
    else if (!strcmp(key, "beta")) {   /* (1.1.8) BETA: beta versions (ending in 1-9) offered too, or releases only */
        m->beta = !m->beta;
        char bp[PATHN * 2];
        snprintf(bp, sizeof bp, "%s/CTRL Manager Data/beta.txt", m->own_vst2[0] ? m->own_vst2 : m->work);
        if (m->beta) { FILE *f = fopen(bp, "w"); if (f) { fputs("on\n", f); fclose(f); } }
        else unlink(bp);
        pick_online(m);
        for (int i = 0; i < NKNOWN; i++)   /* a queued item that is no longer possible drops out */
            if (m->p[i].queued && !has_update(&m->p[i]) && !can_install(&m->p[i])) m->p[i].queued = 0;
        queue_along(m);
        build_rows(m);
        int nup = count_updates(m);
        if (m->online)
        {
            char up[64];
            if (nup) snprintf(up, sizeof up, "%d update%s available.", nup, nup == 1 ? "" : "s");
            else snprintf(up, sizeof up, "Everything is up to date.");
            say_locked(m, K_OK, "%s. %s", m->beta ? "Beta versions shown" : "Release versions only", up);
        }
        trace("beta %s", m->beta ? "on" : "off");
        bump(m);
    }
    else if (!strcmp(key, "update_all")) {
        for (int i = 0; i < NKNOWN; i++) if (has_update(&m->p[i]) && !m->p[i].remove) m->p[i].queued = 1;
        queue_along(m);
        build_rows(m);
        bump(m);
    } else if (!strcmp(key, "apply")) {
        if (count_queued(m)) open_confirm(m);

    } else if (row_key(key, &rk) >= 0 && !strcmp(rk, "act")) {
        int r = row_key(key, &rk);
        if (r >= 0 && r < m->nrows) {
            pstate_t *p = &m->p[m->rows[r]];
            if (p->queued) p->queued = 0;
            else if (has_update(p) || can_install(p)) p->queued = 1, p->remove = 0;   /* (an update instead of a removal) */
            queue_along(m);
            bump(m);
        }
    } else if (row_key(key, &rk) >= 0 && !strcmp(rk, "rm")) {   /* (1.1.9) REMOVE: tap again to undo */
        int r = row_key(key, &rk);
        if (r >= 0 && r < m->nrows && m->p[m->rows[r]].inst[0] && !KNOWN[m->rows[r]].self) {
            pstate_t *p = &m->p[m->rows[r]];
            p->remove = !p->remove;
            if (p->remove) p->queued = 0;   /* (a removal instead of an update) */
            queue_along(m);
            bump(m);
        }
    }
    pthread_mutex_unlock(&m->mu);
}

/* the description over two lines, broken at a space */
/* the description in lines of at most w characters, broken at spaces: line `line` into b; returns the number of lines */
static int wrap_line(const char *s, int w, int line, char *b, int n) {
    int count = 0;
    b[0] = 0;
    while (*s) {
        while (*s == ' ') s++;
        if (!*s) break;
        int len = (int)strlen(s), cut = len;
        if (len > w) {
            cut = w;
            while (cut > 0 && s[cut] != ' ') cut--;
            if (!cut) cut = w;
        }
        if (count == line) snprintf(b, n, "%.*s", cut, s);
        count++;
        s += cut;
    }
    if (!b[0]) snprintf(b, n, " ");
    return count;
}

/* (1.2.6) a description of two lines (34 characters, 22 px) or, when longer, three (36, 20 px: rN_d3a/b/c); the other set blank */
static void desc_line(const char *s, int three, int line, char *b, int n) {
    /* (1.3.4, the user: descriptions centred in their rows) the number of lines picks the set, so the lines always fill it: one
     * line in the three-line set's middle (d3b), two in desc1/desc2, three in d3a-c wrapped at 34 like the others (wrapped at 36
     * only when 34 needs more than three). 1.2.6 sent CTRL Duck's (3 lines at 34, 2 at 36) to the three-line set at 36: two lines
     * in the top and middle places, the text above the row's centre. */
    char tmp[8];
    int lines = wrap_line(s, 34, 0, tmp, sizeof tmp);
    snprintf(b, n, " ");
    if (lines == 1) {
        if (three && line == 1) wrap_line(s, 34, 0, b, n);
    } else if (lines == 2) {
        if (!three) wrap_line(s, 34, line, b, n);
    } else if (three) {
        wrap_line(s, lines == 3 ? 34 : 36, line, b, n);
    }
}

static int row_state(const mgr_t *m, int r) {   /* rN_state option index (tools/gen_params.py STATES) */
    enum { S_NONE, S_INSTALL, S_UPDATE, S_INSTALLED, S_QINSTALL, S_QUPDATE, S_UNAVAILABLE };
    if (r >= m->nrows) return S_NONE;   /* (unchanged under the dialog, which covers it: see presets.inc.c ps_get) */
    const pstate_t *p = &m->p[m->rows[r]];
    if (p->queued) return p->inst[0] ? S_QUPDATE : S_QINSTALL;
    if (has_update(p)) return S_UPDATE;
    if (p->inst[0]) return S_INSTALLED;
    if (can_install(p)) return S_INSTALL;
    return S_UNAVAILABLE;
}

static int icon_index(const char *icon) {   /* rN_icon options (tools/gen_params.py ICONS) */
    static const char *ICONS[] = {"none", "giant", "mixbus", "duck", "manager", "generic", "dj", "hymn", "multiband", "ogre", "mini", "ultra", "brick", "eq", "wave", "1776", "deres", "lama", "space", "wide", "peak", "deck", "deckroute", "tile"};   /* ("dj": 1.2.5; 1.2.8; "ogre": 1.3.8; "mini": 1.4.1; "ultra": 1.5.2; 1.6.1; "wave": 1.6.2; 1.6.5; 1.7.0) */
    for (int i = 1; i < (int)(sizeof ICONS / sizeof ICONS[0]); i++) if (!strcmp(icon, ICONS[i])) return i;
    return 5;
}

static int mgr_get_param(void *inst, const char *key, char *b, int n) {
    mgr_t *m = inst;
    if (!m || !key || !b || n < 2) return 0;
    int ok = 1;
    const char *rk = NULL;
    pthread_mutex_lock(&m->mu);
    const int dlg = m->confirm || m->ask;   /* a dialog over the PLUGINS page */
    int idle = !m->busy && !m->job && !dlg;
#ifdef CTRLM_TILE
    if (tile_get(m, key, b, n)) { pthread_mutex_unlock(&m->mu); return 1; }
#endif
#ifndef CTRLM_TILE
    if (m->ask && strncmp(key, "c_l", 3) && bsearch(key, READOUTS, NREADOUTS, sizeof READOUTS[0], trig_cmp)) {   /* text: MPC draws it over the dialog */
        snprintf(b, n, " ");
        pthread_mutex_unlock(&m->mu);
        return 1;
    }
    if (m->ask == 2 && !strncmp(key, "c_l", 3) && isdigit((unsigned char)key[3])) {
        app_line(m, key[3] - '1', b, n);
        pthread_mutex_unlock(&m->mu);
        return 1;
    }
#endif
    if (!strcmp(key, "display_rev")) {
        long long t = now_ms();   /* (1.2.4) a tapped button's light gone out: report it */
        for (int i = 0; i < NTRIGGERS; i++) if (m->flash_until[i] && t >= m->flash_until[i]) { m->flash_until[i] = 0; bump(m); }
        snprintf(b, n, "%u.%d", m->rev, m->ps ? ps_rev_extra(m->ps) : 0);
    } else if (strlen(key) > 3 && !strcmp(key + strlen(key) - 3, "_fl")) {   /* (1.2.4) "<key>_fl": that button lit */
        char k[64];
        snprintf(k, sizeof k, "%.*s", (int)strlen(key) - 3, key);
        int ti = trig_index(k);
        if (ti < 0) ok = 0;
        else snprintf(b, n, "%d", m->flash_until[ti] && now_ms() < m->flash_until[ti]);
    }
    else if (!strcmp(key, "state")) snprintf(b, n, "ctrl_manager:1");
    else if (!strcmp(key, "status")) snprintf(b, n, "%s", m->kind == K_OK && !dlg ? m->status : " ");   /* text: blanked under */
    else if (!strcmp(key, "status_err")) snprintf(b, n, "%s", m->kind == K_ERR && !dlg ? m->status : " ");   /* the dialog */
    else if (!strcmp(key, "st_kind")) snprintf(b, n, "%d", m->kind == K_ERR);
    else if (!strcmp(key, "prog")) {
        int f = m->progress < 0 || dlg ? 0 : 1 + (int)(m->progress * (PROG_FRAMES - 2) + 0.5f);
        snprintf(b, n, "%d", f < 0 ? 0 : f > PROG_FRAMES - 1 ? PROG_FRAMES - 1 : f);
    }
    else if (!strcmp(key, "refresh_vis")) snprintf(b, n, "%d", idle);
    else if (!strcmp(key, "updall_vis")) {
        int any = 0;
        for (int i = 0; i < NKNOWN; i++) any |= has_update(&m->p[i]) && !m->p[i].queued;
        snprintf(b, n, "%d", idle && any);
    } else if (!strcmp(key, "apply_vis")) snprintf(b, n, "%d", idle && count_queued(m) > 0);
    else if (!strcmp(key, "confirm")) snprintf(b, n, "%d", dlg);
    else if (!strcmp(key, "c_live")) {   /* (1.7.3) the dialog's APPLY needs no restart: only the launcher tile */
        int live = 1;
        for (int i = 0; i < NKNOWN; i++) if (m->p[i].queued || m->p[i].remove) live &= is_tile(i);
        snprintf(b, n, "%d", m->ask ? 2 + m->ask : !m->confirm ? 0 : live ? 1 : 2);   /* (1.7.5) 3: the question about the tile; (1.7.6) 4: how it goes */
    }
    else if (!strcmp(key, "pl_page")) {   /* (1.6.1) blanked under the dialog, as the rows' text */
        if (dlg) snprintf(b, n, " ");
        else snprintf(b, n, "Page %d of %d  \xc2\xb7  %d plugins", m->page + 1, PL_PAGES, NKNOWN);
    } else if (!strcmp(key, "pl_prev_vis")) snprintf(b, n, "%d", !dlg && m->page > 0);
    else if (!strcmp(key, "pl_next_vis")) snprintf(b, n, "%d", !dlg && m->page < PL_PAGES - 1);
    else if (!strncmp(key, "c_l", 3) && key[3] >= '1' && key[3] < '1' + CONFIRM_LINES && !key[4])
        snprintf(b, n, "%s", m->confirm && !m->ask && m->cline[key[3] - '1'][0] ? m->cline[key[3] - '1'] : " ");
    else if (row_key(key, &rk) >= 0) {
        int r = row_key(key, &rk);
        const char *f = rk;
        int shown = r < m->nrows;
        const known_t *K = shown ? &KNOWN[m->rows[r]] : NULL;
        const pstate_t *p = shown ? &m->p[m->rows[r]] : NULL;
        if (!strcmp(f, "vis")) snprintf(b, n, "%d", shown);
        else if (!strcmp(f, "icon")) snprintf(b, n, "%d", shown ? icon_index(K->icon) : 0);
        else if (!strcmp(f, "state")) snprintf(b, n, "%d", row_state(m, r));
        else if (!strcmp(f, "act") || !strcmp(f, "rm")) snprintf(b, n, "0");
        else if (!strcmp(f, "rm_st")) snprintf(b, n, "%d", !shown || !p->inst[0] || K->self ? 0 : 1 + p->remove);   /* (1.1.9) REMOVE */
        else if (!shown || dlg) snprintf(b, n, " ");   /* text: blanked under the dialog; pictures stay */
        else if (!strcmp(f, "name")) snprintf(b, n, "%s", K->name);
        else if (!strcmp(f, "desc1")) desc_line(K->desc, 0, 0, b, n);
        else if (!strcmp(f, "desc2")) desc_line(K->desc, 0, 1, b, n);
        else if (!strcmp(f, "d3a") || !strcmp(f, "d3b") || !strcmp(f, "d3c")) desc_line(K->desc, 1, f[2] - 'a', b, n);
        else if (!strcmp(f, "type")) snprintf(b, n, "%s", K->type);
        else if (!strcmp(f, "ver")) {
            char v[16];
            ver_text(p->online, v, sizeof v);
            if (has_update(p)) snprintf(b, n, "%s \xe2\x80\xba %s", p->inst, v);
            else if (p->inst[0]) snprintf(b, n, "%s", p->inst);
            else if (p->online.a >= 0) snprintf(b, n, "%s", v);
            else snprintf(b, n, "\xe2\x80\x94");
        } else ok = 0;
    } else if (!strcmp(key, "beta_st")) snprintf(b, n, "%d", m->beta);
    else if (!strcmp(key, "pl_prev") || !strcmp(key, "pl_next")) snprintf(b, n, "0");
    else if (!strcmp(key, "noop") || !strcmp(key, "refresh") || !strcmp(key, "beta") || !strcmp(key, "update_all") || !strcmp(key, "apply") ||
               !strcmp(key, "confirm_ok") || !strcmp(key, "confirm_cancel"))
        snprintf(b, n, "0");
    else if (bp_get(m, key, b, n)) { /* the PRESETS page's touch pad */ }
    else if (loc_get(m, key, b, n)) { /* the ABOUT page's file locations */ }
    else if (dskin_get(m, key, b, n)) { /* (1.2.7) the ABOUT page's Default Plugin Skin */ }
    else if (m->wt && wt_get(m, key, b, n)) { /* the WAVETABLES page's */ }
    else if (m->ps && ps_get(m, key, b, n)) { /* the PRESETS page's */ }
    else if (m->acc && acc_get(m, key, b, n)) { /* the ACCOUNT page's */ }
    else if (m->up && up_get(m, key, b, n)) { /* the upload pages' */ }
    else ok = 0;
    pthread_mutex_unlock(&m->mu);
    return ok;
}

static void mgr_midi(void *inst, const uint8_t *msg, int len) { (void)inst, (void)msg, (void)len; }
static void mgr_render(void *inst, int16_t *out, int frames) {   /* silent, except a preset's preview (presets.inc.c) */
    memset(out, 0, sizeof(int16_t) * 2 * frames);
    if (inst) ps_render(inst, out, frames);
}

static const mpc_engine_t ENGINE = {mgr_create, mgr_destroy, mgr_midi, mgr_set_param, mgr_get_param, mgr_render, NULL, NULL};
__attribute__((visibility("default"))) const mpc_engine_t *mpc_engine(void) { return &ENGINE; }
