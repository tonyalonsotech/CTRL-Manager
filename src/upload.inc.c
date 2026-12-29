/* Uploading a preset from the MPC. Included by manager.c, after
 * account.inc.c. Signed in, UPLOAD A PRESET opens its pages on the ACCOUNT tab (acc_state 4-7, see acc_view()):
 *   PICK  the user's own saved .xpl files (MPC Documents/Plugin Presets/<Instruments|Insert Effects>/CTRL - VST - <plugin>/), newest first
 *   FORM  NAME (the keyboard: letters, shift, digits, space), TYPE (CTRL Giant / CTRL Hymn), TABLES (from the preset's own state,
 *         found in CTRL Wavetables by ID, else by name), PREVIEW (optional), "I created this preset...", UPLOAD
 *   WAV   the WAVs in MPC Documents/CTRL Previews/ (made at need), newest first; NO PREVIEW
 *   TRIM  START (steps of 0.1 s and 1 s), PLAY / STOP (through CTRL Manager's output), USE
 * The upload (the worker, J_UPLOAD): a multipart POST to mpc.php?action=upload with the token; the preview is the 10 s from START,
 * 44.1 kHz 16-bit, mono or stereo as the file is. The website makes the MP3. */

#define UP_ROWS 8
#define UP_NAME_MAX 40
#define UP_PV_SECS 10.0
#ifdef CTRLM_TILE
#define UP_TITLE "PREVIEW: CHOOSE A SOUND"
#define UP_PUT "Put a WAV, AIFF, FLAC or MP3"
#else
#define UP_TITLE "PREVIEW: CHOOSE A WAV"
#define UP_PUT "Save or export a WAV"
#endif
enum { UP_NONE, UP_PICK, UP_FORM, UP_WAV, UP_TRIM };

typedef struct { char path[PATHN * 2], name[72], sub[64]; long long mtime; } uitem_t;
typedef struct { int osc; char id[17], name[40], path[PATHN * 3]; } utab_t;

static mgr_t *up_owner;   /* (the instance whose type picker is open: up_type_is() has no instance) */

struct up_state {
    int page, kb, shift, list_page;
    uitem_t *items;
    int nitems;
    char xpl[PATHN * 2], plugin[48], name[UP_NAME_MAX + 1], kbtext[UP_NAME_MAX + 1];
    int type;                    /* PTYPES index, -1 none */
    utab_t tab[3];
    int ntab;
    char tab_err[160];
    int agree;
    char wav[PATHN * 2], wav_name[72];
    double wav_secs, start, end, wav_len;   /* (1.1.3: an END of its own; wav_len: the file's length) */
    int have_pv;
    struct { char wav[PATHN * 2], name[72]; double len, start, end; } was;   /* the preview chosen before, for CANCEL */
};
static void up_was(struct up_state *u, int back) {   /* kept, or brought back */
    if (back) memcpy(u->wav, u->was.wav, sizeof u->wav), memcpy(u->wav_name, u->was.name, sizeof u->wav_name), u->wav_len = u->was.len, u->start = u->was.start, u->end = u->was.end;
    else memcpy(u->was.wav, u->wav, sizeof u->wav), memcpy(u->was.name, u->wav_name, sizeof u->wav_name), u->was.len = u->wav_len, u->was.start = u->start, u->was.end = u->end;
}

static int is_synth(const char *plugin) { return known_instrument(plugin); }   /* (1.3.9: by its KNOWN type) */

/* ---- a WAV: its format, and a stretch of it as 16-bit at 44.1 kHz ---- */

typedef struct { int tag, ch, bits, rate; const uint8_t *data; size_t len; } wavinfo_t;

static int wav_parse(const uint8_t *b, size_t n, wavinfo_t *w) {
    memset(w, 0, sizeof *w);
    if (n < 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return 0;
    for (size_t i = 12; i + 8 <= n;) {
        uint32_t sz = (uint32_t)b[i + 4] | (uint32_t)b[i + 5] << 8 | (uint32_t)b[i + 6] << 16 | (uint32_t)b[i + 7] << 24;
        const uint8_t *body = b + i + 8;
        size_t have = n - i - 8 < sz ? n - i - 8 : sz;
        if (!memcmp(b + i, "fmt ", 4) && have >= 16) {
            w->tag = body[0] | body[1] << 8;
            w->ch = body[2] | body[3] << 8;
            w->rate = (int)((uint32_t)body[4] | (uint32_t)body[5] << 8 | (uint32_t)body[6] << 16 | (uint32_t)body[7] << 24);
            w->bits = body[14] | body[15] << 8;
            if (w->tag == 0xFFFE && have >= 26) w->tag = body[24] | body[25] << 8;
        } else if (!memcmp(b + i, "data", 4)) {
            w->data = body, w->len = have;
        }
        i += 8 + (size_t)sz + (sz & 1);
    }
    int known = (w->tag == 1 && (w->bits == 16 || w->bits == 24 || w->bits == 32)) || (w->tag == 3 && w->bits == 32);
    return w->ch >= 1 && w->rate >= 8000 && w->data && known;
}

static double wav_sample(const wavinfo_t *w, size_t frame, int c) {
    const uint8_t *p = w->data + (frame * (size_t)w->ch + (size_t)c) * (size_t)(w->bits / 8);
    if (w->tag == 3) { float f; memcpy(&f, p, 4); return f; }
    if (w->bits == 16) return (int16_t)(p[0] | p[1] << 8) / 32768.0;
    if (w->bits == 24) return (double)((int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8) / 8388608.0;
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) / 2147483648.0;
}

static double wav_secs(const wavinfo_t *w) { return (double)(w->len / ((size_t)w->ch * (size_t)(w->bits / 8))) / w->rate; }

/* secs seconds from start (at most) as 16-bit at 44.1 kHz with `ch_out` channels (1, or 2: more than two are mixed to two) */
static int16_t *wav_segment(const wavinfo_t *w, double start, double secs, int ch_out, long *frames_out) {
    size_t nf = w->len / ((size_t)w->ch * (size_t)(w->bits / 8));
    double s0 = start * w->rate, avail = (double)nf - s0;
    if (avail <= 1) { *frames_out = 0; return NULL; }
    double want = secs * w->rate < avail ? secs * w->rate : avail;
    long out = (long)(want * 44100.0 / w->rate);
    int16_t *pcm = malloc((size_t)(out > 0 ? out : 1) * (size_t)ch_out * sizeof(int16_t));
    if (!pcm) return NULL;
    for (long i = 0; i < out; i++) {
        double x = s0 + (double)i * w->rate / 44100.0;
        size_t a = (size_t)x;
        double t = x - (double)a;
        if (a + 1 >= nf) a = nf - 2, t = 1;
        for (int c = 0; c < ch_out; c++) {
            double v = 0;
            if (ch_out == 1) {   /* mono: all the file's channels, averaged */
                for (int k = 0; k < w->ch; k++) v += wav_sample(w, a, k) * (1 - t) + wav_sample(w, a + 1, k) * t;
                v /= w->ch;
            } else {             /* stereo: a mono file on both sides, else its first two channels */
                int k = w->ch == 1 ? 0 : c;
                v = wav_sample(w, a, k) * (1 - t) + wav_sample(w, a + 1, k) * t;
            }
            long q = lrint(v * 32767.0);
            pcm[i * ch_out + c] = (int16_t)(q > 32767 ? 32767 : q < -32768 ? -32768 : q);
        }
    }
    *frames_out = out;
    return pcm;
}

static int wav_write16(const char *path, const int16_t *pcm, long frames, int ch) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    uint32_t data = (uint32_t)(frames * ch * 2), riff = 36 + data, fmt = 16, rate = 44100, bps = 44100 * (uint32_t)ch * 2;
    uint16_t pcmtag = 1, chs = (uint16_t)ch, align = (uint16_t)(ch * 2), bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcmtag, 2, 1, f); fwrite(&chs, 2, 1, f); fwrite(&rate, 4, 1, f); fwrite(&bps, 4, 1, f); fwrite(&align, 2, 1, f);
    fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    fwrite(pcm, 2, (size_t)(frames * ch), f);
    return fclose(f) == 0 ? 0 : -1;
}

/* ---- a preset's user tables: o<N>_wtid / o<N>_wtname in its state (CTRL Giant 1.7.1 and later) ---- */

static int juce_b64(const char *s, uint8_t **out, size_t *n_out) {
    static const char T[] = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *dot;
    long n = strtol(s, &dot, 10);
    if (*dot != '.' || n <= 0 || n > (1 << 20)) return 0;
    uint8_t *b = calloc((size_t)n, 1);
    if (!b) return 0;
    uint64_t acc = 0;
    int bits = 0;
    long bi = 0;
    for (const char *p = dot + 1; *p && *p != '<' && bi < n; p++) {
        const char *k = strchr(T, *p);
        if (!k || !*p) continue;
        acc |= (uint64_t)(k - T) << bits;
        bits += 6;
        while (bits >= 8 && bi < n) { b[bi++] = (uint8_t)acc; acc >>= 8; bits -= 8; }
    }
    *out = b, *n_out = (size_t)n;
    return bi == n;
}

static void pct_unescape(char *s) {
    char *o = s;
    for (; *s; s++) {
        unsigned v;
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2]) && sscanf(s + 1, "%2x", &v) == 1) { *o++ = (char)v; s += 2; }
        else *o++ = *s;
    }
    *o = 0;
}

/* a preset's settings text (JUCE's VST2 bank chunk in the .xpl's <state>), malloc'd; NULL if it can't be read */
static char *xpl_text(const char *path) {
    char *x = slurp(path, 1u << 20, NULL);
    if (!x) return NULL;
    char *st = strstr(x, "<state>");
    uint8_t *raw = NULL;
    size_t n = 0;
    int ok = st && juce_b64(st + 7, &raw, &n) && n >= 160 && !memcmp(raw, "CcnK", 4) && !memcmp(raw + 8, "FBCh", 4);
    free(x);
    if (!ok) { free(raw); return NULL; }
    size_t cl = (size_t)raw[156] << 24 | (size_t)raw[157] << 16 | (size_t)raw[158] << 8 | raw[159];
    if (160 + cl > n) cl = n - 160;
    char *text = calloc(cl + 1, 1);
    if (text) memcpy(text, raw + 160, cl);
    free(raw);
    return text;
}

/* (1.3.7, the user's spec 2026-11-29) a CTRL Giant sound its Gen 1 build can't play, the same test as CTRL Giant's
 * (from CTRL Giant 1.7.5): UNISON over 4 on an oscillator that is on, an effect in FX 1-4, LFO 3 or 4, ENV 3 or 4,
 * or WAVESTEPPER 2 on. text: its settings ("ctrl_giant:<n>;key=value;..."; a setting at its default is left out; a switch is saved as
 * 0 or 1000000, an option as its number). 1 = needs a Gen 2 (the website's GEN 2 tag), 0 = plays on both. */
static int giant_gen2_only(const char *text) {
    static const struct { const char *key; long def; int sw; } K[] = {
        {"o1_on", 1000000, 1}, {"o2_on", 0, 1}, {"o3_on", 0, 1}, {"o1_uni", 0, 0}, {"o2_uni", 0, 0}, {"o3_uni", 0, 0},
        {"fxa_on", 1, 0}, {"fxb_on", 1, 0}, {"fxc_on", 1, 0}, {"fxd_on", 1, 0},
        {"fxa_type", 0, 0}, {"fxb_type", 0, 0}, {"fxc_type", 0, 0}, {"fxd_type", 0, 0},
        {"l3_on", 0, 1}, {"l4_on", 0, 1}, {"e3_on", 0, 1}, {"e4_on", 0, 1}, {"s2_on", 0, 1}};
    enum { NK = sizeof K / sizeof K[0] };
    long v[NK];
    for (int i = 0; i < NK; i++) v[i] = K[i].def;
    for (const char *p = strchr(text, ';'); p && *p; ) {
        p++;
        const char *eq = strchr(p, '='), *end = strchr(p, ';');
        if (!end) end = p + strlen(p);
        if (eq && eq < end)
            for (int i = 0; i < NK; i++)
                if ((size_t)(eq - p) == strlen(K[i].key) && !strncmp(p, K[i].key, (size_t)(eq - p))) v[i] = strtol(eq + 1, NULL, 10);
        p = *end ? end : NULL;
    }
    #define ON(i) (K[i].sw ? v[i] >= 500000 : v[i] >= 1)
    for (int o = 0; o < 3; o++) if (ON(o) && v[3 + o] > 2) return 1;
    for (int f = 0; f < 4; f++) if (ON(6 + f) && v[10 + f] > 0) return 1;
    for (int i = 14; i < NK; i++) if (ON(i)) return 1;
    #undef ON
    return 0;
}

/* the tables a preset names; -1 if its state can't be read */
static int xpl_tables(const char *path, utab_t tab[3]) {
    char *text = xpl_text(path);
    if (!text) return -1;
    int count = 0;
    memset(tab, 0, sizeof(utab_t) * 3);
    for (char *kv = strtok(text, ";"); kv; kv = strtok(NULL, ";")) {
        int o;
        char *eq = strchr(kv, '=');
        if (!eq || sscanf(kv, "o%d_wt", &o) != 1 || o < 1 || o > 3) continue;
        *eq = 0;
        utab_t *t = &tab[o - 1];
        if (!strcmp(kv + 2, "_wtid")) snprintf(t->id, sizeof t->id, "%s", eq + 1), t->osc = o;
        else if (!strcmp(kv + 2, "_wtname")) { snprintf(t->name, sizeof t->name, "%s", eq + 1); pct_unescape(t->name); t->osc = o; }
    }
    free(text);
    for (int i = 0; i < 3; i++) if (tab[i].osc) tab[count++] = tab[i];
    return count;
}

/* each table's WAV in CTRL Wavetables, by ID, else by name (as CTRL Giant finds it) */
static const char *find_tables(const mgr_t *m, utab_t *tab, int ntab) {
    static char why[160];
    if (!ntab) return NULL;
    const inst_t *g = ps_inst(m->ps, "CTRL Giant");
    if (!g) return "CTRL Giant isn't installed";
    char user[PATHN * 2], p[PATHN * 3], ids[3][10][17], names[3][10][40];
    memset(ids, 0, sizeof ids), memset(names, 0, sizeof names);
    snprintf(user, sizeof user, "%s/CTRL Wavetables", g->vst2);
    for (int f = 0; f < 2; f++) {
        snprintf(p, sizeof p, "%s/%s", user, f ? "ids.txt" : "names.txt");
        char *b = slurp(p, 65536, NULL);
        for (char *l = b ? strtok(b, "\n") : NULL; l; l = strtok(NULL, "\n")) {
            int gg, k;
            char *t = strchr(l, '\t');
            if (!t || sscanf(l, "U%d-%d", &gg, &k) != 2 || gg < 1 || gg > 3 || k < 1 || k > 10) continue;
            t[strcspn(t, "\r")] = 0;
            if (f) snprintf(ids[gg - 1][k - 1], 17, "%s", t + 1);
            else snprintf(names[gg - 1][k - 1], 40, "%s", t + 1);
        }
        free(b);
    }
    for (int i = 0; i < ntab; i++) {
        int at = -1;
        for (int s = 0; s < 30 && at < 0; s++) if (tab[i].id[0] && !strcmp(ids[s / 10][s % 10], tab[i].id)) at = s;
        for (int s = 0; s < 30 && at < 0; s++) if (tab[i].name[0] && !strcasecmp(names[s / 10][s % 10], tab[i].name)) at = s;
        if (at >= 0) snprintf(tab[i].path, sizeof tab[i].path, "%s/U%d-%02d.wav", user, at / 10 + 1, at % 10 + 1);
        if (at < 0 || !is_file(tab[i].path)) {
            snprintf(why, sizeof why, "it uses the table %s, which isn't on this MPC", tab[i].name[0] ? tab[i].name : tab[i].id);
            return why;
        }
        if (!tab[i].name[0]) snprintf(tab[i].name, sizeof tab[i].name, "%s", names[at / 10][at % 10]);
    }
    return NULL;
}

/* a WAV's length in seconds from its header (the file isn't read whole); 0 if it isn't one CTRL Manager reads */
static double wav_file_secs(const char *path) {
    FILE *f = fopen(path, "rb");
    uint8_t head[4096];
    size_t got = f ? fread(head, 1, sizeof head, f) : 0;
    if (f) fclose(f);
    wavinfo_t w;
    if (got < 44 || !wav_parse(head, got, &w)) return 0;
    uint32_t dl = 0;
    for (size_t i = 12; i + 8 <= got; i += 8 + (size_t)(head[i + 4] | head[i + 5] << 8 | head[i + 6] << 16 | (uint32_t)head[i + 7] << 24))
        if (!memcmp(head + i, "data", 4)) { dl = head[i + 4] | head[i + 5] << 8 | head[i + 6] << 16 | (uint32_t)head[i + 7] << 24; break; }
    return (double)dl / ((double)w.ch * (w.bits / 8)) / w.rate;
}

/* START and END: START from 0 to the length less 0.5 s; END after START by 0.5 s to 10 s, and not past the file's end */
static void trim_clamp(struct up_state *u, int moved_end) {
    double len = u->wav_len > 0 ? u->wav_len : 0;
    u->start = floor(u->start * 10 + 0.5) / 10, u->end = floor(u->end * 10 + 0.5) / 10;
    if (u->start > len - 0.5) u->start = len - 0.5 > 0 ? floor((len - 0.5) * 10) / 10 : 0;
    if (u->start < 0) u->start = 0;
    double lo = u->start + 0.5, hi = u->start + UP_PV_SECS < len ? u->start + UP_PV_SECS : len;
    if (moved_end) { if (u->end > hi) u->end = hi; if (u->end < lo) u->end = lo; }
    else { if (u->end > hi) u->end = hi; if (u->end < lo) u->end = hi < lo + UP_PV_SECS ? hi : lo; }
    if (u->end > len) u->end = len;
    u->end = floor(u->end * 10 + 0.5) / 10;
}

/* ---- the lists ---- */

static int item_newest(const void *a, const void *b) {
    long long x = ((const uitem_t *)a)->mtime, y = ((const uitem_t *)b)->mtime;
    return x < y ? 1 : x > y ? -1 : strcasecmp(((const uitem_t *)a)->name, ((const uitem_t *)b)->name);
}

static void name_from_file(const char *file, char *out, size_t n) {   /* letters, digits and spaces (the website's rule) */
    size_t o = 0;
    int sp = 0;
    for (const char *s = file; *s && o + 1 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (isalnum(c) && c < 0x80) { if (sp && o) out[o++] = ' '; sp = 0; if (o + 1 < n) out[o++] = (char)c; }
        else sp = 1;
    }
    out[o] = 0;
}

static void up_scan_presets(mgr_t *m) {   /* mu held: a few small folders */
    struct up_state *u = m->up;
    struct ps_state *s = m->ps;
    free(u->items);
    u->items = calloc(512, sizeof *u->items);
    u->nitems = 0, u->list_page = 0;
    if (!u->items || !s->docs[0]) return;
    for (int i = 0; i < s->ninst; i++) {
        for (int k = 0; k < 2; k++) {
            char dir[PATHN * 2];
            snprintf(dir, sizeof dir, "%s/Plugin Presets/%s/CTRL - VST - %s", s->docs, k ? "Insert Effects" : "Instruments", s->inst[i].name);
            DIR *d = opendir(dir);
            struct dirent *e;
            while (d && (e = readdir(d)) && u->nitems < 512) {
                size_t l = strlen(e->d_name);
                if (l < 5 || strcasecmp(e->d_name + l - 4, ".xpl") || e->d_name[0] == '.') continue;
                uitem_t *it = &u->items[u->nitems];
                struct stat st;
                snprintf(it->path, sizeof it->path, "%s/%s", dir, e->d_name);
                if (stat(it->path, &st) || !S_ISREG(st.st_mode)) continue;
                snprintf(it->name, sizeof it->name, "%.*s", (int)(l - 4), e->d_name);
                snprintf(it->sub, sizeof it->sub, "%s", s->inst[i].name);
                it->mtime = (long long)st.st_mtime;
                u->nitems++;
            }
            if (d) closedir(d);
        }
    }
    qsort(u->items, (size_t)u->nitems, sizeof *u->items, item_newest);
}

#ifdef CTRLM_TILE   /* (its preview editor reads more: tile/src/trim.h) */
static const char *up_audio(const char *name) {   /* a sound's kind by its file's name, NULL: none */
    static const char *const X[][2] = {{".wav", "WAV"}, {".wave", "WAV"}, {".aif", "AIFF"}, {".aiff", "AIFF"}, {".aifc", "AIFF"}, {".flac", "FLAC"}, {".mp3", "MP3"}};
    const char *dot = strrchr(name, '.');
    for (size_t i = 0; dot && i < sizeof X / sizeof X[0]; i++) if (!strcasecmp(dot, X[i][0])) return X[i][1];
    return NULL;
}
#endif
static void up_scan_wavs(mgr_t *m) {   /* mu held */
    struct up_state *u = m->up;
    free(u->items);
    u->items = calloc(512, sizeof *u->items);
    u->nitems = 0, u->list_page = 0;
    char dir[PATHN * 2];
    loc_previews(m, dir, sizeof dir, 1);   /* the ABOUT page's PREVIEWS drive (1.1.4) */
    if (!u->items || !dir[0]) return;
    mkdir(dir, 0755);
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d)) && u->nitems < 512) {
        size_t l = strlen(e->d_name);
#ifdef CTRLM_TILE
        const char *kind = up_audio(e->d_name);
        if (!kind || e->d_name[0] == '.') continue;
#else
        if (l < 5 || strcasecmp(e->d_name + l - 4, ".wav") || e->d_name[0] == '.') continue;
#endif
        uitem_t *it = &u->items[u->nitems];
        struct stat st;
        snprintf(it->path, sizeof it->path, "%s/%s", dir, e->d_name);
        if (stat(it->path, &st) || !S_ISREG(st.st_mode) || st.st_size > (256 << 20)) continue;
#ifdef CTRLM_TILE
        snprintf(it->name, sizeof it->name, "%.*s", (int)(l - strlen(strrchr(e->d_name, '.'))), e->d_name);
#else
        snprintf(it->name, sizeof it->name, "%.*s", (int)(l - 4), e->d_name);
#endif
        /* its length, from the header (the whole file isn't read here) */
        FILE *f = fopen(it->path, "rb");
        uint8_t head[4096];
        size_t got = f ? fread(head, 1, sizeof head, f) : 0;
        if (f) fclose(f);
        wavinfo_t w;
        if (got >= 44 && wav_parse(head, got, &w)) {
            uint32_t dl = 0;
            for (size_t i = 12; i + 8 <= got; i += 8 + (size_t)(head[i + 4] | head[i + 5] << 8 | head[i + 6] << 16 | (uint32_t)head[i + 7] << 24))
                if (!memcmp(head + i, "data", 4)) { dl = head[i + 4] | head[i + 5] << 8 | head[i + 6] << 16 | (uint32_t)head[i + 7] << 24; break; }
            double secs = (double)dl / ((double)w.ch * (w.bits / 8)) / w.rate;
            snprintf(it->sub, sizeof it->sub, "%.1f s  \xc2\xb7  %d kHz  \xc2\xb7  %s", secs, w.rate / 1000, w.ch == 1 ? "mono" : "stereo");
        }
#ifdef CTRLM_TILE
        else snprintf(it->sub, sizeof it->sub, "%s  \xc2\xb7  %.1f MB", kind, (double)st.st_size / (1 << 20));
#else
        else snprintf(it->sub, sizeof it->sub, "not a WAV CTRL Manager reads");
#endif
        it->mtime = (long long)st.st_mtime;
        u->nitems++;
    }
    if (d) closedir(d);
    qsort(u->items, (size_t)u->nitems, sizeof *u->items, item_newest);
}

/* ---- the trim page's player: the 10 s from START, through the PRESETS page's preview player ---- */

static const char *up_load_trim(mgr_t *m, int play) {   /* mu held */
    struct up_state *u = m->up;
    struct ps_state *s = m->ps;
    ps_stop_preview(s);
    if (!play) return NULL;
    size_t n;
    char *b = slurp(u->wav, 256u << 20, &n);
    wavinfo_t w;
    if (!b || !wav_parse((uint8_t *)b, n, &w)) { free(b); return "that WAV can't be read (16, 24 or 32-bit, or 32-bit float)"; }
    long frames;
    int16_t *pcm = wav_segment(&w, u->start, u->end - u->start, 2, &frames);
    free(b);
    if (!pcm) return "there is no sound after START";
    pthread_mutex_lock(&s->pv_mu);
    int16_t *old = s->pcm;
    s->pcm = pcm, s->frames = frames, s->pos = 0;
    snprintf(s->pv_id, sizeof s->pv_id, "upload");
    pthread_mutex_unlock(&s->pv_mu);
    free(old);
    return NULL;
}

/* ---- the upload (worker: J_UPLOAD) ---- */

typedef void curl_mime;
typedef void curl_mimepart;
static struct {
    int tried, ok;
    curl_mime *(*init)(CURL *);
    curl_mimepart *(*addpart)(curl_mime *);
    int (*name)(curl_mimepart *, const char *);
    int (*data)(curl_mimepart *, const char *, size_t);
    int (*filedata)(curl_mimepart *, const char *);
    int (*filename)(curl_mimepart *, const char *);
    void (*free_)(curl_mime *);
} mi;

static int mime_load(void) {
    if (mi.tried) return mi.ok;
    mi.tried = 1;
    if (!curl_load()) return 0;
    void *h = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
    if (!h) return 0;
    mi.init = (curl_mime * (*)(CURL *)) dlsym(h, "curl_mime_init");
    mi.addpart = (curl_mimepart * (*)(curl_mime *)) dlsym(h, "curl_mime_addpart");
    mi.name = (int (*)(curl_mimepart *, const char *))dlsym(h, "curl_mime_name");
    mi.data = (int (*)(curl_mimepart *, const char *, size_t))dlsym(h, "curl_mime_data");
    mi.filedata = (int (*)(curl_mimepart *, const char *))dlsym(h, "curl_mime_filedata");
    mi.filename = (int (*)(curl_mimepart *, const char *))dlsym(h, "curl_mime_filename");
    mi.free_ = (void (*)(curl_mime *))dlsym(h, "curl_mime_free");
    mi.ok = mi.init && mi.addpart && mi.name && mi.data && mi.filedata && mi.filename && mi.free_;
    return mi.ok;
}

static void mime_text(curl_mime *mp, const char *name, const char *v) {
    curl_mimepart *p = mi.addpart(mp);
    mi.name(p, name);
    mi.data(p, v, (size_t)-1);
}
static void mime_file(curl_mime *mp, const char *name, const char *path, const char *fname) {
    curl_mimepart *p = mi.addpart(mp);
    mi.name(p, name);
    mi.filedata(p, path);
    mi.filename(p, fname);
}

typedef struct { int ok; char error[200], field[32], code[24], status[16], message[200]; } upreply_t;
static const char *upreply_member(void *ud, const char *key, const char *v) {
    upreply_t *r = ud;
    if (!strcmp(key, "ok")) { r->ok = j_bool(v); return NULL; }
    if (*j_ws(v) != '"') return NULL;
    if (!strcmp(key, "error")) return j_str(v, r->error, sizeof r->error);
    if (!strcmp(key, "field")) return j_str(v, r->field, sizeof r->field);
    if (!strcmp(key, "code")) return j_str(v, r->code, sizeof r->code);
    if (!strcmp(key, "status")) return j_str(v, r->status, sizeof r->status);
    if (!strcmp(key, "message")) return j_str(v, r->message, sizeof r->message);
    return NULL;
}

static void up_job(mgr_t *m) {
    struct up_state *u = m->up;
    struct acc_state *a = m->acc;
    char token[80], xpl[PATHN * 2], name[UP_NAME_MAX + 1], plugin[48], type[24] = "", wav[PATHN * 2];
    utab_t tab[3];
    int ntab, have_pv;
    double start, end;
    pthread_mutex_lock(&m->mu);
    snprintf(token, sizeof token, "%s", a->token);
    snprintf(xpl, sizeof xpl, "%s", u->xpl);
    snprintf(name, sizeof name, "%s", u->name);
    snprintf(plugin, sizeof plugin, "%s", u->plugin);
    if (u->type >= 0) snprintf(type, sizeof type, "%s", PTYPES[u->type]);
    memcpy(tab, u->tab, sizeof tab);
    ntab = u->ntab, have_pv = u->have_pv, start = u->start, end = u->end;
#ifdef CTRLM_TILE   /* cut already, in the preview editor */
    snprintf(wav, sizeof wav, "%s/clip.wav", m->work), end -= start, start = 0;
#else
    snprintf(wav, sizeof wav, "%s", u->wav);
#endif
    acc_say_locked(m, K_OK, "Uploading %s\xe2\x80\xa6", name);
    pthread_mutex_unlock(&m->mu);

    const char *why = !token[0] ? "you aren't signed in" : !mime_load() ? "this MPC's internet library can't send files" : NULL;
    char pvpath[PATHN + 32];
    snprintf(pvpath, sizeof pvpath, "%s/preview.wav", m->work);
    if (!why && have_pv) {   /* the 10 s from START, 44.1 kHz 16-bit, mono or stereo as the file is */
        size_t n;
        char *b = slurp(wav, 256u << 20, &n);
        wavinfo_t w;
        long frames;
        int16_t *pcm = b && wav_parse((uint8_t *)b, n, &w) ? wav_segment(&w, start, end - start, w.ch == 1 ? 1 : 2, &frames) : NULL;
        if (!pcm || wav_write16(pvpath, pcm, frames, w.ch == 1 ? 1 : 2)) why = "the preview couldn't be prepared";
        free(pcm), free(b);
    }
    sink_t s = {0};
    long code = 0;
    if (!why) {
        char url[PATHN * 2], ua[64], auth[128], v[8];
        snprintf(url, sizeof url, "%splugins/presets/api/mpc.php?action=upload", m->site);
        CURL *c = cu.init();
        curl_mime *mp = c ? mi.init(c) : NULL;
        if (!mp) why = "the upload couldn't start";
        else {
            const char *base = strrchr(xpl, '/');
            mime_file(mp, "preset_file", xpl, base ? base + 1 : "preset.xpl");
            mime_text(mp, "preset_name", name);
            mime_text(mp, "plugin", plugin);
            if (type[0]) mime_text(mp, "type", type);
            mime_text(mp, "agree", "1");
            if (!strcmp(plugin, "CTRL Giant")) {   /* (1.3.7) the website's GEN 2 tag */
                char *text = xpl_text(xpl);
                mime_text(mp, "gen2", text && giant_gen2_only(text) ? "1" : "0");
                free(text);
            }
            for (int i = 0; i < ntab; i++) {
                char f[16], fn[64];
                snprintf(f, sizeof f, "table_%d", tab[i].osc);
                snprintf(fn, sizeof fn, "%s.wav", tab[i].name);
                mime_file(mp, f, tab[i].path, fn);
                snprintf(f, sizeof f, "table_name_%d", tab[i].osc);
                mime_text(mp, f, tab[i].name);
            }
            if (have_pv) mime_file(mp, "preview_wav", pvpath, "preview.wav");
            void *hdr = NULL;
            snprintf(ua, sizeof ua, "CTRL Manager/%s (MPC; Gen%d)", CTRLM_VERSION_TEXT, m->gen);
            snprintf(auth, sizeof auth, "Authorization: Bearer %s", token);
            hdr = cu.slist_append(hdr, auth);
            cu.setopt(c, CU_URL, url);
            cu.setopt(c, CU_USERAGENT, ua);
            if (is_file("/etc/ssl/certs/ca-certificates.crt")) cu.setopt(c, CU_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
            cu.setopt(c, CU_CONNECTTIMEOUT, 15L);
            cu.setopt(c, CU_TIMEOUT, 120L);
            cu.setopt(c, CU_HTTPHEADER, hdr);
            cu.setopt(c, 10269 /* CURLOPT_MIMEPOST */, mp);
            cu.setopt(c, CU_WRITEFUNCTION, on_data);
            cu.setopt(c, CU_WRITEDATA, &s);
            int rc = cu.perform(c);
            if (!rc) cu.getinfo(c, CU_INFO_RESPONSE_CODE, &code);
            else why = "no internet connection";
            cu.cleanup(c);
            mi.free_(mp);
            cu.slist_free_all(hdr);
            (void)v;
        }
    }
    unlink(pvpath);
    upreply_t r;
    memset(&r, 0, sizeof r);
    if (!why && !(s.buf && j_object(s.buf, upreply_member, &r))) why = "the website's answer couldn't be read";
    free(s.buf);
    trace("upload %s: http %ld, %s %s %s", name, code, r.ok ? r.status : "failed", r.field, r.error);
    if (!why && code == 401 && !strcmp(r.code, "signed_out")) {
        reply_t rr;
        memset(&rr, 0, sizeof rr);
        snprintf(rr.code, sizeof rr.code, "signed_out");
        acc_gone(m, code, &rr);
        pthread_mutex_lock(&m->mu);
#ifndef CTRLM_TILE   /* (the tile: signed in again, the form is still there) */
        u->page = UP_NONE;
#endif
        pthread_mutex_unlock(&m->mu);
        return;
    }
    pthread_mutex_lock(&m->mu);
    if (why) acc_say_locked(m, K_ERR, "Not uploaded: %s.", why);
    else if (!r.ok) acc_say_locked(m, K_ERR, "Not uploaded: %s", r.error[0] ? r.error : "the website said no.");
    else {
        if (!strcmp(r.status, "live")) acc_say_locked(m, K_OK, "Posted: %s is on the website.", name);
        else acc_say_locked(m, K_OK, "Queued for review on the website: %s.", name);   /* (the reason is in MY PRESETS; the website's
                                                                                      * message is longer than MPC shows) */
        u->page = UP_NONE;
        ps_stop_preview(m->ps);
    }
    pthread_mutex_unlock(&m->mu);
    if (!why && r.ok) {   /* uploads left, MY PRESETS (without the status line the account read would replace) */
        char keep[200];
        int kind;
        pthread_mutex_lock(&m->mu);
        snprintf(keep, sizeof keep, "%s", a->status);
        kind = a->kind;
        pthread_mutex_unlock(&m->mu);
        acc_job(m);
        pthread_mutex_lock(&m->mu);
        if (a->kind == K_OK) acc_say_locked(m, kind, "%s", keep);
        pthread_mutex_unlock(&m->mu);
    }
}

/* ---- the screen ---- */

static int up_shown(const mgr_t *m) { return m->up && m->up->page != UP_NONE; }
static int up_can_send(const struct up_state *u) {
    return u->name[0] && (!is_synth(u->plugin) || u->type >= 0) && !u->tab_err[0] && u->agree;
}

/* (2026-12-13, the user) a CTRL instrument's sound carries its tags (TITLE, ARTIST, TYPE: "title=..;artist=..;type=..;" in its state,
 * "%XX" escaped; the instruments' src/engine/ctrl_tags.h): the form starts with its TITLE as the NAME (the website's letters, digits
 * and spaces) and its TYPE, if it is one of PTYPES ("Piano": Key). The website writes its own values into the file it stores. */
static void up_from_tags(struct up_state *u) {
    char *text = xpl_text(u->xpl);
    if (!text) return;
    char title[160] = "", type[64] = "";
    for (const char *p = strchr(text, ';'); p && *p; ) {
        p++;
        const char *eq = strchr(p, '='), *end = strchr(p, ';');
        if (!end) end = p + strlen(p);
        if (eq && eq < end) {
            size_t kl = (size_t)(eq - p), vl = (size_t)(end - eq - 1);
            char *d = kl == 5 && !strncmp(p, "title", 5) ? title : kl == 4 && !strncmp(p, "type", 4) ? type : NULL;
            size_t cap = d == title ? sizeof title : sizeof type;
            if (d && vl < cap) { memcpy(d, eq + 1, vl); d[vl] = 0; pct_unescape(d); }
        }
        p = *end ? end : NULL;
    }
    free(text);
    if (title[0]) {
        char nm[UP_NAME_MAX + 1];
        name_from_file(title, nm, sizeof nm);
        if (nm[0]) snprintf(u->name, sizeof u->name, "%s", nm);
    }
    if (!strcasecmp(type, "Piano")) snprintf(type, sizeof type, "Key");
    for (int k = 0; k < NPTYPES; k++) if (!strcasecmp(type, PTYPES[k])) u->type = k;
}

static void up_choose_preset(mgr_t *m, int i) {   /* mu held */
    struct up_state *u = m->up;
    const uitem_t *it = &u->items[i];
    snprintf(u->xpl, sizeof u->xpl, "%s", it->path);
    snprintf(u->plugin, sizeof u->plugin, "%s", it->sub);
    name_from_file(it->name, u->name, sizeof u->name);
    u->type = -1, u->agree = 0, u->have_pv = 0, u->tab_err[0] = 0, u->ntab = 0;
    if (is_synth(u->plugin)) up_from_tags(u);   /* (2026-12-13) the preset's own TITLE and TYPE, if it has them */
    if (!strcmp(u->plugin, "CTRL Giant")) {
        u->ntab = xpl_tables(u->xpl, u->tab);
        if (u->ntab < 0) { u->ntab = 0; snprintf(u->tab_err, sizeof u->tab_err, "This preset's settings can't be read."); }
        else {
            const char *why = find_tables(m, u->tab, u->ntab);
            if (why) snprintf(u->tab_err, sizeof u->tab_err, "Can't upload: %s.", why);
        }
    }
    u->page = UP_FORM;
}

static void up_key(mgr_t *m, const char *k) {   /* the keyboard: kb_A..kb_Z, kb_0..kb_9, kb_space, kb_shift, kb_back, kb_clear, kb_done */
    struct up_state *u = m->up;
    size_t l = strlen(u->kbtext);
    if (!strcmp(k, "sh")) u->shift = !u->shift;
    else if (!strcmp(k, "back")) { if (l) u->kbtext[l - 1] = 0; }
    else if (!strcmp(k, "clear")) u->kbtext[0] = 0;
    else if (!strcmp(k, "cancel")) u->kb = 0;   /* the name as it was */
    else if (!strcmp(k, "done")) {
        name_from_file(u->kbtext, u->name, sizeof u->name);
        u->kb = 0;
    } else if (!strcmp(k, "space")) { if (l && l < UP_NAME_MAX && u->kbtext[l - 1] != ' ') { u->kbtext[l] = ' '; u->kbtext[l + 1] = 0; } }
    else if (strlen(k) == 1 && isalnum((unsigned char)k[0]) && l < UP_NAME_MAX) {
        u->kbtext[l] = isalpha((unsigned char)k[0]) ? (char)(u->shift ? toupper((unsigned char)k[0]) : tolower((unsigned char)k[0])) : k[0];
        u->kbtext[l + 1] = 0;
        if (u->shift && isalpha((unsigned char)k[0])) u->shift = 0;   /* a one-letter shift, as on a phone */
    }
    bump(m);
}

static int up_set(mgr_t *m, const char *key) {   /* mu held; 1 = the upload pages' */
    struct up_state *u = m->up;
    struct acc_state *a = m->acc;
    int idle = !m->busy && !m->job;
    if (strncmp(key, "up_", 3) && strncmp(key, "kb_", 3) && !(key[0] == 'u' && isdigit((unsigned char)key[1]))) return 0;
    if (a->state != AC_IN) return 1;
    if (u->kb) {   /* the keyboard is open: only its keys */
        if (!strncmp(key, "kb_", 3)) up_key(m, key + 3);
        return 1;
    }
    if (!strcmp(key, "up_open") && idle) {
        if (a->have_me && a->left <= 0) { acc_say_locked(m, K_ERR, "No uploads left today. Try again tomorrow."); return 1; }
        up_scan_presets(m);
        u->page = UP_PICK;
        acc_say_locked(m, K_OK, "%s", u->nitems ? "Choose the preset to upload." : "No saved presets for your CTRL plugins: save one on the MPC first.");
    } else if (!strcmp(key, "up_back")) {
        ps_stop_preview(m->ps);
        if (u->page == UP_TRIM) up_was(u, 1);
        u->page = u->page == UP_TRIM ? UP_WAV : u->page == UP_WAV ? UP_FORM : u->page == UP_FORM ? UP_PICK : UP_NONE;
        if (u->page == UP_PICK) up_scan_presets(m);
        if (u->page == UP_WAV) up_scan_wavs(m);
        acc_say_locked(m, K_OK, " ");
    } else if (!strcmp(key, "up_cancel")) { ps_stop_preview(m->ps); u->page = UP_NONE; acc_say_locked(m, K_OK, " "); }
    else if (key[0] == 'u' && isdigit((unsigned char)key[1]) && strstr(key, "_act")) {
        int i = u->list_page * UP_ROWS + atoi(key + 1) - 1;
        if (i < 0 || i >= u->nitems) return 1;
        if (u->page == UP_PICK) { up_choose_preset(m, i); acc_say_locked(m, K_OK, " "); }
        else if (u->page == UP_WAV) {
            up_was(u, 0);
            snprintf(u->wav, sizeof u->wav, "%s", u->items[i].path);
            snprintf(u->wav_name, sizeof u->wav_name, "%s", u->items[i].name);
            u->wav_len = wav_file_secs(u->wav);
            u->start = 0, u->end = UP_PV_SECS;
            trim_clamp(u, 1);
            u->page = UP_TRIM;
            acc_say_locked(m, K_OK, " ");
        }
    } else if (!strcmp(key, "up_prev") || !strcmp(key, "up_next")) {
        int pages = u->nitems ? (u->nitems + UP_ROWS - 1) / UP_ROWS : 1;
        u->list_page += key[3] == 'n' ? 1 : -1;
        if (u->list_page >= pages) u->list_page = pages - 1;
        if (u->list_page < 0) u->list_page = 0;
    } else if (!strcmp(key, "up_name")) { snprintf(u->kbtext, sizeof u->kbtext, "%s", u->name); u->kb = 1, u->shift = 0; }
    else if (!strcmp(key, "up_type") && is_synth(u->plugin)) { m->ps->pick = PK_UPTYPE; m->ps->pick_page = 0; up_owner = m; }
    else if (!strcmp(key, "up_pv")) {
        char pv[PATHN];
        up_scan_wavs(m);
        u->page = UP_WAV;
        loc_previews(m, pv, sizeof pv, 0);
        if (u->nitems) acc_say_locked(m, K_OK, " ");
        else acc_say_locked(m, K_OK, "" UP_PUT " into %s first.", pv[0] ? pv : "MPC Documents/CTRL Previews");
    }
    else if (!strcmp(key, "up_nopv")) { u->have_pv = 0; u->page = UP_FORM; }
    else if (!strcmp(key, "up_agree")) u->agree = !u->agree;
    else if ((!strncmp(key, "up_st_", 6) || !strncmp(key, "up_en_", 6)) && u->page == UP_TRIM) {   /* up_st_m01 ... up_en_p5 */
        const char *k = key + 6;
        double d = (k[0] == 'm' ? -1 : 1) * (!strcmp(k + 1, "01") ? 0.1 : !strcmp(k + 1, "1") ? 1 : 5);
        if (key[3] == 's') u->start += d;
        else u->end += d;
        trim_clamp(u, key[3] == 'e');
        ps_stop_preview(m->ps);
    } else if (!strcmp(key, "up_play") && u->page == UP_TRIM) {   /* from START to END (again from START if playing) */
        const char *why = up_load_trim(m, 1);
        if (why) acc_say_locked(m, K_ERR, "Can't play: %s.", why);
    } else if (!strcmp(key, "up_stop") && u->page == UP_TRIM) ps_stop_preview(m->ps);
    else if (!strcmp(key, "up_trim_cancel") && u->page == UP_TRIM) {   /* back to the form, the preview as it was */
        ps_stop_preview(m->ps);
        up_was(u, 1);
        u->page = UP_FORM;
        acc_say_locked(m, K_OK, " ");
    } else if (!strcmp(key, "up_use") && u->page == UP_TRIM) {
        size_t n;
        char *b = slurp(u->wav, 256u << 20, &n);
        wavinfo_t w;
        if (b && wav_parse((uint8_t *)b, n, &w) && wav_secs(&w) >= u->end - 0.05 && u->end > u->start + 0.4) {
            u->wav_secs = u->end - u->start;
            u->have_pv = 1, u->page = UP_FORM;
            ps_stop_preview(m->ps);
            acc_say_locked(m, K_OK, " ");
        } else acc_say_locked(m, K_ERR, "That WAV can't be used: it can't be read, or there is under half a second after START.");
        free(b);
    } else if (!strcmp(key, "up_send") && u->page == UP_FORM) {
        if (!up_can_send(u)) acc_say_locked(m, K_ERR, "%s", u->tab_err[0] ? u->tab_err : !u->name[0] ? "Give it a name." :
                                                            is_synth(u->plugin) && u->type < 0 ? "Choose a type." : "Tick the box to confirm you made it.");
        else if (idle) start_job(m, J_UPLOAD);
        else acc_say_locked(m, K_ERR, "Busy: wait a moment, then try again.");
    }
    bump(m);
    return 1;
}

static int acc_view(const mgr_t *m) {   /* acc_state as the screen sees it: 4-7 are the upload pages (tools/gen_params.py ACC_STATES) */
    if (m->acc->state != AC_IN || m->up->page == UP_NONE) return m->acc->state;
    return 3 + m->up->page;
}

static int up_get(mgr_t *m, const char *key, char *b, int n) {   /* mu held */
    struct up_state *u = m->up;
    if (strncmp(key, "up_", 3) && strncmp(key, "kb", 2) && !(key[0] == 'u' && isdigit((unsigned char)key[1]))) return 0;
    if (!strcmp(key, "kb")) snprintf(b, n, "%d", u->kb);
    else if (!strcmp(key, "kb_shift")) snprintf(b, n, "%d", u->kb ? 1 + u->shift : 0);   /* hidden, lower, upper */
    else if (!strcmp(key, "kb_text")) snprintf(b, n, "%s_", u->kb ? u->kbtext : "");
    else if (!strncmp(key, "kb_", 3)) snprintf(b, n, "0");
    else if (!strcmp(key, "up_title")) snprintf(b, n, "%s", u->page == UP_PICK ? "UPLOAD A PRESET: CHOOSE ONE" : u->page == UP_WAV ? UP_TITLE : " ");
    else if (!strcmp(key, "up_file")) snprintf(b, n, "%s  \xc2\xb7  %s", strrchr(u->xpl, '/') ? strrchr(u->xpl, '/') + 1 : u->xpl, u->plugin);
    else if (!strcmp(key, "up_name_txt")) snprintf(b, n, "%s", u->name[0] ? u->name : "Tap to name it");
    else if (!strcmp(key, "up_type_txt")) snprintf(b, n, "%s", !is_synth(u->plugin) ? "Not needed for effects" : u->type >= 0 ? PTYPES[u->type] : "Choose a type");
    else if (!strcmp(key, "up_hastype")) snprintf(b, n, "%d", acc_view(m) == 3 + UP_FORM ? 1 + is_synth(u->plugin) : 0);   /* hidden, no, yes */
    else if (!strcmp(key, "up_tabs_txt")) {
        if (u->tab_err[0]) snprintf(b, n, "%s", u->tab_err);
        else if (!strcmp(u->plugin, "CTRL Giant") && u->ntab) {
            int o = 0;
            o += snprintf(b + o, (size_t)n - (size_t)o, "Uploaded with it: ");
            for (int i = 0; i < u->ntab && o < n; i++) o += snprintf(b + o, (size_t)n - (size_t)o, "%s%s", i ? ", " : "", u->tab[i].name);
        } else snprintf(b, n, "%s", !strcmp(u->plugin, "CTRL Giant") ? "No custom wavetables" : "\xe2\x80\x94");
    } else if (!strcmp(key, "up_pv_txt")) {
#ifdef CTRLM_TILE
        if (u->have_pv) snprintf(b, n, "%s  \xc2\xb7  %.3f to %.3f s  \xc2\xb7  %.3f s", u->wav_name, u->start, u->end, u->wav_secs);
        else snprintf(b, n, "None (optional): tap to choose a sound");
#else
        if (u->have_pv) snprintf(b, n, "%s  \xc2\xb7  %.1f to %.1f s  \xc2\xb7  %.1f s", u->wav_name, u->start, u->end, u->wav_secs);
        else snprintf(b, n, "None (optional): tap to choose a WAV");
#endif
    } else if (!strcmp(key, "up_agree_st")) snprintf(b, n, "%d", acc_view(m) == 3 + UP_FORM ? 1 + u->agree : 0);
    else if (!strcmp(key, "up_can")) snprintf(b, n, "%d", acc_view(m) == 3 + UP_FORM ? 1 + up_can_send(u) : 0);
    else if (!strcmp(key, "up_wav_txt")) snprintf(b, n, "%s", u->page == UP_TRIM ? u->wav_name : " ");
    else if (!strcmp(key, "up_start_txt")) snprintf(b, n, "START  %d:%04.1f", (int)u->start / 60, fmod(u->start, 60));
    else if (!strcmp(key, "up_end_txt")) snprintf(b, n, "END  %d:%04.1f", (int)u->end / 60, fmod(u->end, 60));
    else if (!strcmp(key, "up_len_txt")) snprintf(b, n, "%.1f s  \xc2\xb7  MAX 10 s", u->end - u->start);
    else if (!strcmp(key, "up_playing")) snprintf(b, n, "%d", acc_view(m) == 3 + UP_TRIM ? 1 + ps_playing(m->ps, "upload") : 0);
    else if (!strcmp(key, "up_page_txt")) {
        int pages = u->nitems ? (u->nitems + UP_ROWS - 1) / UP_ROWS : 1;
        snprintf(b, n, "%s", u->nitems > UP_ROWS ? "" : " ");
        if (u->nitems > UP_ROWS) snprintf(b, n, "Page %d of %d", u->list_page + 1, pages);
    } else if (!strcmp(key, "up_prev_vis")) snprintf(b, n, "%d", (u->page == UP_PICK || u->page == UP_WAV) && acc_view(m) >= 4 && u->list_page > 0);
    else if (!strcmp(key, "up_next_vis")) snprintf(b, n, "%d", (u->page == UP_PICK || u->page == UP_WAV) && acc_view(m) >= 4 && (u->list_page + 1) * UP_ROWS < u->nitems);
    else if (key[0] == 'u' && isdigit((unsigned char)key[1])) {
        int r = atoi(key + 1) - 1, i = u->list_page * UP_ROWS + r,
            shown = (u->page == UP_PICK || u->page == UP_WAV) && acc_view(m) >= 4 && !u->kb && r >= 0 && r < UP_ROWS && i < u->nitems;
        const char *f = strchr(key, '_');
        if (!f) return 0;
        if (!strcmp(f, "_vis")) snprintf(b, n, "%d", shown);
        else if (!strcmp(f, "_txt")) { if (shown) snprintf(b, n, "%s   \xc2\xb7   %s", u->items[i].name, u->items[i].sub); else snprintf(b, n, " "); }
        else if (!strcmp(f, "_act")) snprintf(b, n, "0");
        else return 0;
    } else if (!strncmp(key, "up_", 3)) snprintf(b, n, "0");   /* the triggers */
    else return 0;
    return 1;
}

static void up_create(mgr_t *m) {
    m->up = calloc(1, sizeof *m->up);
    if (m->up) m->up->type = -1;
}
static void up_destroy(mgr_t *m) {
    if (!m->up) return;
    if (up_owner == m) up_owner = NULL;
    free(m->up->items);
    free(m->up);
}
static void up_set_type(mgr_t *m, int i) { if (m->up && i >= 0 && i < NPTYPES) m->up->type = i; }
static int up_type_is(int i) { return up_owner && up_owner->up && up_owner->up->type == i; }
