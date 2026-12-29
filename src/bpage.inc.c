/* The PRESETS page in CTRL Giant's style (1.7.2, the user 2026-12-27). Included by manager.c after wavetables.inc.c.
 *
 * A menu at the top left picks whose presets: the installed plugins', all, or one instrument's. LOCAL lists the presets on this MPC (every
 * CTRL plugin's folder in MPC Documents/Plugin Presets on every drive, and the presets a plugin ships in its own folder), ONLINE the
 * website's (presets.inc.c, which also downloads them and plays previews). TYPE and ARTIST filter, the headings sort.
 *
 * Threads: the worker reads the folders (J_LOCAL), plays a local preview (J_HEAR) and deletes (J_PDEL). bp_touch() notes the finger;
 * bp_tick() does the rest: the plugin's own page thread calls it (never the audio thread), or the tile's loop. The plugin's touch pad
 * says where the finger is but never that it lifted: resting BP_TAP_S without a move is a tap. The tile knows (bp_lift()). */
#include "bpage_geom.h"

#define BP_GAP_S 0.15          /* the pad: nothing for this long, and the next touch is a new one */
#define BP_AXIS_S 0.04         /* the pad: X and Y come one at a time */
#define BP_TAP_S 0.12
#define BP_REST_S 0.3
#define BP_MOVE_PX 14.0f
#define BP_FLING_S 0.06
#define BP_FLING_MIN 150.0
#define BP_FLING_MAX 4500.0
#define BP_FLING_TAU 0.35
#define BP_STILL 40.0
#define BP_CATCH 200.0
#define BP_DEAD_S 0.6
#define BP_MSG_S 5.0
#define BP_SCAN_S 10.0         /* while the page shows: look for new files this often */
#define BP_CLOSED_S 1.2        /* no page of ours for this long: the plugin's screen was closed (between two tabs: a scan of the screen, 0.25 s) */
#define BP_MAXLOC 8000
#define BP_GONE_S 0.5          /* off the screen this long (a dialog of MPC's, a slow picture): the page was left */

enum { BZ_NONE, BZ_DD, BZ_SRC, BZ_TYPE, BZ_ARTIST, BZ_LIST, BZ_PLAY, BZ_ICON, BZ_BAR, BZ_HEAD, BZ_EXCL, BZ_GO, BZ_MENU, BZ_DLG, BZ_ASK };
enum { BS_SITE = -1, BS_TITLE, BS_PLUGIN, BS_ARTIST, BS_TYPE };   /* BS_SITE: the website's own order, until a heading is tapped */
enum { BD_LEFT = 1, BD_LIST = 2, BD_REST = 4, BD_ALL = 7 };        /* what has to be drawn again */

typedef struct {               /* a preset on this MPC */
    char *path;
    char title[100], artist[64], type[24], plugin[48], snd[6];     /* snd: its preview's ending, "" none */
    int own, dl;               /* own: the user's (it has a bin); 0: its plugin's own. dl: CTRL Manager downloaded it */
    long long mtime, size;
} loc_t;
typedef struct { char name[64]; int count; } bname_t;
typedef struct { double y, v; } bscroll_t;
typedef struct { const char *key, *title, *artist, *type, *plugin; const loc_t *l; const preset_t *p; } brow_t;

struct bp_state {
    loc_t *loc; int nloc, scanned;
    int online, menu, excl;
    int *view, nview, total;
    char ftype[24], fart[64];
    bname_t *type, *art; int ntype, nart;
    int sort[2], desc[2];      /* LOCAL's, ONLINE's */
    char *cur[2];              /* the row picked: a path, an id */
    char *del, del_name[100]; int del_snd;
    char *job_path;            /* J_HEAR's, J_PDEL's */
    char *heard, *hearing;     /* the local preview playing; being read */
    bscroll_t sc, st, sa;
    char msg[200]; int msg_err; double msg_until;
    int press, press_row, shown, pad_back, stale, upload;   /* upload: the tile opens its UPLOAD page */
    unsigned ver, seen_rev; int dirty, seen_play;
    double last, last_scan;
    float px, py;              /* the pad's two values */
    struct {
        int phase, got, moved, zone, row, stopped, flung, direct, up;   /* phase: 0 none, 1 waiting for both axes, 2 down, 3 scrolling, 4 the scroll bar, 5 done */
        double t0, t, grab, ly, lt, v, dead_t;
        float x, y, x0, y0, dx, dy;   /* dx, dy: where the finger was when something opened or closed under it */
    } g;
#ifndef CTRLM_TILE
    pthread_t th; int th_on, quit;
    double seen;               /* when the page was last on the screen */
    mgr_live_t *live;          /* the picture over MPC's screen (live/mgr_live.h) */
#endif
};

static void bp_dirty(struct bp_state *b, int what) { b->dirty |= what; __atomic_fetch_add(&b->ver, 1, __ATOMIC_RELAXED); }
static double bp_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
static void bp_say(struct bp_state *b, int err, const char *s) { snprintf(b->msg, sizeof b->msg, "%s", s); b->msg_err = err; b->msg_until = -1; bp_dirty(b, BD_REST); }

/* ---- the presets on this MPC (the worker) ---- */

/* "key=" in a settings text, its %XX undone */
static void xpl_tag(const char *text, const char *key, char *out, size_t cap) {
    size_t kl = strlen(key), n = 0;
    out[0] = 0;
    for (const char *p = strchr(text, ';'); p && *p; p = strchr(p, ';')) {
        if (strncmp(++p, key, kl) || p[kl] != '=') continue;
        for (p += kl + 1; *p && *p != ';' && n + 1 < cap; p++) {
            unsigned h;
            if (*p == '%' && sscanf(p + 1, "%2x", &h) == 1) { out[n++] = (char)h; p += 2; } else out[n++] = *p;
        }
        while (n && ((unsigned char)out[n - 1] & 0xc0) == 0x80 && n + 1 >= cap) n--;   /* (never half a letter) */
        out[n] = 0;
        return;
    }
}
static const char *known_type(const char *s) {   /* the website's spelling of a type, "" not one */
    if (!strcasecmp(s, "Piano")) return "Key";
    for (int i = 0; i < NPTYPES; i++) if (!strcasecmp(PTYPES[i], s)) return PTYPES[i];
    return "";
}

typedef struct { loc_t *e; int n, cap; } locs_t;
static const char *snd_of(const char *stem) {   /* the ending of the preview named so, "" none */
    static const char *const X[] = {".wav", ".mp3", ".WAV", ".MP3"};
    char p[PATHN * 3];
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "%s%s", stem, X[i]); if (is_file(p)) return X[i]; }
    return "";
}
static int loc_by_path(const void *a, const void *b) { return strcmp(((const loc_t *)a)->path, ((const loc_t *)b)->path); }
static void bp_scan_dir(mgr_t *m, locs_t *l, const char *dir, const char *plugin, int own, int depth) {
    DIR *d = opendir(dir);
    struct dirent *de;
    while (d && (de = readdir(d)) && l->n < BP_MAXLOC && !m->quit) {
        char path[PATHN * 2], stem[PATHN * 2 + 40];
        struct stat st;
        if (de->d_name[0] == '.' || (size_t)snprintf(path, sizeof path, "%s/%s", dir, de->d_name) >= sizeof path || stat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 6) bp_scan_dir(m, l, path, plugin, own, depth + 1); continue; }
        size_t n = strlen(de->d_name);
        if (n < 5 || strcasecmp(de->d_name + n - 4, ".xpl") || (!own && !strncmp(de->d_name, "0000-", 5))) continue;
        if (l->n == l->cap) {
            loc_t *e = realloc(l->e, sizeof *e * (size_t)(l->cap = l->cap ? l->cap * 2 : 64));
            if (!e) break;
            l->e = e;
        }
        loc_t *e = &l->e[l->n], key = {.path = path};
        const loc_t *was = m->bp->nloc ? bsearch(&key, m->bp->loc, (size_t)m->bp->nloc, sizeof key, loc_by_path) : NULL;   /* (only this thread changes the list) */
        long long mt = (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
        if (was && was->mtime == mt && was->size == st.st_size) *e = *was, e->dl = 0;
        else {
            memset(e, 0, sizeof *e);
            char *t = xpl_text(path);   /* (upload.inc.c; NULL: none in it, the file's name is all there is) */
            if (!t && !(t = strdup(""))) break;
            char ty[24];
            xpl_tag(t, "title", e->title, sizeof e->title);
            xpl_tag(t, "artist", e->artist, sizeof e->artist);
            xpl_tag(t, "type", ty, sizeof ty);
            snprintf(e->type, sizeof e->type, "%s", known_type(ty));
            free(t);
            if (!e->title[0]) snprintf(e->title, sizeof e->title, "%.*s", (int)n - 4, de->d_name);
            if (!own) {   /* "0012-Bass-Name.xpl", as MPC's list wants them */
                const char *f = de->d_name + strspn(de->d_name, "0123456789"), *q;
                if (f - de->d_name == 4 && *f == '-' && (q = strchr(f + 1, '-'))) {
                    snprintf(ty, sizeof ty, "%.*s", (int)(q - f - 1), f + 1);
                    if (known_type(ty)[0]) { snprintf(e->type, sizeof e->type, "%s", known_type(ty)); snprintf(e->title, sizeof e->title, "%.*s", (int)strlen(q + 1) - 4, q + 1); }
                }
            }
            snprintf(e->plugin, sizeof e->plugin, "%s", plugin);
            e->mtime = mt, e->size = st.st_size, e->own = own;
        }
        if (!(e->path = strdup(path))) break;
        if (own) snprintf(stem, sizeof stem, "%.*s", (int)strlen(path) - 4, path);
        else snprintf(stem, sizeof stem, "%s/../previews/%s", dir, e->title);
        snprintf(e->snd, sizeof e->snd, "%s", snd_of(stem));
        l->n++;
    }
    if (d) closedir(d);
}
static void locs_free(loc_t *e, int n) { for (int i = 0; i < n; i++) free(e[i].path); free(e); }

static void bp_scan(mgr_t *m) {
    struct bp_state *b = m->bp;
    if (!b) return;
    locs_t l = {0};
    char roots[16][PATHN], dir[PATHN * 2];
    struct { dev_t d; ino_t i; } seen[64];
    int nr = drive_roots(m, roots, 16), ns = 0;
    for (int r = 0; r < nr; r++)
        for (int k = 0; k < 2; k++) {
            snprintf(dir, sizeof dir, "%s/MPC Documents/Plugin Presets/%s", roots[r], k ? "Insert Effects" : "Instruments");
            struct stat st;
            if (stat(dir, &st)) continue;
            int dup = 0;   /* (a drive mounted in two places: once) */
            for (int i = 0; i < ns; i++) dup |= seen[i].d == st.st_dev && seen[i].i == st.st_ino;
            if (dup) continue;
            if (ns < 64) { seen[ns].d = st.st_dev; seen[ns++].i = st.st_ino; }
            DIR *d = opendir(dir);
            struct dirent *de;
            while (d && (de = readdir(d))) {
                char p[PATHN * 3];
                if (strncmp(de->d_name, "CTRL - VST - ", 13)) continue;
                snprintf(p, sizeof p, "%s/%s", dir, de->d_name);
                bp_scan_dir(m, &l, p, de->d_name + 13, 1, 0);
            }
            if (d) closedir(d);
        }
    inst_t *inst = calloc(MAXINST, sizeof *inst);
    int ni = 0;
    if (inst) ps_scan_installed(m, inst, &ni);
    for (int i = 0; i < ni; i++) {   /* the presets a plugin ships */
        snprintf(dir, sizeof dir, "%s/CTRL - VST - %s/Presets", inst[i].vst2, inst[i].name);
        bp_scan_dir(m, &l, dir, inst[i].name, 0, 6);
    }
    if (l.n) qsort(l.e, (size_t)l.n, sizeof *l.e, loc_by_path);
    /* a download saved before the presets carried their tags: what the website says of it */
    char p[PATHN * 2], *save = NULL;
    ps_data_path(m, "downloads.txt", p, sizeof p);
    char *t = slurp(p, 1u << 20, NULL);
    pthread_mutex_lock(&m->mu);
    for (char *q = t ? strtok_r(t, "\r\n", &save) : NULL; q; q = strtok_r(NULL, "\r\n", &save)) {
        loc_t key = {.path = q + 33}, *e;
        if (strlen(q) < 34 || q[32] != '\t' || !l.n || !(e = bsearch(&key, l.e, (size_t)l.n, sizeof key, loc_by_path))) continue;
        e->dl = 1;
        if (e->artist[0] && e->type[0]) continue;
        q[32] = 0;
        for (int i = 0; i < m->ps->npre; i++) {
            const preset_t *o = &m->ps->pre[i];
            if (strcmp(o->id, q)) continue;
            if (!e->artist[0]) snprintf(e->artist, sizeof e->artist, "%s", o->artist);
            if (!e->type[0]) snprintf(e->type, sizeof e->type, "%s", known_type(o->type));
        }
    }
    if (inst) { if (ni != m->ps->ninst || memcmp(m->ps->inst, inst, sizeof *inst * (size_t)ni)) b->stale = 1; memcpy(m->ps->inst, inst, sizeof *inst * (size_t)ni); m->ps->ninst = ni; }
    free(inst);
    int same = b->scanned && l.n == b->nloc;
    for (int i = 0; i < l.n && same; i++)
        same = !strcmp(l.e[i].path, b->loc[i].path) && !strcmp(l.e[i].snd, b->loc[i].snd) && l.e[i].mtime == b->loc[i].mtime && l.e[i].dl == b->loc[i].dl && !strcmp(l.e[i].artist, b->loc[i].artist);
    loc_t *old = same ? l.e : b->loc;
    int on = same ? l.n : b->nloc;
    if (!same) { b->loc = l.e, b->nloc = l.n, b->nview = 0, b->stale = 1; }   /* (its numbers were the old list's) */
    b->scanned = 1;
    if (!strncmp(b->msg, "Reading", 7)) b->msg[0] = 0;   /* (read now) */
    bp_dirty(b, BD_ALL);
    pthread_mutex_unlock(&m->mu);
    locs_free(old, on);
    free(t);
}

/* ---- previews of local presets, deleting (the worker) ---- */

static int16_t *wav_pcm(const char *b, size_t len, long *frames) {   /* the upload page's reader (upload.inc.c) */
    wavinfo_t w;
    return wav_parse((const uint8_t *)b, len, &w) ? wav_segment(&w, 0, PV_MAX_SECS, 2, frames) : NULL;
}
/* a local preset's preview file: its path in p */
static int hear_path(const loc_t *l, char *p, size_t n) {
    if (!l->snd[0]) return -1;
    if (l->own) snprintf(p, n, "%.*s%s", (int)strlen(l->path) - 4, l->path, l->snd);
    else snprintf(p, n, "%.*s/../previews/%s%s", (int)(strrchr(l->path, '/') - l->path), l->path, l->title, l->snd);
    return 0;
}
static void bp_hear(mgr_t *m) {
    struct bp_state *b = m->bp;
    struct ps_state *s = m->ps;
    char p[PATHN * 3] = "";
    pthread_mutex_lock(&m->mu);
    loc_t key = {.path = b->job_path ? b->job_path : (char *)""}, *e = b->nloc ? bsearch(&key, b->loc, (size_t)b->nloc, sizeof key, loc_by_path) : NULL;
    if (e) hear_path(e, p, sizeof p);
    pthread_mutex_unlock(&m->mu);
    size_t len = 0;
    long frames = 0;
    char *f = p[0] ? slurp(p, 64u << 20, &len) : NULL;
    int16_t *pcm = !f ? NULL : !strcasecmp(p + strlen(p) - 4, ".wav") ? wav_pcm(f, len, &frames) : mp3_pcm(f, len, &frames);
    free(f);
    pthread_mutex_lock(&s->pv_mu);
    int16_t *old = s->pcm;
    s->pcm = pcm, s->frames = frames, s->pos = 0, s->pv_id[0] = 0;
    pthread_mutex_unlock(&s->pv_mu);
    free(old);
    pthread_mutex_lock(&m->mu);
    free(b->heard), free(b->hearing);
    b->heard = pcm ? b->job_path : NULL, b->hearing = NULL;
    if (!pcm) free(b->job_path);
    b->job_path = NULL;
    if (!pcm) bp_say(b, 1, "The preview couldn't be played.");
    bp_dirty(b, BD_LIST);
    bump(m);
    pthread_mutex_unlock(&m->mu);
}
static void bp_delete(mgr_t *m) {
    struct bp_state *b = m->bp;
    char p[PATHN * 3] = "", snd[PATHN * 3] = "", t[260], name[100] = "";
    pthread_mutex_lock(&m->mu);
    loc_t key = {.path = b->job_path ? b->job_path : (char *)""}, *e = b->nloc ? bsearch(&key, b->loc, (size_t)b->nloc, sizeof key, loc_by_path) : NULL;
    if (e && e->own) { snprintf(p, sizeof p, "%s", e->path); hear_path(e, snd, sizeof snd); snprintf(name, sizeof name, "%s", e->title); }
    free(b->job_path);
    b->job_path = NULL;
    pthread_mutex_unlock(&m->mu);
    int bad = !p[0] || unlink(p);
    if (!bad && snd[0]) unlink(snd);
    snprintf(t, sizeof t, bad ? "%s couldn't be deleted." : "%s deleted.", name[0] ? name : "The preset");
    logf_(m, "delete %s: %s", p, bad ? strerror(errno) : "OK");
    char (*done)[33];   /* (a downloaded one can be downloaded again) */
    int nd;
    ps_load_done(m, &done, &nd);
    pthread_mutex_lock(&m->mu);
    free(m->ps->done);
    m->ps->done = done, m->ps->ndone = nd;
    bp_say(b, bad, t);
    pthread_mutex_unlock(&m->mu);
    bp_scan(m);
}

/* ---- the lists (mu held) ---- */

static int bp_all(const struct bp_state *b, const mgr_t *m) { return b->online ? m->ps->npre : b->nloc; }
static brow_t bp_row(const mgr_t *m, int i) {
    const struct bp_state *b = m->bp;
    if (b->online) { const preset_t *p = &m->ps->pre[i]; return (brow_t){p->id, p->name, p->artist, p->type, p->plugin, NULL, p}; }
    const loc_t *l = &b->loc[i];
    return (brow_t){l->path, l->title, l->artist, l->type, l->plugin, l, NULL};
}
static int natcmp(const char *a, const char *b) {   /* "Bass 2" before "Bass 10", case aside */
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            while (*a == '0') a++;
            while (*b == '0') b++;
            size_t n = strspn(a, "0123456789"), k = strspn(b, "0123456789");
            int r = n != k ? (n < k ? -1 : 1) : strncmp(a, b, n);
            if (r) return r;
            a += n, b += n;
            continue;
        }
        int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b);
        if (x != y) return x < y ? -1 : 1;
        a++, b++;
    }
    return !*a && !*b ? 0 : !*a ? -1 : 1;
}
static const char *brow_col(const brow_t *r, int by) { return by == BS_PLUGIN ? r->plugin : by == BS_ARTIST ? r->artist : by == BS_TYPE ? r->type : r->title; }
static int bp_cmp(const void *pa, const void *pb, void *ud) {
    const mgr_t *m = ud;
    const struct bp_state *b = m->bp;
    int by = b->sort[b->online], desc = b->desc[b->online], i = *(const int *)pa, j = *(const int *)pb;
    brow_t x = bp_row(m, i), y = bp_row(m, j);
    if (by == BS_SITE) return x.p && y.p ? x.p->order - y.p->order : i - j;
    const char *p = brow_col(&x, by), *q = brow_col(&y, by);
    if (!*p != !*q) return *p ? -1 : 1;   /* those without one last, either way */
    int r = natcmp(p, q);
    if (desc) r = -r;
    if (!r && by != BS_TITLE) r = natcmp(x.title, y.title);
    return r ? r : i - j;
}
static int bname_cmp(const void *a, const void *b) { return natcmp(((const bname_t *)a)->name, ((const bname_t *)b)->name); }
static void bname_add(bname_t **v, int *n, const char *name) {
    for (int i = 1; i < *n; i++) if (!strcasecmp((*v)[i].name, name)) { (*v)[i].count++; return; }
    bname_t *e = realloc(*v, sizeof *e * (size_t)(*n + 1));
    if (!e) return;
    *v = e;
    snprintf(e[*n].name, sizeof e[*n].name, "%s", name);
    e[(*n)++].count = 1;
}
static double most(double rows, double rh, double vh) { double k = rows * rh - vh; return k > 0 ? k : 0; }
static double most_of(const struct bp_state *b, int zone) {
    return zone == BZ_TYPE ? most(b->ntype, BPG_FRH, BPG_TVH) : zone == BZ_ARTIST ? most(b->nart, BPG_FRH, BPG_AVH) : most(b->nview, BPG_RH, BPG_VH);
}
static void bp_clamp(const struct bp_state *b, bscroll_t *s, int zone) {
    double k = most_of(b, zone);
    if (s->y > k) s->y = k, s->v = 0;
    if (s->y < 0) s->y = 0, s->v = 0;
}
/* does the plugin menu (and EXCLUDE, and a Gen 1 MPC) let this row through? */
static int bp_in(const mgr_t *m, const brow_t *r) {
    const struct ps_state *s = m->ps;
    if (s->fplug_mode == 0 && !ps_inst(s, r->plugin)) return 0;
    if (s->fplug_mode == 2 && strcmp(r->plugin, s->fplug)) return 0;
    return !r->p || (!(m->bp->excl && r->p->ntab) && !(m->gen == 1 && r->p->gen2));
}
static void bp_build(mgr_t *m) {
    struct bp_state *b = m->bp;
    int n = bp_all(b, m), *v = malloc(sizeof *v * (size_t)(n + 1)), k = 0;
    bname_t *ty = calloc(1 + NPTYPES, sizeof *ty), *ar = calloc(1, sizeof *ar);
    b->stale = 0;
    if (!v || !ty || !ar) { free(v), free(ty), free(ar); return; }
    int na = 1, nt = 1, okt = !b->ftype[0], oka = !b->fart[0];
    snprintf(ty[0].name, sizeof ty[0].name, "ALL");
    snprintf(ar[0].name, sizeof ar[0].name, "ALL");
    b->total = 0;
    for (int i = 0; i < n; i++) {
        brow_t r = bp_row(m, i);
        if (!bp_in(m, &r)) continue;
        b->total++;
        if (r.artist[0]) bname_add(&ar, &na, r.artist);
        for (int t = 0; t < NPTYPES; t++) if (!strcmp(PTYPES[t], r.type)) ty[1 + t].count++;
    }
    ty[0].count = ar[0].count = b->total;
    for (int t = 0; t < NPTYPES; t++)
        if (ty[1 + t].count) { ty[nt].count = ty[1 + t].count; snprintf(ty[nt++].name, sizeof ty[0].name, "%s", PTYPES[t]); }   /* (only those with presets) */
    if (na > 2) qsort(ar + 1, (size_t)(na - 1), sizeof *ar, bname_cmp);
    for (int i = 1; i < nt; i++) okt |= !strcmp(b->ftype, ty[i].name);
    for (int i = 1; i < na; i++) oka |= !strcasecmp(b->fart, ar[i].name);
    if (!okt) b->ftype[0] = 0;   /* a filter whose last preset has gone: ALL */
    if (!oka) b->fart[0] = 0;
    free(b->type), free(b->art), free(b->view);
    b->type = ty, b->ntype = nt, b->art = ar, b->nart = na;
    for (int i = 0; i < n; i++) {
        brow_t r = bp_row(m, i);
        if (bp_in(m, &r) && (!b->ftype[0] || !strcmp(r.type, b->ftype)) && (!b->fart[0] || !strcasecmp(r.artist, b->fart))) v[k++] = i;
    }
    b->view = v, b->nview = k;
    if (k > 1) qsort_r(v, (size_t)k, sizeof *v, bp_cmp, m);
    bp_clamp(b, &b->sc, BZ_LIST), bp_clamp(b, &b->st, BZ_TYPE), bp_clamp(b, &b->sa, BZ_ARTIST);
    bp_dirty(b, BD_ALL);
}

/* the PLUGIN menu: INSTALLED PLUGINS, ALL PLUGINS, then each instrument with presets here or on the website */
static int bp_menu(const mgr_t *m, const char *out[BPG_DM_N]) {
    int n = 2;
    out[0] = "INSTALLED PLUGINS", out[1] = "ALL PLUGINS";
    const char *name[NKNOWN];
    int k = 0;
    for (int i = 0; i < NKNOWN; i++) {
        if (strcmp(KNOWN[i].type, "Instrument")) continue;
        int has = 0;
        for (int j = 0; j < m->ps->npre && !has; j++) has = !strcmp(m->ps->pre[j].plugin, KNOWN[i].name);
        for (int j = 0; j < m->bp->nloc && !has; j++) has = !strcmp(m->bp->loc[j].plugin, KNOWN[i].name);
        if (has) name[k++] = KNOWN[i].name;
    }
    for (int i = 1; i < k; i++) for (int j = i; j && strcmp(name[j], name[j - 1]) < 0; j--) { const char *t = name[j]; name[j] = name[j - 1], name[j - 1] = t; }
    for (int i = 0; i < k && n < BPG_DM_N; i++) out[n++] = name[i];
    return n;
}
static int bp_menu_at(const mgr_t *m, const char *const *it, int n) {
    if (m->ps->fplug_mode < 2) return m->ps->fplug_mode;
    for (int i = 2; i < n; i++) if (!strcmp(it[i], m->ps->fplug)) return i;
    return -1;
}

/* ---- the finger (mu held) ---- */

static int bin_(float x, float y, int rx, int ry, int rw, int rh) { return x >= rx && y >= ry && x < rx + rw && y < ry + rh; }
static bscroll_t *bp_scroll(struct bp_state *b, int z) { return z == BZ_TYPE ? &b->st : z == BZ_ARTIST ? &b->sa : z == BZ_LIST || z == BZ_PLAY || z == BZ_ICON ? &b->sc : NULL; }
static const loc_t *bp_local(const struct bp_state *b) {   /* LOCAL's picked preset */
    loc_t key = {.path = b->cur[0]};
    return b->cur[0] && b->nloc ? bsearch(&key, b->loc, (size_t)b->nloc, sizeof key, loc_by_path) : NULL;
}
#ifdef CTRLM_TILE   /* (the plugin has its UPLOAD page; the tile's opens from here) */
static int bp_can_upload(const loc_t *l) { return l && l->own && !l->dl; }   /* the user's own: not a plugin's, not one from the website */
static void bp_upload(mgr_t *m) {
    const loc_t *l = bp_local(m->bp);
    if (!bp_can_upload(l)) return;
    if (m->busy == J_UPLOAD || m->job == J_UPLOAD) { bp_say(m->bp, 1, "An upload is still on its way: wait a moment."); return; }
    ps_stop_preview(m->ps);
    struct up_state *u = m->up;
    free(u->items);
    u->nitems = 0;
    if (!(u->items = calloc(1, sizeof *u->items))) return;
    const char *f = strrchr(l->path, '/') + 1;
    snprintf(u->items->path, sizeof u->items->path, "%s", l->path);
    snprintf(u->items->name, sizeof u->items->name, "%.*s", (int)strlen(f) - 4, f);
    snprintf(u->items->sub, sizeof u->items->sub, "%s", l->plugin);
    u->nitems = 1, u->kb = 0;
    up_choose_preset(m, 0);
    if (m->acc->state != AC_PAIRING) acc_say_locked(m, K_OK, " ");
    m->bp->upload = 1;
}
#endif
static int bp_hit(mgr_t *m, float x, float y, int *row) {
    struct bp_state *b = m->bp;
    *row = 0;
#ifndef CTRLM_TILE
    if (m->ask) {
        if (y >= BPG_QB_Y - 6 && y < BPG_QB_Y + BPG_QB_H + 6)
            *row = m->ask == 2 ? 2 * (x >= BPG_QK_X && x < BPG_QK_X + BPG_QO_W) : x >= BPG_QO_X && x < BPG_QO_X + BPG_QO_W ? 1 : x >= BPG_QN_X && x < BPG_QN_X + BPG_QN_W ? 2 : 0;
        return BZ_ASK;
    }
#endif
    if (b->del) { *row = bin_(x, y, BPG_FB_X, BPG_FB_Y, BPG_FB_W, BPG_FB_H) ? 1 : bin_(x, y, BPG_FB2_X, BPG_FB_Y, BPG_FB_W, BPG_FB_H) ? 2 : 0; return BZ_DLG; }
    if (b->menu) {
        const char *it[BPG_DM_N];
        int n = bp_menu(m, it);
        *row = bin_(x, y, BPG_LX, BPG_DM_Y + 4, BPG_DM_W, n * BPG_DM_RH) ? (int)((y - BPG_DM_Y - 4) / BPG_DM_RH) : -1;
        return BZ_MENU;
    }
    if (bin_(x, y, 0, 0, BPG_LSX - 4, BPG_SRC_Y - 3)) return BZ_DD;
    if (bin_(x, y, 0, BPG_SRC_Y - 3, BPG_LSX - 4, BPG_SRC_H + 6)) { *row = x >= BPG_SRC2_X - 4; return BZ_SRC; }
    if (bin_(x, y, BPG_LX, BPG_TY, BPG_LW, BPG_TVH)) { *row = (int)((b->st.y + y - BPG_TY) / BPG_FRH); return BZ_TYPE; }
    if (bin_(x, y, BPG_LX, BPG_AY, BPG_LW, BPG_AVH + 8)) { *row = (int)((b->sa.y + y - BPG_AY) / BPG_FRH); return BZ_ARTIST; }
    if (bin_(x, y, BPG_LSX, 0, BPG_LSW, BPG_H_Y + BPG_H_H)) { *row = x < BPG_PX - 8 ? BS_TITLE : x < BPG_AX - 8 ? BS_PLUGIN : x < BPG_CX - 8 ? BS_ARTIST : BS_TYPE; return BZ_HEAD; }
    if (x >= BPG_SB_TOUCH && y >= BPG_LY && y < BPG_LY + BPG_VH && most_of(b, BZ_LIST) > 0) return BZ_BAR;
    if (bin_(x, y, BPG_LSX, BPG_LY, BPG_W - BPG_LSX, BPG_VH)) {
        *row = (int)((b->sc.y + y - BPG_LY) / BPG_RH);
        if (*row >= b->nview) return BZ_LIST;
        brow_t r = bp_row(m, b->view[*row]);
        return x < BPG_PLAY_TOUCH && (r.l ? r.l->snd[0] : r.p->preview) ? BZ_PLAY
             : x >= BPG_IC_TOUCH && (r.l ? r.l->own : ps_row_state(m, r.p) == PS_DOWNLOAD) ? BZ_ICON : BZ_LIST;
    }
#ifdef CTRLM_TILE
    if (y >= BPG_BY - 4 && !b->online) return x >= BPG_GO_X - 4 && bp_can_upload(bp_local(b)) ? BZ_GO : BZ_NONE;
#endif
    if (y >= BPG_BY - 4 && b->online) return x >= BPG_GO_X - 4 ? BZ_GO : x >= BPG_EX_X - 4 ? BZ_EXCL : BZ_NONE;
    return BZ_NONE;
}
static void bp_press(struct bp_state *b, int zone, int row) { if (b->press != zone || b->press_row != row) { b->press = zone, b->press_row = row; bp_dirty(b, BD_LEFT | BD_LIST); } }
static int bp_job(mgr_t *m, int job) {
    if ((m->busy && m->busy != J_LOCAL) || m->job) { bp_say(m->bp, 1, "Busy: wait a moment, then try again."); return 0; }
    start_job(m, job);
    return 1;
}
static const preset_t *bp_pre(const mgr_t *m, const char *id) {
    for (int i = 0; id && i < m->ps->npre; i++) if (!strcmp(m->ps->pre[i].id, id)) return &m->ps->pre[i];
    return NULL;
}
static void bp_get_it(mgr_t *m, const char *id) {   /* DOWNLOAD */
    const preset_t *p = bp_pre(m, id);
    if (!p || ps_row_state(m, p) != PS_DOWNLOAD || !bp_job(m, J_DOWNLOAD)) return;
    snprintf(m->ps->job_id, sizeof m->ps->job_id, "%s", p->id);
}
static void bp_hush(mgr_t *m) {
    ps_stop_preview(m->ps);
    free(m->bp->heard);
    m->bp->heard = NULL;
    bp_dirty(m->bp, BD_LIST);
    bump(m);
}
static int bp_play_state(mgr_t *m, const brow_t *r) {   /* 0 no preview, 1, 2 playing, 3 on its way */
    struct bp_state *b = m->bp;
    if (!(r->l ? r->l->snd[0] : r->p->preview)) return 0;
    if (r->p) return !strcmp(m->ps->pv_loading, r->p->id) ? 3 : ps_playing(m->ps, r->p->id) ? 2 : 1;
    return b->hearing && !strcmp(b->hearing, r->l->path) ? 3 : b->heard && !strcmp(b->heard, r->l->path) && ps_playing(m->ps, "") ? 2 : 1;
}
static void bp_play(mgr_t *m, const brow_t *r) {
    struct bp_state *b = m->bp;
    int s = bp_play_state(m, r);
    if (s == 2) { bp_hush(m); return; }
    if (s != 1 || !bp_job(m, r->l ? J_HEAR : J_PREVIEW)) return;
    bp_hush(m);
    if (r->p) { snprintf(m->ps->job_id, sizeof m->ps->job_id, "%s", r->p->id); return; }
    free(b->job_path), free(b->hearing);
    b->job_path = strdup(r->l->path), b->hearing = strdup(r->l->path);
}
static void bp_source(mgr_t *m, int online) {
    struct bp_state *b = m->bp;
    if (online == b->online) {   /* again: read again */
        if (!m->busy && !m->job) { start_job(m, online ? J_REFRESH : J_LOCAL); if (online) bp_say(b, 0, "Reading the presets\xe2\x80\xa6"); }
        return;
    }
    b->online = online;
    b->sc = b->st = b->sa = (bscroll_t){0, 0};
    b->nview = 0;
    if (online && !m->ps->loaded && !m->busy && !m->job) start_job(m, J_REFRESH);
    bp_build(m);
}
static void bp_dead(struct bp_state *b, double now) { b->g.dead_t = now, b->g.dx = b->g.x, b->g.dy = b->g.y; }
static void bp_tap(mgr_t *m, int zone, int row, double now) {
    struct bp_state *b = m->bp;
    struct ps_state *s = m->ps;
    const char *it[BPG_DM_N];
    brow_t r = {0};
    if (zone == BZ_LIST || zone == BZ_PLAY || zone == BZ_ICON) { if (row < 0 || row >= b->nview) return; r = bp_row(m, b->view[row]); }
    switch (zone) {
#ifndef CTRLM_TILE
    case BZ_ASK: if (!row) return; app_answer(m, row == 1); bp_dead(b, now); break;
#endif
    case BZ_DD: b->menu = 1; bp_dead(b, now); break;
    case BZ_MENU:
        b->menu = 0; bp_dead(b, now);
        if (row < 0 || row >= bp_menu(m, it)) break;
        s->fplug_mode = row < 2 ? row : 2;
        if (row >= 2) snprintf(s->fplug, sizeof s->fplug, "%s", it[row]);
        b->sc.y = b->st.y = b->sa.y = 0;
        bp_build(m);
        break;
    case BZ_SRC: bp_source(m, row); break;
    case BZ_TYPE: if (row >= b->ntype) return; snprintf(b->ftype, sizeof b->ftype, "%s", row ? b->type[row].name : ""); b->sc.y = 0; bp_build(m); break;
    case BZ_ARTIST: if (row >= b->nart) return; snprintf(b->fart, sizeof b->fart, "%s", row ? b->art[row].name : ""); b->sc.y = 0; bp_build(m); break;
    case BZ_HEAD:
        if (b->sort[b->online] == row) b->desc[b->online] ^= 1; else b->sort[b->online] = row, b->desc[b->online] = 0;
        b->sc.y = 0; bp_build(m);
        break;
    case BZ_EXCL: b->excl ^= 1; b->sc.y = 0; bp_build(m); break;
#ifdef CTRLM_TILE
    case BZ_GO: if (b->online) bp_get_it(m, b->cur[1]); else bp_upload(m); break;
#else
    case BZ_GO: bp_get_it(m, b->cur[1]); break;
#endif
    case BZ_DLG:
        if (!row) return;
        if (row == 1) { if (!bp_job(m, J_PDEL)) return; if (b->heard && !strcmp(b->heard, b->del)) bp_hush(m); free(b->job_path); b->job_path = b->del; b->del = NULL; }
        free(b->del); b->del = NULL; bp_dead(b, now);
        break;
    case BZ_LIST: case BZ_PLAY: case BZ_ICON:
        free(b->cur[b->online]); b->cur[b->online] = strdup(r.key);
        if (zone == BZ_PLAY) bp_play(m, &r);
        else if (zone == BZ_ICON && r.p) bp_get_it(m, r.p->id);
        else if (zone == BZ_ICON) { b->del = strdup(r.l->path); snprintf(b->del_name, sizeof b->del_name, "%s", r.l->title); b->del_snd = r.l->snd[0] != 0; bp_dead(b, now); }
        break;
    default: return;
    }
    bp_dirty(b, BD_ALL);
}

static void bp_gesture(mgr_t *m, double now) {
    struct bp_state *b = m->bp;
    int moved = b->g.moved, up = b->g.up;
    b->g.moved = b->g.up = 0;
    if (b->g.phase == 1 && (b->g.got == 3 || now - b->g.t0 > BP_AXIS_S)) {
        b->g.x0 = b->g.x, b->g.y0 = b->g.y;
        b->g.zone = bp_hit(m, b->g.x, b->g.y, &b->g.row);
        bscroll_t *s = bp_scroll(b, b->g.zone);
        b->g.stopped = s && fabs(s->v) > BP_CATCH;   /* it was running on: this touch only stops it */
        if (s) s->v = 0;
        b->g.phase = 2, b->g.flung = 0, b->g.v = 0;
        if (!b->g.direct && now - b->g.dead_t < BP_DEAD_S && fabsf(b->g.x - b->g.dx) < 30 && fabsf(b->g.y - b->g.dy) < 30) {
            b->g.phase = 5;   /* the pad: the finger that opened this is still down where something else is now */
            bp_dead(b, now);
            return;
        }
        if (b->g.zone == BZ_BAR) b->g.phase = 4;
        else if (!s && !b->g.direct) { b->g.phase = 5; bp_tap(m, b->g.zone, b->g.row, now); return; }   /* a button on the pad: at once */
        else if (b->g.zone && !b->g.stopped) bp_press(b, b->g.zone, b->g.row);
    }
    if (b->g.phase == 2) {
        float dx = fabsf(b->g.x - b->g.x0), dy = fabsf(b->g.y - b->g.y0);
        bscroll_t *s = bp_scroll(b, b->g.zone);
        if (s && dy > BP_MOVE_PX) { bp_press(b, 0, 0); b->g.phase = 3; b->g.grab = s->y + b->g.y, b->g.ly = b->g.y, b->g.lt = now; }
        else if (dx > 3 * BP_MOVE_PX || dy > 3 * BP_MOVE_PX) { bp_press(b, 0, 0); b->g.phase = 5; }
        else if (b->g.direct ? up : now - b->g.t > BP_TAP_S) {
            bp_press(b, 0, 0);
            b->g.phase = 5;
            if (!b->g.stopped) bp_tap(m, b->g.zone, b->g.row, now);
        }
    } else if (b->g.phase == 3) {
        bscroll_t *s = bp_scroll(b, b->g.zone);
        if (moved) {
            if (b->g.flung) b->g.flung = 0, b->g.v = 0, s->v = 0, b->g.grab = s->y + b->g.ly;   /* it was still there */
            double dt = now - b->g.lt, was = s->y;
            s->y = b->g.grab - b->g.y;
            bp_clamp(b, s, b->g.zone);
            if (dt > 0.0005) b->g.v = 0.5 * b->g.v + 0.5 * (b->g.ly - b->g.y) / dt;
            b->g.ly = b->g.y, b->g.lt = now;
            if (s->y != was) bp_dirty(b, s == &b->sc ? BD_LIST : BD_LEFT);
        }
        if (!b->g.flung && (b->g.direct ? up : now - b->g.t > BP_FLING_S)) {
            b->g.flung = 1;
            double v = b->g.direct && now - b->g.lt > 0.08 ? 0 : fmax(-BP_FLING_MAX, fmin(BP_FLING_MAX, b->g.v));
            s->v = fabs(v) > BP_FLING_MIN ? v : 0;
        }
    } else if (b->g.phase == 4 && (moved || b->g.t == b->g.t0)) {   /* the scroll bar: its thumb's middle under the finger */
        double all = (double)b->nview * BPG_RH, th = fmax(40, (double)BPG_VH * BPG_VH / (all > 1 ? all : 1));
        b->sc.v = 0;
        b->sc.y = (b->g.y - BPG_LY - th / 2) / fmax(1, BPG_VH - th) * most_of(b, BZ_LIST);
        bp_clamp(b, &b->sc, BZ_LIST);
        bp_press(b, BZ_BAR, 0);
        bp_dirty(b, BD_LIST);
    }
    if (b->g.phase > 1 && (b->g.direct ? up : now - b->g.t > BP_REST_S)) { b->g.phase = 0; b->pad_back = !b->g.direct; bp_press(b, 0, 0); if (b->pad_back) bump(m); }
}

/* the finger at (x, y) of the area; lift: it has gone (the tile) */
static void bp_finger(struct bp_state *b, float x, float y, int got, int direct, double now) {
    double gap = now - b->g.t;
    int drag = b->g.phase == 3 || b->g.phase == 4;
    if (!b->g.phase || (!direct && gap > (drag ? BP_REST_S : BP_GAP_S))) { b->g.phase = 1, b->g.got = 0, b->g.t0 = now, b->g.direct = direct; }
    b->g.x = x, b->g.y = y, b->g.got |= got, b->g.moved = 1, b->g.t = now;
}
static void bp_tick(mgr_t *m, double now) {
    struct bp_state *b = m->bp;
    double dt = b->last > 0 && now > b->last ? fmin(0.05, now - b->last) : 0.003;
    b->last = now;
    if (b->seen_rev != m->rev) {   /* something of the engine's changed: a download's state, the catalog */
        b->seen_rev = m->rev;
        bp_dirty(b, BD_ALL);
    }
    if (b->stale) bp_build(m);
    int play = (ps_rev_extra(m->ps) ? 2 : 0) | (m->ps->pcm != NULL);
    if (play != b->seen_play) { b->seen_play = play; bp_dirty(b, BD_LIST); }
    if (b->shown && !m->busy && !m->job && now - b->last_scan > BP_SCAN_S) { b->last_scan = now; start_job(m, J_LOCAL); }
    if (b->msg[0]) { if (b->msg_until < 0) b->msg_until = now + BP_MSG_S; else if (now > b->msg_until) { b->msg[0] = 0; bp_dirty(b, BD_REST); } }
    bp_gesture(m, now);
    bscroll_t *const all[3] = {&b->sc, &b->st, &b->sa};
    static const int Z[3] = {BZ_LIST, BZ_TYPE, BZ_ARTIST};
    for (int i = 0; i < 3; i++) {   /* a list running on */
        bscroll_t *s = all[i];
        if (s->v == 0) continue;
        s->y += s->v * dt;
        s->v *= exp(-dt / BP_FLING_TAU);
        if (fabs(s->v) < BP_STILL) s->v = 0;
        bp_clamp(b, s, Z[i]);
        bp_dirty(b, i ? BD_LEFT : BD_LIST);
    }
}
static void bp_show(mgr_t *m, int shown) {   /* the page came up, or went */
    struct bp_state *b = m->bp;
    if (b->shown == shown) return;
    b->shown = shown;
    if (!shown) { b->menu = 0; free(b->del); b->del = NULL; b->press = 0; b->sc.v = b->st.v = b->sa.v = 0; if (m->ps->pcm) bp_hush(m); }
    bp_dirty(b, BD_ALL);
}
/* (presets.inc.c) what a download, a refresh, a preview says: shown in the bar */
static void bp_status(mgr_t *m, int kind, const char *s) { if (m->bp && s[0] && s[0] != ' ' && !isdigit((unsigned char)s[0])) bp_say(m->bp, kind == K_ERR, s); }   /* (not "12 presets") */
static void bp_catalog(mgr_t *m) { if (m->bp) { m->bp->stale = 1; if (m->bp->online) m->bp->nview = 0; } }   /* the website's list was read again: the rows' numbers were the old one's */

#ifndef CTRLM_TILE
static void *bp_thread(void *ud) {
    mgr_t *m = ud;
    struct bp_state *b = m->bp;
    int open = 0;              /* (1.7.6) the plugin's screen, any page of it */
    double seen = 0;
    for (;;) {
        if (mgr_live_open(b->live)) { seen = bp_now(); if (!open) app_screen(m, open = 1); }
        else if (open && bp_now() - seen > BP_CLOSED_S) app_screen(m, open = 0);
        pthread_mutex_lock(&m->mu);
        int quit = b->quit, fast;
        if (mgr_live_shown(b->live)) b->seen = bp_now(), bp_show(m, 1);
        else if (b->shown && bp_now() - b->seen > BP_GONE_S) bp_show(m, 0);
        bp_tick(m, bp_now());
        fast = b->g.phase || b->sc.v != 0 || b->st.v != 0 || b->sa.v != 0;
        pthread_mutex_unlock(&m->mu);
        if (quit) return NULL;
        struct timespec t = {0, fast ? 8000000 : b->shown ? 20000000 : 100000000};
        nanosleep(&t, NULL);
    }
}
#endif
static void bp_create(mgr_t *m) {
    struct bp_state *b = m->bp = calloc(1, sizeof *b);
    if (!b) return;
    b->sort[1] = BS_SITE;
    b->stale = 1;
#ifndef CTRLM_TILE
    b->live = mgr_live_create(m);
    b->th_on = pthread_create(&b->th, NULL, bp_thread, m) == 0;
#endif
}
static void bp_destroy(mgr_t *m) {   /* the worker has ended */
    struct bp_state *b = m->bp;
    if (!b) return;
#ifndef CTRLM_TILE
    pthread_mutex_lock(&m->mu);
    b->quit = 1;
    pthread_mutex_unlock(&m->mu);
    if (b->th_on) pthread_join(b->th, NULL);
    mgr_live_destroy(b->live);   /* (nothing draws from here on) */
#endif
    locs_free(b->loc, b->nloc);
    free(b->view), free(b->type), free(b->art), free(b->cur[0]), free(b->cur[1]), free(b->del), free(b->job_path), free(b->heard), free(b->hearing);
    free(b);
    m->bp = NULL;
}
/* pr_tx, pr_ty: the touch pad (0..1, Y up; at rest 0, 0). mu held */
static int bp_set(mgr_t *m, const char *key, const char *val) {
    struct bp_state *b = m->bp;
    int ax = !strcmp(key, "pr_tx") ? 1 : !strcmp(key, "pr_ty") ? 2 : 0;
    if (!ax) return 0;
    if (!b) return 1;
#ifndef CTRLM_TILE
    if (!b->shown) return 1;   /* not a touch: a project's stored values, set again when it loads */
#endif
    float v = (float)atof(val);
    if (ax == 1) b->px = v; else b->py = v;
    if (b->px == 0 && b->py == 0) return 1;   /* the rest position, or MPC echoing it */
    bp_finger(b, b->px * (BPG_W - 1), (1 - b->py) * (BPG_H - 1), ax, 0, bp_now());
    return 1;
}
static int bp_get(mgr_t *m, const char *key, char *out, int n) {
    struct bp_state *b = m->bp;
    int ax = !strcmp(key, "pr_tx") ? 1 : !strcmp(key, "pr_ty") ? 2 : 0;
#ifndef CTRLM_TILE
    if (!strcmp(key, "tag")) { int i = b ? mgr_live_instance(b->live) : -1; snprintf(out, (size_t)n, "%.6f", i < 0 ? 0 : i / 63.0); return 1; }   /* the marker strips' frame */
#endif
    if (!ax || !b) return 0;
    if (b->pad_back) b->pad_back = 0, b->px = b->py = 0;
    snprintf(out, (size_t)n, "%.6f", ax == 1 ? b->px : b->py);
    return 1;
}

#ifdef BP_TEST
/* the tests: what the page shows. "key=value" lines, then a line a row: title|plugin|artist|type|state|play|own */
void bp_dump(void *inst, char *o, size_t n) {
    mgr_t *m = inst;
    pthread_mutex_lock(&m->mu);
    struct bp_state *b = m->bp;
    if (b->stale) bp_build(m);
    const char *it[BPG_DM_N];
    int k = bp_menu(m, it), at = bp_menu_at(m, it, k);
    size_t w = (size_t)snprintf(o, n, "online=%d\nplug=%s\ntype=%s\nartist=%s\nrows=%d\ntotal=%d\nmenu=%d\ndel=%s\nmsg=%s\ny=%.0f\nmenus=", b->online, at < 0 ? "?" : it[at], b->ftype, b->fart,
                                b->nview, b->total, b->menu, b->del ? b->del_name : "", b->msg, b->sc.y);
    for (int i = 0; i < k && w < n; i++) w += (size_t)snprintf(o + w, n - w, "%s%s", i ? "," : "", it[i]);
    for (int i = 0; i < b->ntype && w < n; i++) w += (size_t)snprintf(o + w, n - w, "%s%s:%d", i ? "," : "\ntypes=", b->type[i].name, b->type[i].count);
    for (int i = 0; i < b->nart && w < n; i++) w += (size_t)snprintf(o + w, n - w, "%s%s:%d", i ? "," : "\nartists=", b->art[i].name, b->art[i].count);
    if (w < n) w += (size_t)snprintf(o + w, n - w, "\n");
    for (int i = 0; i < b->nview && w < n; i++) {
        brow_t r = bp_row(m, b->view[i]);
        w += (size_t)snprintf(o + w, n - w, "#%s|%s|%s|%s|%d|%d|%d\n", r.title, r.plugin, r.artist, r.type, r.p ? ps_row_state(m, r.p) : 0, bp_play_state(m, &r), r.l ? r.l->own : 0);
    }
    pthread_mutex_unlock(&m->mu);
}
#endif
