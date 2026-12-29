/* The PRESETS page. Included by manager.c
 * (one translation unit: it shares mgr_t, the worker, fetch() and the helpers).
 *
 * The whole list comes from mpc.php?action=catalog; filtering, sorting and paging happen here. A download writes the preset into
 * MPC Documents/Plugin Presets/<Instruments|Insert Effects>/CTRL - VST - <plugin>/, and for a CTRL Giant preset with custom tables
 * first puts each missing table into the next empty user slot, writing CTRL Giant's user table files
 * (U<l>-<ss>.wav, names.txt, ids.txt, the pictures in CTRL Wavetables/Pictures and in CTRL Giant's Plugin Skins, the stamps).
 * A table already on the MPC (same ID) is used where it is. Not enough empty slots: nothing is written.
 * Previews: the MP3 is downloaded and decoded (minimp3, CC0) into memory on the worker; render() only copies samples. */

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "../third_party/minimp3/minimp3.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define PS_ROWS 8          /* rows per page (tools/gen_params.py PS_ROWS) */
#define PICK_CELLS 18      /* the picker's cells, 3 x 6 (tools/gen_params.py PICK_CELLS) */
#define MAXPRE 2000
#define MAXINST 32
#define MAXNAMES 512       /* artists, plugins */
#define PV_MAX_BYTES (4u << 20)
#define PV_MAX_SECS 30

/* the website's TYPES (the user's list, 2026-12-13: "Key" took "Piano"'s place; = the instruments' ctrl_tags.h CTAG_TYPES) */
static const char *PTYPES[] = {"Atmosphere", "Bass", "Bell", "Brass", "FX", "Guitar", "Hit", "Key", "Lead", "Organ", "Pad", "Percussion", "Pluck",
                               "Strings", "Sweep", "Synth", "Vocal", "Wind"};
#define NPTYPES ((int)(sizeof PTYPES / sizeof PTYPES[0]))

typedef struct { char id[17], name[40]; } ptab_t;
typedef struct {
    char id[33], name[72], artist[64], plugin[48], type[24], released[12];
    int order, preview, ntab, missing, gen2;   /* gen2 (1.3.7): needs CTRL Giant on a Gen 2 (the catalog's "gen2") */
    ptab_t tab[3];
} preset_t;
typedef struct { char name[48], ver[16], vst2[PATHN], kind[16]; } inst_t;

enum { SO_ORDER, SO_NAME, SO_ARTIST, SO_PLUGIN, SO_TYPE, SO_TABLES, SO_REL };
enum { PK_NONE, PK_PLUGIN, PK_TYPE, PK_ARTIST, PK_UPTYPE, PK_LOC, PK_SKIN };   /* PK_SKIN (1.2.7): the Default Plugin Skin, about.inc.c */   /* PK_UPTYPE: an upload's type (upload.inc.c); PK_LOC: a file
                                                                      * location's drive (locations.inc.c, the ABOUT page) */
/* pN_state options (tools/gen_params.py PSTATES) */
enum { PS_NONE, PS_DOWNLOAD, PS_DOWNLOADED, PS_NOTINST, PS_NEEDGIANT, PS_MISSING, PS_BUSY };

struct ps_state {
    preset_t *pre;
    int npre, loaded;
    int *view, nview, page;
    int sort, desc;
    int fplug_mode;              /* 0 installed plugins, 1 all, 2 the one in fplug */
    char fplug[48];
    int ftype;                   /* -1 all, else PTYPES index */
    char fartist[64];            /* "" all */
    int excl;
    int pick, pick_page;
    char (*artists)[64];
    int nart;
    char (*plugs)[48];
    int nplug;
    inst_t inst[MAXINST];
    int ninst;
    char docs[PATHN];            /* MPC Documents */
    char status[200];
    int kind;
    char busy_id[33];            /* the preset being downloaded */
    char job_id[33];             /* the download or preview the worker was asked for */
    char (*done)[33];            /* downloaded presets (CTRL Manager Data/downloads.txt) */
    int ndone;
    /* the preview: render() copies from pcm under pv_mu (trylock: never waits) */
    pthread_mutex_t pv_mu;
    int16_t *pcm;
    long frames, pos;
    char pv_id[33], pv_loading[33];
};

static void bp_status(mgr_t *m, int kind, const char *s);   /* (bpage.inc.c) the page in CTRL Giant's style */
static void bp_catalog(mgr_t *m);

static void ps_say_locked(mgr_t *m, int kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->ps->status, sizeof m->ps->status, fmt, ap);
    va_end(ap);
    m->ps->kind = kind;
    bp_status(m, kind, m->ps->status);
    bump(m);
}
static void ps_say(mgr_t *m, int kind, const char *fmt, ...) {
    char b[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    pthread_mutex_lock(&m->mu);
    ps_say_locked(m, kind, "%s", b);
    pthread_mutex_unlock(&m->mu);
}

static void urlenc(const char *s, char *out, size_t n) {
    size_t o = 0;
    for (; *s && o + 4 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, n - o, "%%%02X", c);
    }
    out[o] = 0;
}

static int mkdir_p(const char *path) {
    char p[PATHN * 2];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    return mkdir(p, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

/* path.new, then rename: a power cut leaves the old file or the new one */
static int write_atomic(const char *path, const void *data, size_t len) {
    char tmp[PATHN * 2 + 8];
    snprintf(tmp, sizeof tmp, "%s.new", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    int ok = fwrite(data, 1, len, f) == len;
    ok &= fclose(f) == 0;
    if (!ok || rename(tmp, path) != 0) { unlink(tmp); return -1; }
    return 0;
}

static int copy_file(const char *from, const char *to) {
    size_t n;
    char *b = slurp(from, 16u << 20, &n);
    if (!b) return -1;
    int rc = write_atomic(to, b, n);
    free(b);
    return rc;
}

static void rand_hex16(char out[17]) {
    unsigned char r[8] = {0};
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f || fread(r, 1, 8, f) != 8) { long t = (long)time(NULL) ^ (long)getpid(); memcpy(r, &t, sizeof t < 8 ? sizeof t : 8); }
    if (f) fclose(f);
    for (int i = 0; i < 8; i++) snprintf(out + 2 * i, 3, "%02x", r[i]);
}

/* ---- the catalog ---- */

typedef struct { preset_t *p; int k; } tab_ud_t;

static const char *ptab_member(void *ud, const char *key, const char *v) {
    ptab_t *t = ud;
    if (!strcmp(key, "id")) return j_str(v, t->id, sizeof t->id);
    if (!strcmp(key, "name")) return j_str(v, t->name, sizeof t->name);
    return NULL;
}
static const char *ptab_elem(void *ud, const char *v) {
    preset_t *p = ud;
    if (p->ntab >= 3) return NULL;
    const char *e = j_object(v, ptab_member, &p->tab[p->ntab]);
    if (e) p->ntab++;
    return e;
}
static const char *preset_member(void *ud, const char *key, const char *v) {
    preset_t *p = ud;
    if (!strcmp(key, "id")) return j_str(v, p->id, sizeof p->id);
    if (!strcmp(key, "name")) return j_str(v, p->name, sizeof p->name);
    if (!strcmp(key, "artist")) return j_str(v, p->artist, sizeof p->artist);
    if (!strcmp(key, "plugin")) return j_str(v, p->plugin, sizeof p->plugin);
    if (!strcmp(key, "type")) {
        if (*j_ws(v) != '"') return NULL;
        const char *r = j_str(v, p->type, sizeof p->type);
        if (!strcasecmp(p->type, "Piano")) snprintf(p->type, sizeof p->type, "Key");   /* (2026-12-13) the site's old name for Key */
        return r;
    }
    if (!strcmp(key, "released")) { if (*j_ws(v) == '"') return j_str(v, p->released, sizeof p->released); return NULL; }
    if (!strcmp(key, "order")) { p->order = (int)j_num(v); return NULL; }
    if (!strcmp(key, "preview")) { p->preview = j_bool(v); return NULL; }
    if (!strcmp(key, "tablesMissing")) { p->missing = j_bool(v); return NULL; }
    if (!strcmp(key, "gen2")) { p->gen2 = j_bool(v); return NULL; }
    if (!strcmp(key, "tables")) return j_array(v, ptab_elem, p);
    return NULL;
}
typedef struct { preset_t *pre; int n, ok; } cat_ud_t;
static const char *preset_elem(void *ud, const char *v) {
    cat_ud_t *c = ud;
    if (c->n >= MAXPRE) return NULL;
    preset_t *p = &c->pre[c->n];
    memset(p, 0, sizeof *p);
    p->order = c->n;
    const char *e = j_object(v, preset_member, p);
    if (e && p->id[0] && p->name[0] && p->plugin[0]) c->n++;
    return e;
}
static const char *catalog_member(void *ud, const char *key, const char *v) {
    if (!strcmp(key, "ok")) { ((cat_ud_t *)ud)->ok = j_bool(v); return NULL; }
    if (!strcmp(key, "presets")) return j_array(v, preset_elem, ud);
    return NULL;
}

/* every CTRL plugin installed (any CTRL folder, not just the PLUGINS page's), the copy on this plugin's own drive first */
static void ps_scan_installed(mgr_t *m, inst_t *out, int *nout) {
    char dirs[16][PATHN];
    int nd = vst2_dirs(m, dirs, 16), n = 0;
    for (int d = 0; d < nd; d++) {
        DIR *dh = opendir(dirs[d]);
        struct dirent *de;
        while (dh && (de = readdir(dh)) && n < MAXINST) {
            if (strncmp(de->d_name, "CTRL - VST - ", 13)) continue;
            char pj[PATHN * 2];
            snprintf(pj, sizeof pj, "%s/%s/plugin.json", dirs[d], de->d_name);
            char *js = slurp(pj, 65536, NULL);
            if (!js) continue;
            inst_t t;
            memset(&t, 0, sizeof t);
            if (json_str(js, "name", t.name, sizeof t.name) && !strcmp(t.name, de->d_name + 13)) {
                json_str(js, "version", t.ver, sizeof t.ver);
                json_str(js, "kind", t.kind, sizeof t.kind);
                snprintf(t.vst2, sizeof t.vst2, "%s", dirs[d]);
                int dup = -1;
                for (int i = 0; i < n; i++) if (!strcmp(out[i].name, t.name)) dup = i;
                if (dup < 0) out[n++] = t;
                else if (!strcmp(dirs[d], m->own_vst2)) out[dup] = t;
            }
            free(js);
        }
        if (dh) closedir(dh);
    }
    *nout = n;
}

static const inst_t *ps_inst(const struct ps_state *s, const char *plugin) {
    for (int i = 0; i < s->ninst; i++) if (!strcmp(s->inst[i].name, plugin)) return &s->inst[i];
    return NULL;
}

static void ps_data_path(const mgr_t *m, const char *file, char *out, size_t n) {
    snprintf(out, n, "%s/CTRL Manager Data/%s", m->own_vst2[0] ? m->own_vst2 : m->work, file);
}

static void ps_load_done(mgr_t *m, char (**done)[33], int *ndone) {
    char p[PATHN * 2];
    ps_data_path(m, "downloads.txt", p, sizeof p);
    char *b = slurp(p, 1u << 20, NULL);
    *done = NULL, *ndone = 0;
    if (!b) return;
    int cap = 0;
    for (char *l = strtok(b, "\n"); l; l = strtok(NULL, "\n")) {
        char *tab = strchr(l, '\t');
        if (!tab || tab - l != 32) continue;
        *tab = 0;
        if (!is_file(tab + 1)) continue;   /* the user deleted it: it can be downloaded again */
        if (*ndone == cap) {
            cap = cap ? cap * 2 : 64;
            char (*nd)[33] = realloc(*done, (size_t)cap * 33);
            if (!nd) break;
            *done = nd;
        }
        snprintf((*done)[(*ndone)++], 33, "%s", l);
    }
    free(b);
}

static int ps_is_done(const struct ps_state *s, const char *id) {
    for (int i = 0; i < s->ndone; i++) if (!strcmp(s->done[i], id)) return 1;
    return 0;
}

static int name_cmp(const void *a, const void *b) { return strcasecmp(a, b); }

/* the artists and plugins in the catalog, for the pickers (mu held) */
static void ps_lists(struct ps_state *s) {
    free(s->artists), free(s->plugs);
    s->artists = calloc(MAXNAMES, 64), s->plugs = calloc(MAXNAMES, 48);
    s->nart = s->nplug = 0;
    if (!s->artists || !s->plugs) return;
    for (int i = 0; i < s->npre; i++) {
        int a = 0, p = 0;
        for (int k = 0; k < s->nart; k++) a |= !strcmp(s->artists[k], s->pre[i].artist);
        for (int k = 0; k < s->nplug; k++) p |= !strcmp(s->plugs[k], s->pre[i].plugin);
        if (!a && s->nart < MAXNAMES) snprintf(s->artists[s->nart++], 64, "%s", s->pre[i].artist);
        if (!p && s->nplug < MAXNAMES) snprintf(s->plugs[s->nplug++], 48, "%s", s->pre[i].plugin);
    }
    qsort(s->artists, (size_t)s->nart, 64, name_cmp);
    qsort(s->plugs, (size_t)s->nplug, 48, name_cmp);
}

static int ps_cmp(const void *pa, const void *pb, void *ud) {
    const struct ps_state *s = ud;
    const preset_t *a = &s->pre[*(const int *)pa], *b = &s->pre[*(const int *)pb];
    int c = 0;
    switch (s->sort) {
    case SO_NAME: c = strcasecmp(a->name, b->name); break;
    case SO_ARTIST: c = strcasecmp(a->artist, b->artist); break;
    case SO_PLUGIN: c = strcasecmp(a->plugin, b->plugin); break;
    case SO_TYPE: c = strcasecmp(a->type, b->type); break;
    case SO_TABLES: c = a->ntab - b->ntab; break;
    case SO_REL: c = strcmp(a->released, b->released); break;
    default: break;
    }
    if (s->desc) c = -c;
    return c ? c : a->order - b->order;   /* ties: the admin's order */
}

/* the rows: filtered, sorted (mu held) */
static void ps_build(mgr_t *m) {
    struct ps_state *s = m->ps;
    bp_catalog(m);
    free(s->view);
    s->view = malloc(sizeof(int) * (size_t)(s->npre ? s->npre : 1));
    s->nview = 0;
    if (!s->view) return;
    for (int i = 0; i < s->npre; i++) {
        const preset_t *p = &s->pre[i];
        if (s->fplug_mode == 0 && !ps_inst(s, p->plugin)) continue;
        if (s->fplug_mode == 2 && strcmp(p->plugin, s->fplug)) continue;
        if (s->ftype >= 0 && strcmp(p->type, PTYPES[s->ftype])) continue;
        if (s->fartist[0] && strcmp(p->artist, s->fartist)) continue;
        if (s->excl && p->ntab > 0) continue;
        if (m->gen == 1 && p->gen2) continue;   /* (1.3.7, the user) a Gen 1 MPC lists only the sounds its CTRL Giant plays */
        s->view[s->nview++] = i;
    }
    qsort_r(s->view, (size_t)s->nview, sizeof(int), ps_cmp, s);
    int pages = s->nview ? (s->nview + PS_ROWS - 1) / PS_ROWS : 1;
    if (s->page >= pages) s->page = pages - 1;
    if (s->page < 0) s->page = 0;
    bump(m);
}

/* the worker: the catalog, what is installed, what was downloaded */
static void ps_refresh(mgr_t *m) {
    struct ps_state *s = m->ps;
    inst_t *inst = calloc(MAXINST, sizeof *inst);
    int ninst = 0;
    if (inst) ps_scan_installed(m, inst, &ninst);
    char (*done)[33];
    int ndone;
    ps_load_done(m, &done, &ndone);
    /* MPC Documents: the ABOUT page's PRESETS drive, else the first drive that has one (the internal drive comes first) */
    char docs[PATHN] = "";
    pthread_mutex_lock(&m->mu);
    loc_docs(m, LOC_PS, docs, sizeof docs, 0);
    pthread_mutex_unlock(&m->mu);
    ps_say(m, K_OK, "Reading the presets\xe2\x80\xa6");
    char url[PATHN * 2];
    snprintf(url, sizeof url, "%splugins/presets/api/mpc.php?action=catalog", m->site);
    sink_t sk = {0};
    preset_t *pre = calloc(MAXPRE, sizeof *pre);
    cat_ud_t cu_ = {pre, 0, 0};
    int ok = pre && fetch(m, url, &sk, NULL, 0, 1) == 0 && sk.buf && j_object(sk.buf, catalog_member, &cu_) != NULL && cu_.ok;
    free(sk.buf);
    pthread_mutex_lock(&m->mu);
    if (inst) { memcpy(s->inst, inst, sizeof(inst_t) * (size_t)ninst); s->ninst = ninst; }
    free(s->done);
    s->done = done, s->ndone = ndone;
    snprintf(s->docs, sizeof s->docs, "%s", docs);
    if (ok) {
        free(s->pre);
        s->pre = pre, s->npre = cu_.n, s->loaded = 1;
        pre = NULL;
        ps_lists(s);
    }
    ps_build(m);
    if (!ok)
        ps_say_locked(m, K_ERR, s->loaded ? "The presets couldn't be read again: showing the last list. Tap REFRESH to try again."
                                          : "No internet connection, or the presets couldn't be read. Tap REFRESH to try again.");
    else
        ps_say_locked(m, K_OK, "%d preset%s%s.", s->nview, s->nview == 1 ? "" : "s",
                      s->nview < s->npre ? " match the filters" : "");
    pthread_mutex_unlock(&m->mu);
    free(pre);
    free(inst);
}

/* ---- CTRL Giant's user slots ---- */

typedef struct {
    char vst2[PATHN], giant[PATHN * 2], user[PATHN * 2], look[17];
    char id[3][10][17], name[3][10][40];
    int fixed;                  /* the lists did not match the WAVs: put right here, not on the drive yet */
    char lost[40];              /* the name of a listed table whose WAV is gone */
} slots_t;

/* A write that stopped part way (CTRL Manager 1.7.0 and earlier, with a CTRL Giant that has no EMPTY table picture: 2.2.0) left the
 * WAVs moved and the lists as they were. A table's ID is its WAV's, so the lists are made again from the WAVs that are there. */
static void slots_match(slots_t *sl) {
    static const char *const W = "%s/U%d-%02d.wav";
    slots_t *was = NULL;
    char p[PATHN * 3];
    int have[30], bad = 0;
    for (int s = 0; s < 30; s++) {
        snprintf(p, sizeof p, W, sl->user, s / 10 + 1, s % 10 + 1);
        have[s] = is_file(p);
        bad |= have[s] != (sl->name[s / 10][s % 10][0] || sl->id[s / 10][s % 10][0]);
    }
    if (!bad || !(was = malloc(sizeof *was))) return;
    *was = *sl;
    int found[30] = {0}, moved = 0;
    char now[30][17] = {{0}};
    for (int s = 0; s < 30; s++) {
        size_t n;
        snprintf(p, sizeof p, W, sl->user, s / 10 + 1, s % 10 + 1);
        char *b = have[s] ? slurp(p, 16u << 20, &n) : NULL;
        if (have[s] && !b) { free(was); return; }   /* not readable now: nothing is guessed */
        if (b) sha256_id16(b, n, now[s]);
        free(b);
        for (int o = 0; o < 30 && now[s][0]; o++) if (!strcmp(was->id[o / 10][o % 10], now[s])) found[o] = 1;
        const char *id = was->id[s / 10][s % 10];
        moved |= have[s] && (id[0] ? strcmp(id, now[s]) != 0 : !was->name[s / 10][s % 10][0]);
    }
    if (!moved) { free(was); return; }   /* (only a WAV someone took away: the lists stay as they are) */
    for (int s = 0; s < 30; s++) {
        char *nm = sl->name[s / 10][s % 10], *id = sl->id[s / 10][s % 10];
        nm[0] = id[0] = 0;
        if (!have[s]) continue;
        int o = -1;
        for (int i = 29; i >= 0; i--) if (!strcmp(was->id[i / 10][i % 10], now[s])) o = i;
        if (!strcmp(was->id[s / 10][s % 10], now[s])) o = s;
        if (o < 0 && !found[s] && was->name[s / 10][s % 10][0]) { o = s; found[s] = 1; }   /* (a table of its own slot, with no ID or changed) */
        snprintf(nm, 40, "%s", o >= 0 && was->name[o / 10][o % 10][0] ? was->name[o / 10][o % 10] : "Recovered");
        snprintf(id, 17, "%s", now[s]);
    }
    sl->fixed = 1;
    for (int o = 29; o >= 0; o--) {
        const char *nm = was->name[o / 10][o % 10];
        if (!found[o] && (nm[0] || was->id[o / 10][o % 10][0])) snprintf(sl->lost, sizeof sl->lost, "%s", nm[0] ? nm : "A table");
    }
    free(was);
}

static const char *giant_slots(const mgr_t *m, slots_t *sl) {
    const inst_t *g = ps_inst(m->ps, "CTRL Giant");
    if (!g) return "CTRL Giant isn't installed";
    ver_t v, need = {1, 7, 1};
    if (!parse_ver(g->ver, &v) || ver_cmp(v, need) < 0) return "this preset needs CTRL Giant 1.7.1 or later";
    memset(sl, 0, sizeof *sl);
    snprintf(sl->vst2, sizeof sl->vst2, "%s", g->vst2);
    snprintf(sl->giant, sizeof sl->giant, "%s/CTRL - VST - CTRL Giant", g->vst2);
    snprintf(sl->user, sizeof sl->user, "%s/CTRL Wavetables", g->vst2);
    char p[PATHN * 3];
    size_t n;
    snprintf(p, sizeof p, "%s/Plugin Skins/user_slots.json", sl->giant);
    char *spec = slurp(p, 1u << 20, &n);
    if (!spec) return "CTRL Giant's user wavetable slots weren't found";
    int fmt2 = strstr(spec, "\"format\": 2") || strstr(spec, "\"format\":2");
    sha256_id16(spec, n, sl->look);
    free(spec);
    if (!fmt2) return "this CTRL Giant's wavetable slots are in a format CTRL Manager doesn't know (update CTRL Manager)";
    for (int f = 0; f < 2; f++) {   /* names.txt, ids.txt: "U<l>-<ss>\t<value>" */
        snprintf(p, sizeof p, "%s/%s", sl->user, f ? "ids.txt" : "names.txt");
        char *b = slurp(p, 65536, NULL);
        if (!b) continue;
        for (char *l = strtok(b, "\n"); l; l = strtok(NULL, "\n")) {
            int g_, k;
            char *t = strchr(l, '\t');
            if (!t || sscanf(l, "U%d-%d", &g_, &k) != 2 || g_ < 1 || g_ > 3 || k < 1 || k > 10) continue;
            size_t ln = strlen(t + 1);
            if (ln && t[ln] == '\r') t[ln] = 0;
            if (f) snprintf(sl->id[g_ - 1][k - 1], 17, "%s", t + 1);
            else snprintf(sl->name[g_ - 1][k - 1], 40, "%s", t + 1);
        }
        free(b);
    }
    slots_match(sl);
    return NULL;
}

static int slot_used(const slots_t *sl, int g, int k) { return sl->name[g][k][0] || sl->id[g][k][0]; }

static int slots_free(const slots_t *sl) {
    int n = 0;
    for (int g = 0; g < 3; g++) for (int k = 0; k < 10; k++) n += !slot_used(sl, g, k);
    return n;
}

static int slot_of_id(const slots_t *sl, const char *id) {
    for (int g = 0; g < 3; g++) for (int k = 0; k < 10; k++) if (!strcmp(sl->id[g][k], id)) return g * 10 + k;
    return -1;
}

/* the next empty slot: each list is packed, so the first after a list's last table */
static int slot_next(const slots_t *sl) {
    for (int g = 0; g < 3; g++) {
        int last = -1;
        for (int k = 0; k < 10; k++) if (slot_used(sl, g, k)) last = k;
        if (last < 9) return g * 10 + last + 1;
    }
    return -1;
}

/* one table from mpc.php?action=table into slot (g, k): its WAV, its pictures in both places */
static const char *put_table(mgr_t *m, slots_t *sl, const ptab_t *t, int g, int k) {
    char url[PATHN * 2], dir[PATHN + 32], zip[PATHN + 32];
    snprintf(url, sizeof url, "%splugins/presets/api/mpc.php?action=table&id=%s&look=%s", m->site, t->id, sl->look);
    snprintf(dir, sizeof dir, "%s/table", m->work);
    snprintf(zip, sizeof zip, "%s/table.zip", m->work);
    rm_rf(m, dir);
    mkdir(dir, 0755);
    sink_t s = {0};
    s.f = fopen(zip, "wb");
    if (!s.f) return "the table couldn't be saved for checking";
    int rc = fetch(m, url, &s, NULL, 0, 0);
    fclose(s.f);
    if (rc) return "a wavetable couldn't be downloaded";
    char listp[PATHN + 32];
    snprintf(listp, sizeof listp, "%s/list.txt", m->work);
    char *lv[] = {"unzip", "-l", zip, NULL};
    char *list = run_to(m, lv, listp) == 0 ? slurp(listp, 65536, NULL) : NULL;
    int bad = !list;
    for (const char *l = list; l && *l && !bad; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        long long len;
        char date[32], tm[32];
        int kk = 0;
        char line[512];
        const char *e = strchr(l, '\n');
        snprintf(line, sizeof line, "%.*s", (int)(e ? e - l : (long)strlen(l)), l);
        if (sscanf(line, " %lld %31s %31s %n", &len, date, tm, &kk) != 3 || !kk || !strchr(date, '-') || !strchr(tm, ':')) continue;
        const char *fn = line + kk;
        bad = strcmp(fn, "table.wav") && strcmp(fn, "picture.png") && strcmp(fn, "name_off.png") && strcmp(fn, "name_on.png") &&
              strcmp(fn, "table.json");
    }
    free(list);
    if (bad) { unlink(zip); return "a wavetable download wasn't in the expected form"; }
    char *uv[] = {"unzip", "-q", "-o", zip, "-d", dir, NULL};
    rc = run_to(m, uv, NULL);
    unlink(zip);
    if (rc) return "a wavetable couldn't be unpacked";
    char f[PATHN + 64];
    size_t n;
    snprintf(f, sizeof f, "%s/table.wav", dir);
    char *wav = slurp(f, 16u << 20, &n), id[17];
    if (!wav) return "a wavetable download had no WAV";
    sha256_id16(wav, n, id);
    if (strcmp(id, t->id)) { free(wav); return "a wavetable didn't match its ID"; }
    char dst[PATHN * 3], pics[PATHN * 3];
    snprintf(pics, sizeof pics, "%s/Pictures", sl->user);
    mkdir_p(pics);
    snprintf(dst, sizeof dst, "%s/U%d-%02d.wav", sl->user, g + 1, k + 1);
    rc = write_atomic(dst, wav, n);
    free(wav);
    if (rc) return "a wavetable couldn't be written (is the drive full?)";
    static const char *src[3] = {"picture.png", "name_off.png", "name_on.png"};
    static const char *pat[3] = {"user_wt_U%d-%02d.png", "user_name_U%d-%02d_off.png", "user_name_U%d-%02d_on.png"};
    for (int i = 0; i < 3; i++) {
        char from[PATHN + 64], base[64];
        snprintf(from, sizeof from, "%s/%s", dir, src[i]);
        snprintf(base, sizeof base, pat[i], g + 1, k + 1);
        snprintf(dst, sizeof dst, "%s/%s", pics, base);
        if (copy_file(from, dst)) return "a wavetable's picture couldn't be written";
        snprintf(dst, sizeof dst, "%s/Plugin Skins/%s", sl->giant, base);
        if (copy_file(from, dst)) return "a wavetable's picture couldn't be written";
    }
    snprintf(sl->id[g][k], 17, "%s", t->id);
    snprintf(sl->name[g][k], 40, "%s", t->name[0] ? t->name : "Table");
    rm_rf(m, dir);
    return NULL;
}

static const char *write_slot_lists(const slots_t *sl) {
    char names[4096] = "", ids[4096] = "", p[PATHN * 3], stamp[17];
    for (int g = 0; g < 3; g++)
        for (int k = 0; k < 10; k++) {
            if (sl->name[g][k][0]) snprintf(names + strlen(names), sizeof names - strlen(names), "U%d-%02d\t%s\n", g + 1, k + 1, sl->name[g][k]);
            if (sl->id[g][k][0]) snprintf(ids + strlen(ids), sizeof ids - strlen(ids), "U%d-%02d\t%s\n", g + 1, k + 1, sl->id[g][k]);
        }
    snprintf(p, sizeof p, "%s/names.txt", sl->user);
    if (write_atomic(p, names, strlen(names))) return "names.txt couldn't be written";
    snprintf(p, sizeof p, "%s/ids.txt", sl->user);
    if (write_atomic(p, ids, strlen(ids))) return "ids.txt couldn't be written";
    rand_hex16(stamp);
    snprintf(p, sizeof p, "%s/stamp.txt", sl->user);
    if (write_atomic(p, stamp, 16)) return "stamp.txt couldn't be written";
    /* (1.1.6) CTRL Giant's skin gets every slot's pictures, not only the ones written now: an update of CTRL Giant puts a skin with
     * EMPTY pictures in every slot, and Giant copies Pictures/ into it only while its user_stamp.txt differs from stamp.txt. So all
     * 30 slots, from Pictures/ (EMPTY where a slot has none), as CTRL Giant's user_pictures() does; only then the skin's stamp. If a
     * copy fails the skin's stamp is left alone (removed): CTRL Giant then copies them itself when it loads. (Device, 1.1.5: every
     * user slot showed EMPTY after a WRITE following a CTRL Giant update.) */
    static const char *const KIND[3][2] = {{"user_wt_U%d-%02d.png", "user_wt_empty.png"},
                                           {"user_name_U%d-%02d_off.png", "user_name_empty_off.png"},
                                           {"user_name_U%d-%02d_on.png", "user_name_empty_on.png"}};
    int bad = 0;
    for (int s = 0; s < 30; s++)
        for (int k = 0; k < 3; k++) {
            char name[64], from[PATHN * 3], to[PATHN * 3];
            snprintf(name, sizeof name, KIND[k][0], s / 10 + 1, s % 10 + 1);
            snprintf(from, sizeof from, "%s/Pictures/%s", sl->user, name);
            if (!is_file(from)) snprintf(from, sizeof from, "%s/Plugin Skins/%s", sl->giant, KIND[k][1]);
            snprintf(to, sizeof to, "%s/Plugin Skins/%s", sl->giant, name);
            if (!k && !is_file(from)) { unlink(to); continue; }   /* (CTRL Giant 2.2.0 draws the tables itself: no EMPTY table picture) */
            if (copy_file(from, to)) bad = 1;
        }
    snprintf(p, sizeof p, "%s/Plugin Skins/user_stamp.txt", sl->giant);
    if (bad) { unlink(p); return NULL; }
    if (write_atomic(p, stamp, 16)) unlink(p);
    return NULL;
}

/* ---- downloading a preset ---- */

static void wt_reread(mgr_t *m);   /* (wavetables.inc.c) */

static void safe_file_name(const char *s, char *out, size_t n) {
    size_t o = 0;
    for (; *s && o + 1 < n; s++) {
        unsigned char c = (unsigned char)*s;
        out[o++] = isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')' || c == '&' || c == '\'' || c == '!' || c == ',' ||
                   c == '+' || c == '#' || c == '.' ? (char)c : c >= 0x80 ? (char)c : '_';
    }
    while (o && (out[o - 1] == ' ' || out[o - 1] == '.')) o--;
    out[o] = 0;
    if (!o || out[0] == '.') snprintf(out, n, "Preset");
}

/* (1.6.6, the user) a preset's preview beside it, named as it: CTRL plugins' PRESETS pages play it.
 * 1 written, 0 one is there already (it stays), -1 not an MP3, or not written */
static int ps_keep_preview(const char *xpl, const char *mp3, size_t len) {
    static const char *const X[] = { ".wav", ".mp3", ".WAV", ".MP3" };
    const uint8_t *b = (const uint8_t *)mp3;
    char f[PATHN * 3];
    const int k = (int)strlen(xpl) - 4;
    if (k < 1) return -1;
    for (int i = 0; i < 4; i++) {
        snprintf(f, sizeof f, "%.*s%s", k, xpl, X[i]);
        if (is_file(f)) return 0;
    }
    if (!b || len < 128 || (memcmp(b, "ID3", 3) && !(b[0] == 0xff && (b[1] & 0xe0) == 0xe0))) return -1;
    snprintf(f, sizeof f, "%.*s.mp3", k, xpl);
    return write_atomic(f, mp3, len) ? -1 : 1;
}

/* a preview just played, for a preset downloaded without one (before 1.6.6) */
static void ps_fill_preview(const mgr_t *m, const char *id, const char *mp3, size_t len) {
    char p[PATHN * 2], *save = NULL;
    ps_data_path(m, "downloads.txt", p, sizeof p);
    char *b = slurp(p, 1u << 20, NULL);
    for (char *l = b ? strtok_r(b, "\r\n", &save) : NULL; l; l = strtok_r(NULL, "\r\n", &save))
        if (strlen(l) > 33 && l[32] == '\t' && !strncmp(l, id, 32) && is_file(l + 33)) ps_keep_preview(l + 33, mp3, len);
    free(b);
}

static void ps_download(mgr_t *m) {
    struct ps_state *s = m->ps;
    preset_t p;
    const inst_t *ins;
    inst_t inst;
    char docs[PATHN];
    pthread_mutex_lock(&m->mu);
    int found = -1;
    for (int i = 0; i < s->npre; i++) if (!strcmp(s->pre[i].id, s->job_id)) found = i;
    if (found >= 0) p = s->pre[found];
    ins = found >= 0 ? ps_inst(s, p.plugin) : NULL;
    if (ins) inst = *ins;
    snprintf(docs, sizeof docs, "%s", s->docs);
    snprintf(s->busy_id, sizeof s->busy_id, "%s", s->job_id);
    bump(m);
    pthread_mutex_unlock(&m->mu);
    const char *why = found < 0 ? "it is no longer on the website" : !ins ? "its plugin isn't installed" : !docs[0] ? "MPC Documents wasn't found" : NULL;

    /* CTRL Giant's custom tables first: the ones not on this MPC go into the next empty slots */
    if (!why && p.ntab) {
        slots_t *sl = calloc(1, sizeof *sl);
        why = sl ? giant_slots(m, sl) : "out of memory";
        int need = 0, wrote = 0;
        if (!why) {
            for (int i = 0; i < p.ntab; i++) need += slot_of_id(sl, p.tab[i].id) < 0;
            int fr = slots_free(sl);
            if (need > fr) {
                static char b[200];
                snprintf(b, sizeof b, "it needs %d empty wavetable slot%s and CTRL Giant has %d. Remove tables first, then try again",
                         need, need == 1 ? "" : "s", fr);
                why = b;
            }
        }
        for (int i = 0; i < p.ntab && !why; i++) {
            if (slot_of_id(sl, p.tab[i].id) >= 0) continue;
            int at = slot_next(sl);
            ps_say(m, K_OK, "Downloading the wavetable %s\xe2\x80\xa6", p.tab[i].name);
            why = put_table(m, sl, &p.tab[i], at / 10, at % 10);
            wrote += !why;
        }
        if (wrote) {
            const char *w2 = write_slot_lists(sl);
            if (!why) why = w2;
        }
        free(sl);
    }

    /* the preset, its plugin path pointed at this MPC's plugin folder */
    char dest[PATHN * 3] = "";
    if (!why) {
        ps_say(m, K_OK, "Downloading %s\xe2\x80\xa6", p.name);
        char dir[PATHN * 2], encdir[PATHN * 3], url[PATHN * 4];
        urlenc(inst.vst2, encdir, sizeof encdir);
        snprintf(url, sizeof url, "%splugins/presets/api/file.php?kind=preset&id=%s&dir=%s&zip=0", m->site, p.id, encdir);
        sink_t sk = {0};
        if (fetch(m, url, &sk, NULL, 0, 1) || !sk.buf || !strstr(sk.buf, "<pluginstate")) why = "the preset couldn't be downloaded";
        int inst_kind = !strcmp(inst.kind, "instrument") || (!inst.kind[0] && known_instrument(p.plugin));
        snprintf(dir, sizeof dir, "%s/Plugin Presets/%s/CTRL - VST - %s", docs, inst_kind ? "Instruments" : "Insert Effects", p.plugin);
        if (!why && mkdir_p(dir)) why = "the preset folder couldn't be made";
        if (!why) {
            char base[80];
            safe_file_name(p.name, base, sizeof base);
            snprintf(dest, sizeof dest, "%s/%s.xpl", dir, base);
            for (int k = 2; is_file(dest) && k < 100; k++) snprintf(dest, sizeof dest, "%s/%s (%d).xpl", dir, base, k);
            if (write_atomic(dest, sk.buf, sk.len)) why = "the preset couldn't be written (is the drive full?)";
        }
        free(sk.buf);
    }
    int mute = 0;
    if (!why && p.preview) {
        char url[PATHN * 2];
        sink_t sk = {0};
        snprintf(url, sizeof url, "%splugins/presets/api/file.php?kind=preview&id=%s", m->site, p.id);
        mute = fetch(m, url, &sk, NULL, 0, 1) || !sk.buf || sk.len > PV_MAX_BYTES || ps_keep_preview(dest, sk.buf, sk.len) < 0;
        free(sk.buf);
    }
    if (!why) {   /* remember it */
        char dp[PATHN * 2], dd[PATHN * 2];
        ps_data_path(m, "downloads.txt", dp, sizeof dp);
        dirname_of(dp, dd, sizeof dd);
        mkdir_p(dd);
        FILE *f = fopen(dp, "a");
        if (f) { fprintf(f, "%s\t%s\n", p.id, dest); fclose(f); }
    }
    pthread_mutex_lock(&m->mu);
    s->busy_id[0] = 0;
    if (why) ps_say_locked(m, K_ERR, "%s: %s.", found >= 0 ? p.name : "Download", why);
    else {
        char (*nd)[33] = realloc(s->done, (size_t)(s->ndone + 1) * 33);
        if (nd) { s->done = nd; snprintf(s->done[s->ndone++], 33, "%s", p.id); }
        ps_say_locked(m, K_OK, "%s is in your %s presets%s%s.", p.name, p.plugin, mute ? ", without its preview" : "",
                      p.ntab ? " (reload your project if CTRL Giant is open, to see new tables)" : "");
    }
    pthread_mutex_unlock(&m->mu);
    if (!why && p.ntab) wt_reread(m);   /* (1.1.5) the WAVETABLES page shows the new tables */
}

/* ---- previews ---- */

static int16_t *mp3_pcm(const char *buf, size_t len, long *frames) {   /* 44.1 kHz stereo, PV_MAX_SECS at most (malloc'ed) */
    int16_t *pcm = NULL;
    long cap = 0;
    mp3dec_t d;
    mp3dec_frame_info_t info;
    static int16_t fr[MINIMP3_MAX_SAMPLES_PER_FRAME];
    mp3dec_init(&d);
    size_t off = 0;
    int hz = 0;
    int16_t *raw = NULL;
    long rn = 0, rcap = 0;
    while (off < len) {
        int ns = mp3dec_decode_frame(&d, (const uint8_t *)buf + off, (int)(len - off), fr, &info);
        if (!info.frame_bytes) break;
        off += (size_t)info.frame_bytes;
        if (ns <= 0) continue;
        if (!hz) hz = info.hz;
        if (rn + ns > (long)PV_MAX_SECS * (hz ? hz : 44100)) break;
        if (rn + ns > rcap) {
            rcap = (rn + ns) * 2;
            int16_t *nr = realloc(raw, (size_t)rcap * 2 * sizeof(int16_t));
            if (!nr) break;
            raw = nr;
        }
        for (int i = 0; i < ns; i++) {
            raw[2 * (rn + i)] = fr[i * info.channels];
            raw[2 * (rn + i) + 1] = fr[i * info.channels + (info.channels > 1)];
        }
        rn += ns;
    }
    if (rn && hz > 0) {   /* to 44.1 kHz (linear) */
        cap = (long)((double)rn * 44100 / hz) + 1;
        pcm = malloc((size_t)cap * 2 * sizeof(int16_t));
        for (long i = 0; pcm && i < cap; i++) {
            double x = (double)i * hz / 44100;
            long a = (long)x;
            double t = x - a;
            if (a >= rn - 1) { a = rn - 1; t = 0; }
            for (int c = 0; c < 2; c++)
                pcm[2 * i + c] = (int16_t)lrint(raw[2 * a + c] * (1 - t) + (a + 1 < rn ? raw[2 * (a + 1) + c] : 0) * t);
        }
        *frames = pcm ? cap : 0;
    }
    free(raw);
    return pcm;
}

static void ps_preview(mgr_t *m) {
    struct ps_state *s = m->ps;
    char id[33], url[PATHN * 2];
    pthread_mutex_lock(&m->mu);
    snprintf(id, sizeof id, "%s", s->job_id);
    snprintf(s->pv_loading, sizeof s->pv_loading, "%s", id);
    bump(m);
    pthread_mutex_unlock(&m->mu);
    snprintf(url, sizeof url, "%splugins/presets/api/file.php?kind=preview&id=%s", m->site, id);
    sink_t sk = {0};
    long frames = 0;
    int16_t *pcm = fetch(m, url, &sk, NULL, 0, 1) == 0 && sk.buf && sk.len <= PV_MAX_BYTES ? mp3_pcm(sk.buf, sk.len, &frames) : NULL;
    if (pcm) ps_fill_preview(m, id, sk.buf, sk.len);
    free(sk.buf);
    pthread_mutex_lock(&s->pv_mu);
    int16_t *old = s->pcm;
    s->pcm = pcm, s->frames = frames, s->pos = 0;
    snprintf(s->pv_id, sizeof s->pv_id, "%s", pcm ? id : "");
    pthread_mutex_unlock(&s->pv_mu);
    free(old);
    pthread_mutex_lock(&m->mu);
    s->pv_loading[0] = 0;
    if (!pcm) ps_say_locked(m, K_ERR, "The preview couldn't be played.");
    bump(m);
    pthread_mutex_unlock(&m->mu);
}

static void ps_stop_preview(struct ps_state *s) {
    pthread_mutex_lock(&s->pv_mu);
    int16_t *old = s->pcm;
    s->pcm = NULL, s->frames = s->pos = 0, s->pv_id[0] = 0;
    pthread_mutex_unlock(&s->pv_mu);
    free(old);
}

static int ps_playing(struct ps_state *s, const char *id) {   /* not from the audio thread */
    pthread_mutex_lock(&s->pv_mu);
    int on = s->pcm && s->pos < s->frames && !strcmp(s->pv_id, id);
    pthread_mutex_unlock(&s->pv_mu);
    return on;
}

static void ps_render(mgr_t *m, int16_t *out, int frames) {
    struct ps_state *s = m->ps;
    if (!s || pthread_mutex_trylock(&s->pv_mu)) return;
    if (s->pcm && s->pos < s->frames) {
        long k = s->frames - s->pos < frames ? s->frames - s->pos : frames;
        memcpy(out, s->pcm + 2 * s->pos, (size_t)k * 2 * sizeof(int16_t));
        s->pos += k;
    }
    pthread_mutex_unlock(&s->pv_mu);
}

/* ---- the screen ---- */

static int ps_pick_count(const mgr_t *m) {
    const struct ps_state *s = m->ps;
    if (s->pick == PK_LOC) return loc_pick_count(m);
    if (s->pick == PK_SKIN) return DSKIN_N;
    return s->pick == PK_PLUGIN ? 2 + s->nplug : s->pick == PK_TYPE ? 1 + NPTYPES : s->pick == PK_ARTIST ? 1 + s->nart : s->pick == PK_UPTYPE ? NPTYPES : 0;
}
static void ps_pick_label(const mgr_t *m, int i, char *b, int n) {
    const struct ps_state *s = m->ps;
    if (s->pick == PK_SKIN) snprintf(b, n, "%s", DSKIN_LABEL[i]);
    else if (s->pick == PK_LOC) loc_pick_label(m, i, b, (size_t)n);
    else if (s->pick == PK_PLUGIN) snprintf(b, n, "%s", i == 0 ? "Installed plugins" : i == 1 ? "All plugins" : s->plugs[i - 2]);
    else if (s->pick == PK_TYPE) snprintf(b, n, "%s", i == 0 ? "All types" : PTYPES[i - 1]);
    else if (s->pick == PK_UPTYPE) snprintf(b, n, "%s", PTYPES[i]);
    else snprintf(b, n, "%s", i == 0 ? "All artists" : s->artists[i - 1]);
}
static int ps_pick_selected(const mgr_t *m, int i) {
    const struct ps_state *s = m->ps;
    if (s->pick == PK_LOC) return loc_pick_selected(m, i);
    if (s->pick == PK_SKIN) return !strcmp(m->dskin, DSKIN_NAME[i]);
    if (s->pick == PK_PLUGIN) return i < 2 ? s->fplug_mode == i : s->fplug_mode == 2 && !strcmp(s->fplug, s->plugs[i - 2]);
    if (s->pick == PK_TYPE) return s->ftype == i - 1;
    if (s->pick == PK_UPTYPE) return up_type_is(i);
    return i == 0 ? !s->fartist[0] : !strcmp(s->fartist, s->artists[i - 1]);
}
static void ps_pick_choose(mgr_t *m, int i) {
    struct ps_state *s = m->ps;
    if (s->pick == PK_SKIN) {     /* (1.2.7) the Default Plugin Skin: kept, then put on every CTRL plugin (the worker) */
        dskin_choose(m, i);
        s->pick = PK_NONE;
        bump(m);
        return;
    }
    if (s->pick == PK_LOC) {      /* a file location (the ABOUT page): the presets' MPC Documents follows at once */
        loc_pick_choose(m, i);
        if (m->loc_which == LOC_PS) loc_docs(m, LOC_PS, s->docs, sizeof s->docs, 0);
        s->pick = PK_NONE;
        bump(m);
        return;
    }
    if (s->pick == PK_UPTYPE) {   /* an upload's type: no list to rebuild */
        up_set_type(m, i);
        s->pick = PK_NONE;
        bump(m);
        return;
    }
    if (s->pick == PK_PLUGIN) {
        s->fplug_mode = i < 2 ? i : 2;
        if (i >= 2) snprintf(s->fplug, sizeof s->fplug, "%s", s->plugs[i - 2]);
    } else if (s->pick == PK_TYPE) s->ftype = i - 1;
    else snprintf(s->fartist, sizeof s->fartist, "%s", i == 0 ? "" : s->artists[i - 1]);
    trace("picker %d: chose %d, closed", s->pick, i);
    s->pick = PK_NONE;
    s->page = 0;
    ps_build(m);
}

static int ps_row_state(const mgr_t *m, const preset_t *p) {
    const struct ps_state *s = m->ps;
    if (!strcmp(s->busy_id, p->id)) return PS_BUSY;
    if (ps_is_done(s, p->id)) return PS_DOWNLOADED;
    if (!ps_inst(s, p->plugin)) return PS_NOTINST;
    if (p->ntab && p->missing) return PS_MISSING;
    if (p->ntab) {
        const inst_t *g = ps_inst(s, "CTRL Giant");
        ver_t v, need = {1, 7, 1};
        if (!g || !parse_ver(g->ver, &v) || ver_cmp(v, need) < 0) return PS_NEEDGIANT;
    }
    return PS_DOWNLOAD;
}

static int ps_icon(const char *plugin) {   /* pN_icon: the PLUGINS page's icons where there is one, else the generic CTRL one */
    for (int i = 0; i < NKNOWN; i++) if (!strcmp(KNOWN[i].name, plugin)) return icon_index(KNOWN[i].icon);
    return icon_index("generic");
}

static void short_date(const char *ymd, char *b, int n) {   /* "2026-11-22" -> "22 Nov 2026" */
    static const char *mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int y, mo, d;
    if (sscanf(ymd, "%d-%d-%d", &y, &mo, &d) == 3 && mo >= 1 && mo <= 12) snprintf(b, n, "%d %s %d", d, mon[mo - 1], y);
    else snprintf(b, n, "\xe2\x80\x94");
}

/* triggers; mu held. 1 = the key was the PRESETS page's */
static int ps_set(mgr_t *m, const char *key) {
    struct ps_state *s = m->ps;
    int idle = !m->busy && !m->job;
    static const struct { const char *k; int so; } HEAD[] = {{"s_name", SO_NAME}, {"s_artist", SO_ARTIST}, {"s_plugin", SO_PLUGIN},
                                                             {"s_type", SO_TYPE}, {"s_tables", SO_TABLES}, {"s_rel", SO_REL}};
    if (!strcmp(key, "pick_close")) { trace("picker closed"); s->pick = PK_NONE; bump(m); return 1; }
    if (!strcmp(key, "pick_prev") || !strcmp(key, "pick_next")) {
        int pages = (ps_pick_count(m) + PICK_CELLS - 1) / PICK_CELLS;
        s->pick_page += key[5] == 'n' ? 1 : -1;
        if (s->pick_page >= pages) s->pick_page = pages - 1;
        if (s->pick_page < 0) s->pick_page = 0;
        bump(m);
        return 1;
    }
    if (!strncmp(key, "pk", 2) && isdigit((unsigned char)key[2]) && strstr(key, "_act")) {
        int i = s->pick_page * PICK_CELLS + atoi(key + 2) - 1;
        if (s->pick && i >= 0 && i < ps_pick_count(m)) ps_pick_choose(m, i);
        return 1;
    }
    if (s->pick || m->confirm) trace("ignored under the picker/dialog: %s", key);
    if (s->pick || m->confirm) return !strncmp(key, "p", 1) || !strncmp(key, "s_", 2) || !strncmp(key, "f_", 2) || !strcmp(key, "excl_btn");
    if (!strcmp(key, "ps_refresh")) { if (idle) start_job(m, J_REFRESH); return 1; }
    if (!strcmp(key, "f_plugin_btn") || !strcmp(key, "f_type_btn") || !strcmp(key, "f_artist_btn")) {
        s->pick = key[2] == 'p' ? PK_PLUGIN : key[2] == 't' ? PK_TYPE : PK_ARTIST;
        s->pick_page = 0;
        trace("picker %d opened", s->pick);
        bump(m);
        return 1;
    }
    if (!strcmp(key, "excl_btn")) { s->excl = !s->excl; s->page = 0; ps_build(m); return 1; }
    for (size_t i = 0; i < sizeof HEAD / sizeof HEAD[0]; i++)
        if (!strcmp(key, HEAD[i].k)) {
            if (s->sort == HEAD[i].so) s->desc = !s->desc;
            else s->sort = HEAD[i].so, s->desc = HEAD[i].so == SO_REL;   /* RELEASED: newest first */
            s->page = 0;
            ps_build(m);
            return 1;
        }
    if (!strcmp(key, "ps_prev") || !strcmp(key, "ps_next")) {
        int pages = s->nview ? (s->nview + PS_ROWS - 1) / PS_ROWS : 1;
        s->page += key[3] == 'n' ? 1 : -1;
        if (s->page >= pages) s->page = pages - 1;
        if (s->page < 0) s->page = 0;
        bump(m);
        return 1;
    }
    if (key[0] == 'p' && isdigit((unsigned char)key[1]) && key[2] == '_') {
        int r = key[1] - '1', i = s->page * PS_ROWS + r;
        if (r < 0 || r >= PS_ROWS || i >= s->nview) return 1;
        const preset_t *p = &s->pre[s->view[i]];
        if (!strcmp(key + 3, "act")) {
            if (idle && ps_row_state(m, p) == PS_DOWNLOAD) {
                snprintf(s->job_id, sizeof s->job_id, "%s", p->id);
                start_job(m, J_DOWNLOAD);
            } else if (!idle && ps_row_state(m, p) == PS_DOWNLOAD)
                ps_say_locked(m, K_ERR, "Busy: wait a moment, then try again.");
        } else if (!strcmp(key + 3, "pvbtn") && p->preview) {
            if (ps_playing(s, p->id)) ps_stop_preview(s);
            else if (idle) {
                ps_stop_preview(s);
                snprintf(s->job_id, sizeof s->job_id, "%s", p->id);
                start_job(m, J_PREVIEW);
            }
            bump(m);
        }
        return 1;
    }
    return 0;
}

/* values; mu held. 1 = answered */
static int ps_get(mgr_t *m, const char *key, char *b, int n) {
    struct ps_state *s = m->ps;
    /* the picker and the PLUGINS dialog are drawn over the page. Its pictures stay as they are underneath (as the Plugin Manager's
     * pop-ups): hiding them changed ~75 values at once, each reported to MPC in turn, and it froze for seconds (device, 1.0.2).
     * Its text is blanked (over), which costs nothing: MPC re-reads text only on a screen update. Taps under an open picker are
     * ignored in ps_set(). */
    int over = s->pick || m->confirm;
    if (!strcmp(key, "ps_status")) snprintf(b, n, "%s", s->kind == K_OK && !over ? s->status : " ");
    else if (!strcmp(key, "ps_status_err")) snprintf(b, n, "%s", s->kind == K_ERR && !over ? s->status : " ");
    else if (!strcmp(key, "ps_kind")) snprintf(b, n, "%d", s->kind == K_ERR);
    else if (!strcmp(key, "ps_bar")) snprintf(b, n, "1");
    else if (!strcmp(key, "f_plugin_txt")) snprintf(b, n, "%s", over ? " " : s->fplug_mode == 0 ? "Installed plugins" : s->fplug_mode == 1 ? "All plugins" : s->fplug);
    else if (!strcmp(key, "f_type_txt")) snprintf(b, n, "%s", over ? " " : s->ftype < 0 ? "All types" : PTYPES[s->ftype]);
    else if (!strcmp(key, "f_artist_txt")) snprintf(b, n, "%s", over ? " " : s->fartist[0] ? s->fartist : "All artists");
    else if (!strcmp(key, "excl")) snprintf(b, n, "%d", 1 + s->excl);
    else if (key[0] == 'h' && key[1] == '_') {
        static const char *H[] = {"name", "artist", "plugin", "type", "tables", "rel"};
        int so = 0;
        for (int i = 0; i < 6; i++) if (!strcmp(key + 2, H[i])) so = i + 1;
        snprintf(b, n, "%d", so && s->sort == so ? 1 + s->desc : 0);
    } else if (!strcmp(key, "ps_page")) {
        int pages = s->nview ? (s->nview + PS_ROWS - 1) / PS_ROWS : 1;
        if (over || !s->loaded) snprintf(b, n, " ");
        else snprintf(b, n, "Page %d of %d  \xc2\xb7  %d preset%s", s->page + 1, pages, s->nview, s->nview == 1 ? "" : "s");
    } else if (!strcmp(key, "ps_prev_vis")) snprintf(b, n, "%d", s->page > 0);
    else if (!strcmp(key, "ps_next_vis")) snprintf(b, n, "%d", (s->page + 1) * PS_ROWS < s->nview);
    else if (!strcmp(key, "pick")) snprintf(b, n, "%d", s->pick != PK_NONE && !m->confirm);
    else if (!strcmp(key, "pick_title")) snprintf(b, n, "%s", s->pick == PK_PLUGIN ? "PLUGIN" : s->pick == PK_TYPE || s->pick == PK_UPTYPE ? "TYPE" : s->pick == PK_ARTIST ? "ARTIST" :
                                                        s->pick == PK_SKIN ? "DEFAULT PLUGIN SKIN" : s->pick == PK_LOC ? (m->loc_which == LOC_PV ? "PREVIEWS: DRIVE" : m->loc_which == LOC_PS ? "PRESETS: DRIVE" : "PLUGINS: DRIVE") : " ");
    else if (!strcmp(key, "pick_prev_vis")) snprintf(b, n, "%d", s->pick && s->pick_page > 0);
    else if (!strcmp(key, "pick_next_vis")) snprintf(b, n, "%d", s->pick && (s->pick_page + 1) * PICK_CELLS < ps_pick_count(m));
    else if (!strncmp(key, "pk", 2) && isdigit((unsigned char)key[2])) {
        int c = atoi(key + 2) - 1, i = s->pick_page * PICK_CELLS + c, has = s->pick && c >= 0 && c < PICK_CELLS && i < ps_pick_count(m);
        const char *f = strchr(key, '_');
        if (!f) return 0;
        if (!strcmp(f, "_state")) snprintf(b, n, "%d", has ? 1 + ps_pick_selected(m, i) : 0);
        else if (!strcmp(f, "_txt")) { if (has) ps_pick_label(m, i, b, n); else snprintf(b, n, " "); }
        else if (!strcmp(f, "_act")) snprintf(b, n, "0");
        else return 0;
    } else if (key[0] == 'p' && isdigit((unsigned char)key[1]) && key[2] == '_') {
        int r = key[1] - '1', i = s->page * PS_ROWS + r, shown = r >= 0 && r < PS_ROWS && i < s->nview;
        const preset_t *p = shown ? &s->pre[s->view[i]] : NULL;
        const char *f = key + 3;
        if (!strcmp(f, "vis")) snprintf(b, n, "%d", shown);
        else if (!strcmp(f, "act") || !strcmp(f, "pvbtn")) snprintf(b, n, "0");
        else if (!strcmp(f, "state")) snprintf(b, n, "%d", shown ? ps_row_state(m, p) : 0);
        else if (!strcmp(f, "icon")) snprintf(b, n, "%d", shown ? ps_icon(p->plugin) : 0);
        else if (!strcmp(f, "tabs")) snprintf(b, n, "%d", shown ? p->ntab : 0);
        else if (!strcmp(f, "pv")) snprintf(b, n, "%d", !shown || !p->preview ? 0 : !strcmp(s->pv_loading, p->id) ? 3 : ps_playing(s, p->id) ? 2 : 1);
        else if (!shown || over) snprintf(b, n, " ");   /* (text: blanked under a pop-up) */
        else if (!strcmp(f, "name")) snprintf(b, n, "%s", p->name);
        else if (!strcmp(f, "artist")) snprintf(b, n, "%s", p->artist);
        else if (!strcmp(f, "plugin")) snprintf(b, n, "%s", p->plugin);
        else if (!strcmp(f, "type")) snprintf(b, n, "%s", p->type[0] ? p->type : "\xe2\x80\x94");
        else if (!strcmp(f, "rel")) short_date(p->released, b, n);
        else return 0;
    } else if (!strcmp(key, "ps_refresh") || !strcmp(key, "f_plugin_btn") || !strcmp(key, "f_type_btn") || !strcmp(key, "f_artist_btn") ||
               !strcmp(key, "excl_btn") || !strncmp(key, "s_", 2) || !strcmp(key, "ps_prev") || !strcmp(key, "ps_next") ||
               !strcmp(key, "pick_prev") || !strcmp(key, "pick_next") || !strcmp(key, "pick_close"))
        snprintf(b, n, "0");
    else return 0;
    return 1;
}

/* the preview's end changes what the row shows, without the engine being told: part of display_rev */
static int ps_rev_extra(struct ps_state *s) {
    if (pthread_mutex_trylock(&s->pv_mu)) return 0;
    int ended = s->pcm && s->pos >= s->frames;
    pthread_mutex_unlock(&s->pv_mu);
    return ended;
}

static void ps_create(mgr_t *m) {
    struct ps_state *s = calloc(1, sizeof *s);
    m->ps = s;
    if (!s) return;
    pthread_mutex_init(&s->pv_mu, NULL);
    s->ftype = -1;
    snprintf(s->status, sizeof s->status, " ");
}

static void ps_destroy(mgr_t *m) {
    struct ps_state *s = m->ps;
    if (!s) return;
    free(s->pre), free(s->view), free(s->artists), free(s->plugs), free(s->done), free(s->pcm);
    pthread_mutex_destroy(&s->pv_mu);
    free(s);
}
