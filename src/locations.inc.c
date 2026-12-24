/* File locations (1.1.4, the ABOUT page): where CTRL Manager puts previews, presets and plugins. Included by manager.c before
 * presets.inc.c.
 *
 * MPC only lists plugins from <drive>/VST2 Plugins and presets from <drive>/MPC Documents/Plugin Presets, so what can change is the
 * drive; the folder on it is fixed:
 *   PREVIEWS  <drive>/MPC Documents/CTRL Previews   (the WAVs an upload's preview is cut from)
 *   PRESETS   <drive>/MPC Documents                 (downloads go into Plugin Presets/..., uploads are listed from there)
 *   PLUGINS   <drive>/VST2 Plugins                  (new installs; an update stays where the plugin already is)
 * Default (nothing chosen): MPC Documents on the first drive that has one (the internal drive comes first), and the VST2 Plugins
 * folder CTRL Manager runs from. A choice is kept in CTRL Manager Data/locations.txt ("previews=<drive>" etc.); a chosen drive
 * that isn't there (a USB stick taken out) falls back to the default. The picker lists the drives found. */

enum { LOC_PV, LOC_PS, LOC_PL, NLOC };
static const char *LOC_KEY[NLOC] = {"previews", "presets", "plugins"};

static int mkdir_p(const char *path);

static const char *const DRIVE_PATS[] = {"/storage", "/nvme", "/media/*", "/mnt/*"};

/* every drive root (CTRLM_ROOTS when testing), in the order the MPC's are searched */
static int drive_roots(const mgr_t *m, char out[][PATHN], int max) {
    char list[PATHN];
    const char *pats[32];
    int np = 0, k = 0;
    if (m->roots[0]) {
        snprintf(list, sizeof list, "%s", m->roots);
        for (char *s = strtok(list, ":"); s && np < 32; s = strtok(NULL, ":")) pats[np++] = s;
    } else
        for (int i = 0; i < 4; i++) pats[np++] = DRIVE_PATS[i];
    for (int i = 0; i < np && k < max; i++) {
        glob_t g;
        if (glob(pats[i], GLOB_NOSORT, NULL, &g) != 0) continue;
        for (size_t j = 0; j < g.gl_pathc && k < max; j++) {
            int dup = 0;
            for (int q = 0; q < k; q++) dup |= !strcmp(out[q], g.gl_pathv[j]);
            if (!dup && is_dir(g.gl_pathv[j])) snprintf(out[k++], PATHN, "%s", g.gl_pathv[j]);
        }
        globfree(&g);
    }
    return k;
}

static void loc_file(const mgr_t *m, char *b, size_t n) {
    snprintf(b, n, "%s/CTRL Manager Data/locations.txt", m->own_vst2[0] ? m->own_vst2 : m->work);
}

static void loc_load(mgr_t *m) {
    char p[PATHN * 2];
    loc_file(m, p, sizeof p);
    char *t = slurp(p, 16384, NULL);
    for (int i = 0; i < NLOC; i++) m->loc[i][0] = 0;
    if (!t) return;
    for (char *l = strtok(t, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char *eq = strchr(l, '=');
        if (!eq) continue;
        *eq = 0;
        for (int i = 0; i < NLOC; i++)
            if (!strcmp(l, LOC_KEY[i]) && eq[1] == '/') snprintf(m->loc[i], PATHN, "%s", eq + 1);
    }
    free(t);
}

static int loc_save(const mgr_t *m) {
    char p[PATHN * 2], b[PATHN * 4];
    size_t o = 0;
    for (int i = 0; i < NLOC; i++)
        if (m->loc[i][0]) o += (size_t)snprintf(b + o, sizeof b - o, "%s=%s\n", LOC_KEY[i], m->loc[i]);
    loc_file(m, p, sizeof p);
    if (!o) return unlink(p) == 0 || errno == ENOENT ? 0 : -1;
    FILE *f = fopen(p, "wb");
    if (!f) return -1;
    int ok = fwrite(b, 1, o, f) == o;
    return fclose(f) == 0 && ok ? 0 : -1;
}

/* the default MPC Documents: on the first drive that has one ("" none) */
static void default_docs(const mgr_t *m, char *out, size_t n) {
    char roots[16][PATHN], d[PATHN * 2];
    int nr = drive_roots(m, roots, 16);
    out[0] = 0;
    for (int i = 0; i < nr; i++) {
        snprintf(d, sizeof d, "%s/MPC Documents", roots[i]);
        if (is_dir(d)) { snprintf(out, n, "%s", d); return; }
    }
}

/* MPC Documents for PREVIEWS or PRESETS: the chosen drive's (made if missing when make), else the default */
static void loc_docs(const mgr_t *m, int which, char *out, size_t n, int make) {
    if (m->loc[which][0] && is_dir(m->loc[which])) {
        snprintf(out, n, "%s/MPC Documents", m->loc[which]);
        if (make && !is_dir(out)) mkdir_p(out);
        if (!make || is_dir(out)) return;
    }
    default_docs(m, out, n);
}

/* the folder previews' WAVs are read from ("" no MPC Documents anywhere) */
static void loc_previews(const mgr_t *m, char *out, size_t n, int make) {
    char d[PATHN];
    loc_docs(m, LOC_PV, d, sizeof d, make);
    if (d[0]) snprintf(out, n, "%s/CTRL Previews", d);
    else out[0] = 0;
}

/* the VST2 Plugins folder a new install goes into: the chosen drive's (made if missing when make), else CTRL Manager's own */
static void loc_vst2(const mgr_t *m, char *out, size_t n, int make) {
    if (m->loc[LOC_PL][0] && is_dir(m->loc[LOC_PL])) {
        snprintf(out, n, "%s/VST2 Plugins", m->loc[LOC_PL]);
        if (make && !is_dir(out)) mkdir(out, 0755);
        if (!make || is_dir(out)) return;
    }
    snprintf(out, n, "%s", m->own_vst2);
}

/* a drive's name in the picker: the internal drive (/storage) is "Internal", any other its folder's name */
static void drive_label(const char *root, char *b, size_t n) {
    const char *s = strrchr(root, '/');
    if (!strcmp(root, "/storage")) snprintf(b, n, "Internal");
    else snprintf(b, n, "%s", s && s[1] ? s + 1 : root);
}

/* the picker (presets.inc.c PK_LOC): Default, then each drive found when it opened */
static int loc_pick_count(const mgr_t *m) { return 1 + m->nloc_drv; }
static void loc_pick_label(const mgr_t *m, int i, char *b, size_t n) {
    if (i == 0) snprintf(b, n, "Default");
    else drive_label(m->loc_drv[i - 1], b, n);
}
static int loc_pick_selected(const mgr_t *m, int i) {
    return i == 0 ? !m->loc[m->loc_which][0] : !strcmp(m->loc[m->loc_which], m->loc_drv[i - 1]);
}
static void loc_pick_choose(mgr_t *m, int i) {
    if (i == 0) m->loc[m->loc_which][0] = 0;
    else memcpy(m->loc[m->loc_which], m->loc_drv[i - 1], PATHN);   /* (both PATHN, nul-terminated) */
    if (loc_save(m)) say_locked(m, K_ERR, "The location couldn't be saved (CTRL Manager Data).");
    trace("location %s = %s", LOC_KEY[m->loc_which], m->loc[m->loc_which][0] ? m->loc[m->loc_which] : "default");
}
static void loc_pick_open(mgr_t *m, int which) {
    m->loc_which = which;
    m->nloc_drv = drive_roots(m, m->loc_drv, LOC_DRIVES);
}

/* the ABOUT page's text for one location: the folder used, and "(default)" when nothing is chosen or the drive is gone */
static void loc_text(const mgr_t *m, int which, char *b, size_t n) {
    char p[PATHN];
    if (which == LOC_PL) loc_vst2(m, p, sizeof p, 0);
    else if (which == LOC_PV) loc_previews(m, p, sizeof p, 0);
    else loc_docs(m, which, p, sizeof p, 0);
    int chosen = m->loc[which][0] && is_dir(m->loc[which]);
    if (!p[0]) snprintf(b, n, "Not found (no %s on any drive)", which == LOC_PL ? "VST2 Plugins" : "MPC Documents");
    else snprintf(b, n, "%s%s", p, chosen ? "" : m->loc[which][0] ? " (default: drive missing)" : " (default)");
}


/* ---- (1.2.7) the Default Plugin Skin (the ABOUT page): one skin for every CTRL plugin, kept in CTRL Manager Data/skin.txt ---- */
#define DSKIN_N 5   /* (1.4.2, the user: + OGRE; 1.6.3: + BRICK, 2026-12-11) */
static const char *const DSKIN_NAME[DSKIN_N] = {"asheville", "beta", "manager", "ogre", "brick"};    /* = the plugins' Plugin Skins/<name>/ folders */
static const char *const DSKIN_LABEL[DSKIN_N] = {"ASHEVILLE", "BETA", "MANAGER", "OGRE", "BRICK"};

static void dskin_file(const mgr_t *m, char *b, size_t n) {
    snprintf(b, n, "%s/CTRL Manager Data/skin.txt", m->own_vst2[0] ? m->own_vst2 : m->work);
}

static void dskin_load(mgr_t *m) {
    char p[PATHN * 2];
    dskin_file(m, p, sizeof p);
    char *t = slurp(p, 64, NULL);
    m->dskin[0] = 0;
    if (!t) return;
    t[strcspn(t, "\r\n \t")] = 0;
    for (int i = 0; i < DSKIN_N; i++) if (!strcmp(t, DSKIN_NAME[i])) snprintf(m->dskin, sizeof m->dskin, "%s", t);
    free(t);
}

static void dskin_choose(mgr_t *m, int i) {   /* mu held */
    if (i < 0 || i >= DSKIN_N) return;
    snprintf(m->dskin, sizeof m->dskin, "%s", DSKIN_NAME[i]);
    char p[PATHN * 2];
    dskin_file(m, p, sizeof p);
    FILE *f = fopen(p, "w");
    if (f) { fprintf(f, "%s\n", m->dskin); fclose(f); }
    snprintf(m->dskin_msg, sizeof m->dskin_msg, "Setting %s on your CTRL plugins\xe2\x80\xa6", DSKIN_LABEL[i]);
    m->dskin_pending = 1;           /* (the worker does it, now or after the job it is on) */
    if (!m->busy && !m->job) start_job(m, J_SKIN);
    trace("default plugin skin: %s", m->dskin);
}
