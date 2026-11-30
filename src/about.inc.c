/* The ABOUT page's file locations (1.1.4): the CHANGE buttons open the picker (presets.inc.c PK_LOC) on the drives found; the
 * texts show the folder used (locations.inc.c). Included by manager.c after presets.inc.c. */
/* the ABOUT page's keys; mu held. 1 = the key was one of them */
static int loc_which_of(const char *key, const char *suffix) {
    static const char *K[NLOC] = {"loc_pv", "loc_ps", "loc_pl"};
    for (int i = 0; i < NLOC; i++)
        if (!strncmp(key, K[i], 6) && !strcmp(key + 6, suffix)) return i;
    return -1;
}
static int loc_set(mgr_t *m, const char *key) {
    int w = loc_which_of(key, "_btn");
    if (w < 0) return 0;
    if (m->ps && !m->ps->pick && !m->confirm) {
        loc_pick_open(m, w);
        m->ps->pick = PK_LOC;
        m->ps->pick_page = 0;
        trace("location picker %s opened (%d drives)", LOC_KEY[w], m->nloc_drv);
        bump(m);
    }
    return 1;
}
static int loc_get(const mgr_t *m, const char *key, char *b, int n) {
    int w;
    if ((w = loc_which_of(key, "_btn")) >= 0) snprintf(b, n, "0");
    else if ((w = loc_which_of(key, "_txt")) >= 0) {
        if (m->confirm || (m->ps && m->ps->pick)) snprintf(b, n, " ");   /* (text: blanked under a pop-up) */
        else loc_text(m, w, b, (size_t)n);
    } else return 0;
    return 1;
}

/* (1.2.7) the Default Plugin Skin onto every CTRL plugin on every drive (the worker): what each plugin's own SKIN menu does
 * -- that skin's TUI.json and Q-Links files copied up into Plugin Skins/, its name in
 * ui.txt. A plugin shows it once the project is reloaded. A plugin without that skin (an older version) is left as it is. */
static void dskin_job(mgr_t *m) {
    char want[16], label[16] = "";
    pthread_mutex_lock(&m->mu);
    m->dskin_pending = 0;
    snprintf(want, sizeof want, "%s", m->dskin);
    pthread_mutex_unlock(&m->mu);
    if (!want[0]) return;
    for (int i = 0; i < DSKIN_N; i++) if (!strcmp(want, DSKIN_NAME[i])) snprintf(label, sizeof label, "%s", DSKIN_LABEL[i]);
    static const char *const FILES[] = {"TUI.json", "Q-Links.json", "Q-Links - 8by1.json"};
    char dirs[16][PATHN];
    int nd = vst2_dirs(m, dirs, 16), done = 0, lacking = 0, bad = 0;
    for (int d = 0; d < nd; d++) {
        DIR *dp = opendir(dirs[d]);
        struct dirent *e;
        while (dp && (e = readdir(dp))) {
            if (strncmp(e->d_name, "CTRL - VST - ", 13) || !strcmp(e->d_name, "CTRL - VST - CTRL Manager")) continue;
            char ps[PATHN * 2], src[PATHN * 3], dst[PATHN * 3];
            snprintf(ps, sizeof ps, "%s/%s/Plugin Skins", dirs[d], e->d_name);
            if (!is_file(ps) && !is_dir(ps)) continue;
            snprintf(src, sizeof src, "%s/%s/TUI.json", ps, want);
            if (!is_file(src)) { lacking++; continue; }
            int ok = 1;
            for (size_t f = 0; f < sizeof FILES / sizeof FILES[0]; f++) {
                snprintf(src, sizeof src, "%s/%s/%s", ps, want, FILES[f]);
                snprintf(dst, sizeof dst, "%s/%s", ps, FILES[f]);
                if (is_file(src) && copy_file(src, dst)) ok = 0;
            }
            char ui[32];
            snprintf(dst, sizeof dst, "%s/ui.txt", ps);
            snprintf(ui, sizeof ui, "%s\n", want);
            if (write_atomic(dst, ui, strlen(ui))) ok = 0;
            if (ok) done++; else bad++;
        }
        if (dp) closedir(dp);
    }
    logf_(m, "default plugin skin %s: %d set, %d without it, %d failed", want, done, lacking, bad);
    pthread_mutex_lock(&m->mu);
    if (bad) snprintf(m->dskin_msg, sizeof m->dskin_msg, "%s set on %d plugin%s; %d couldn't be changed (is the drive full?).", label, done,
                      done == 1 ? "" : "s", bad);
    else if (!done && !lacking) snprintf(m->dskin_msg, sizeof m->dskin_msg, "No CTRL plugins with skins found. Plugins installed later get %s.", label);
    else snprintf(m->dskin_msg, sizeof m->dskin_msg, "%s set on %d plugin%s%s. Save and reload your project to see it.", label, done,
                  done == 1 ? "" : "s", lacking ? " (some older ones don't have it: update them)" : "");
    bump(m);
    pthread_mutex_unlock(&m->mu);
}

static int dskin_set(mgr_t *m, const char *key) {   /* mu held */
    if (strcmp(key, "dskin_btn")) return 0;
    if (m->ps && !m->ps->pick && !m->confirm) {
        m->ps->pick = PK_SKIN;
        m->ps->pick_page = 0;
        bump(m);
    }
    return 1;
}

static int dskin_get(const mgr_t *m, const char *key, char *b, int n) {
    int over = m->confirm || (m->ps && m->ps->pick);
    if (!strcmp(key, "dskin_btn")) snprintf(b, n, "0");
    else if (!strcmp(key, "dskin_txt")) {
        const char *l = NULL;
        for (int i = 0; i < DSKIN_N; i++) if (!strcmp(m->dskin, DSKIN_NAME[i])) l = DSKIN_LABEL[i];
        snprintf(b, n, "%s", over ? " " : l ? l : "Not set (each plugin keeps its own; new installs open in MANAGER)");
    } else if (!strcmp(key, "dskin_msg")) snprintf(b, n, "%s", over || !m->dskin_msg[0] ? " " : m->dskin_msg);
    else return 0;
    return 1;
}
