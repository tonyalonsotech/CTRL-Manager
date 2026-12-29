/* The WAVETABLES page, ON THIS MPC: CTRL Giant's three user lists of ten.
 * Included by manager.c after presets.inc.c (CTRL Giant's slots: slots_t, giant_slots(), write_slot_lists()).
 *
 * Tap a table to select it, then UP, DOWN, TO USER 1/2/3 (to the end of that list) or DELETE (asks first; says which downloaded
 * presets use it). Lists stay packed: a table taken out moves the ones below it up. Nothing is written until
 * WRITE, which for the slots that changed does this: a moved table's WAV and pictures (in
 * CTRL Wavetables/Pictures/ and CTRL Giant's Plugin Skins/) go with it, an emptied slot loses its WAV and its Pictures/ copies and gets
 * CTRL Giant's EMPTY pictures back in Plugin Skins/ (those it has), then names.txt, ids.txt and a new stamp.txt and Plugin Skins/user_stamp.txt.
 * RELOAD reads the lists again (dropping changes not written). WRITE refuses if stamp.txt changed since the lists were read (a
 * preset download or another program wrote meanwhile): RELOAD first.
 *
 * Working copy: org[s] = the slot (g * 10 + k) whose files the table now in slot s has on the drive, or -1 (empty). */

#define WT_SLOTS 30

struct wt_state {
    int loaded;                 /* the lists were read (else why says why not) */
    char why[200];
    slots_t sl;                 /* as read */
    char stamp[40];             /* stamp.txt as read */
    int org[WT_SLOTS];
    char name[WT_SLOTS][40], id[WT_SLOTS][17];
    int sel, dirty, confirm;
    char status[220];
    int kind;
    char cl[3][120];            /* the DELETE dialog's lines */
};

static void wt_say_locked(mgr_t *m, int kind, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void wt_say_locked(mgr_t *m, int kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->wt->status, sizeof m->wt->status, fmt, ap);
    va_end(ap);
    m->wt->kind = kind;
    bump(m);
}

static int wt_used(const struct wt_state *w, int s) { return w->org[s] >= 0; }
static int wt_count(const struct wt_state *w, int g) { int n = 0; for (int k = 0; k < 10; k++) n += wt_used(w, g * 10 + k); return n; }

static void wt_copy(struct wt_state *w, int to, int from) {
    w->org[to] = w->org[from];
    memcpy(w->name[to], w->name[from], sizeof w->name[to]);
    memcpy(w->id[to], w->id[from], sizeof w->id[to]);
}
static void wt_clear(struct wt_state *w, int s) { w->org[s] = -1; w->name[s][0] = w->id[s][0] = 0; }

/* take slot s out of its list: the ones below move up */
static void wt_take(struct wt_state *w, int s) {
    int g = s / 10;
    for (int k = s % 10; k < 9; k++) wt_copy(w, g * 10 + k, g * 10 + k + 1);
    wt_clear(w, g * 10 + 9);
}

/* ---- reading (the worker) ---- */

static void wt_load(mgr_t *m) {
    slots_t *sl = calloc(1, sizeof *sl);
    if (!sl) return;
    const char *why = giant_slots(m, sl);
    char stamp[40] = "", p[PATHN * 3];
    if (!why) {
        snprintf(p, sizeof p, "%s/stamp.txt", sl->user);
        char *t = slurp(p, 64, NULL);
        if (t) { snprintf(stamp, sizeof stamp, "%.*s", (int)strcspn(t, "\r\n"), t); free(t); }
    }
    pthread_mutex_lock(&m->mu);
    struct wt_state *w = m->wt;
    w->loaded = !why;
    snprintf(w->why, sizeof w->why, "%s", why ? why : "");
    if (!why) {
        w->sl = *sl;
        snprintf(w->stamp, sizeof w->stamp, "%s", stamp);
        for (int s = 0; s < WT_SLOTS; s++) {
            int g = s / 10, k = s % 10;
            w->org[s] = slot_used(sl, g, k) ? s : -1;
            snprintf(w->name[s], sizeof w->name[s], "%s", sl->name[g][k][0] ? sl->name[g][k] : sl->id[g][k][0] ? "(no name)" : "");
            snprintf(w->id[s], sizeof w->id[s], "%s", sl->id[g][k]);
        }
    }
    w->sel = -1, w->dirty = !why && sl->fixed, w->confirm = 0;
    if (!why && sl->fixed)
        wt_say_locked(m, K_ERR, "An earlier WRITE stopped part way. The lists are put right here%s%s%s: check them, then tap WRITE.",
                      sl->lost[0] ? "; " : "", sl->lost, sl->lost[0] ? "'s WAV is gone" : "");
    else if (why) wt_say_locked(m, K_ERR, "%s.", why);
    else {
        int n = 0;
        for (int s = 0; s < WT_SLOTS; s++) n += wt_used(w, s);
#ifdef CTRLM_TILE
        wt_say_locked(m, K_OK, "%d table%s in CTRL Giant's user lists. Drag one to move it.", n, n == 1 ? "" : "s");
#else
        wt_say_locked(m, K_OK, "%d table%s in CTRL Giant's user lists. Tap one to move or delete it.", n, n == 1 ? "" : "s");
#endif
    }
    pthread_mutex_unlock(&m->mu);
    free(sl);
}

/* the lists again, unless changes wait to be written (the worker: after a refresh or a preset download) */
static void wt_reread(mgr_t *m) {
    pthread_mutex_lock(&m->mu);
    int dirty = !m->wt || m->wt->dirty;
    pthread_mutex_unlock(&m->mu);
    if (!dirty) wt_load(m);
}

/* ---- writing (the worker) ---- */

static const char *const WT_PIC[3] = {"user_wt_U%d-%02d.png", "user_name_U%d-%02d_off.png", "user_name_U%d-%02d_on.png"};
/* the files of slot s (pre "" or ".mv-"): its WAV, its three pictures in Pictures/ and in Plugin Skins/ */
static void wt_files(const slots_t *sl, int s, const char *pre, char out[7][PATHN * 3]) {
    char base[64];
    snprintf(out[0], PATHN * 3, "%s/%sU%d-%02d.wav", sl->user, pre, s / 10 + 1, s % 10 + 1);
    for (int i = 0; i < 3; i++) {
        snprintf(base, sizeof base, WT_PIC[i], s / 10 + 1, s % 10 + 1);
        snprintf(out[1 + i], PATHN * 3, "%s/Pictures/%s%s", sl->user, pre, base);
        snprintf(out[4 + i], PATHN * 3, "%s/Plugin Skins/%s%s", sl->giant, pre, base);
    }
}

/* Every rename made, so that a write that cannot be finished is taken back whole: the files and the lists always match. */
typedef struct { int n; struct { char from[PATHN * 3], to[PATHN * 3]; } r[WT_SLOTS * 7 * 2]; } wt_undo_t;

static int wt_mv(wt_undo_t *u, const char *from, const char *to) {   /* 0 moved, or no such file */
    if (rename(from, to)) return errno != ENOENT;
    snprintf(u->r[u->n].from, sizeof u->r[0].from, "%s", from);
    snprintf(u->r[u->n++].to, sizeof u->r[0].to, "%s", to);
    return 0;
}
static void wt_take_back(wt_undo_t *u) { while (u->n) { u->n--; rename(u->r[u->n].to, u->r[u->n].from); } }

/* The files to their new slots; a deleted table's are kept under ".rm-" names until the lists are written (wt_drop_files()). The pictures
 * go with their WAV; those of an emptied slot in Plugin Skins/ are write_slot_lists()'s. */
static const char *wt_write_files(const slots_t *sl, const int *org, wt_undo_t *u) {
    static const char *const NO = "a table couldn't be moved (is the drive full?). Nothing was changed";
    char a[7][PATHN * 3], b[7][PATHN * 3];
    int to[WT_SLOTS];
    for (int o = 0; o < WT_SLOTS; o++) to[o] = -1;
    for (int s = 0; s < WT_SLOTS; s++) if (org[s] >= 0) to[org[s]] = s;
    for (int o = 0; o < WT_SLOTS; o++) {   /* 1: every table that moves or goes, out of the way */
        if (!slot_used(sl, o / 10, o % 10) || to[o] == o) continue;
        wt_files(sl, o, "", a);
        wt_files(sl, o, to[o] < 0 ? ".rm-" : ".mv-", b);
        for (int i = 0; i < (to[o] < 0 ? 4 : 7); i++) if (wt_mv(u, a[i], b[i])) return NO;
    }
    for (int s = 0; s < WT_SLOTS; s++) {   /* 2: to their new slots */
        if (org[s] < 0 || org[s] == s) continue;
        wt_files(sl, org[s], ".mv-", a);
        wt_files(sl, s, "", b);
        for (int i = 0; i < 7; i++) if (wt_mv(u, a[i], b[i])) return NO;
    }
    return NULL;
}
static void wt_drop_files(const slots_t *sl) {
    char a[7][PATHN * 3];
    for (int s = 0; s < WT_SLOTS; s++) { wt_files(sl, s, ".rm-", a); for (int i = 0; i < 4; i++) unlink(a[i]); }
}

static void wt_write(mgr_t *m) {
    slots_t *sl = calloc(1, sizeof *sl), *was = calloc(1, sizeof *was);
    wt_undo_t *undo = calloc(1, sizeof *undo);
    if (!sl || !was || !undo) { free(sl); free(was); free(undo); return; }
    int org[WT_SLOTS];
    char stamp[40], p[PATHN * 3];
    pthread_mutex_lock(&m->mu);
    struct wt_state *w = m->wt;
    *sl = w->sl;
    *was = w->sl;
    memcpy(org, w->org, sizeof org);
    snprintf(stamp, sizeof stamp, "%s", w->stamp);
    for (int s = 0; s < WT_SLOTS; s++) {   /* the lists as they will be */
        snprintf(sl->name[s / 10][s % 10], 40, "%s", org[s] >= 0 && strcmp(w->name[s], "(no name)") ? w->name[s] : "");
        snprintf(sl->id[s / 10][s % 10], 17, "%s", org[s] >= 0 ? w->id[s] : "");
    }
    wt_say_locked(m, K_OK, "Writing the tables\xe2\x80\xa6");
    pthread_mutex_unlock(&m->mu);
    const char *why = NULL;
    snprintf(p, sizeof p, "%s/stamp.txt", sl->user);
    char *now = slurp(p, 64, NULL), cur[40] = "";
    if (now) { snprintf(cur, sizeof cur, "%.*s", (int)strcspn(now, "\r\n"), now); free(now); }
    if (strcmp(cur, stamp)) why = "the tables on the MPC changed since they were read (a download, or Wavetable Manager): tap RELOAD";
    if (!why) why = wt_write_files(was, org, undo);
    if (!why) {
        why = write_slot_lists(sl);
        if (!why) wt_drop_files(was);
    }
    if (why) {   /* the files back where they were, and the lists that say so */
        int back = undo->n;
        wt_take_back(undo);
        if (back) write_slot_lists(was);
    }
    free(undo);
    logf_(m, "wavetables written: %s", why ? why : "OK");
    if (why) {
        pthread_mutex_lock(&m->mu);
        wt_say_locked(m, K_ERR, "Not written: %s.", why);
        pthread_mutex_unlock(&m->mu);
        free(sl), free(was);
        return;
    }
    free(sl), free(was);
    wt_load(m);
    pthread_mutex_lock(&m->mu);
    wt_say_locked(m, K_OK, "Written. If CTRL Giant is open, save and reload your project to see the new lists.");
    pthread_mutex_unlock(&m->mu);
}

/* ---- the screen (mu held) ---- */

/* the downloaded presets that use the table in slot s (the catalog's tables, downloads.txt) */
static int wt_users(const mgr_t *m, int s, char *b, size_t n) {
    const struct ps_state *ps = m->ps;
    int c = 0;
    b[0] = 0;
    for (int i = 0; ps && i < ps->npre; i++) {
        const preset_t *p = &ps->pre[i];
        if (!ps_is_done(ps, p->id)) continue;
        for (int t = 0; t < p->ntab; t++)
            if (!strcmp(p->tab[t].id, m->wt->id[s])) {
                if (c < 3) snprintf(b + strlen(b), n - strlen(b), "%s%s", c ? ", " : "", p->name);
                c++;
                break;
            }
    }
    if (c > 3) snprintf(b + strlen(b), n - strlen(b), " and %d more", c - 3);
    return c;
}

static int wt_idle(const mgr_t *m) { return m->wt->loaded && !m->busy && !m->job && !m->wt->confirm; }

static int wt_set(mgr_t *m, const char *key) {
    struct wt_state *w = m->wt;
    if (strncmp(key, "wt_", 3) && !(key[0] == 'w' && isdigit((unsigned char)key[1]))) return 0;
    if (!strcmp(key, "wt_reload")) { if (!m->busy && !m->job && !w->confirm) start_job(m, J_WTLOAD); return 1; }
    if (!strcmp(key, "wt_c_cancel")) { w->confirm = 0; bump(m); return 1; }
    if (!strcmp(key, "wt_c_ok")) {
        if (w->confirm && w->sel >= 0) {
            wt_say_locked(m, K_OK, "%s deleted (not written yet: tap WRITE).", w->name[w->sel]);
            wt_take(w, w->sel);
            w->sel = -1, w->dirty = 1;
        }
        w->confirm = 0;
        bump(m);
        return 1;
    }
    if (!wt_idle(m)) return 1;
    if (!strcmp(key, "wt_write")) { if (w->dirty) start_job(m, J_WTWRITE); return 1; }
    if (key[0] == 'w' && isdigit((unsigned char)key[1])) {   /* w<g><kk>_act: a row */
        int g = key[1] - '1', k = atoi(key + 2) - 1, s = g * 10 + k;
        if (g < 0 || g > 2 || k < 0 || k > 9 || strcmp(key + 4, "_act")) return 1;
        w->sel = wt_used(w, s) && w->sel != s ? s : -1;
        bump(m);
        return 1;
    }
    int s = w->sel;
    if (s < 0) return 1;
    int g = s / 10, k = s % 10;
    if ((!strcmp(key, "wt_up") && k > 0) || (!strcmp(key, "wt_down") && k < 9 && wt_used(w, s + 1))) {
        int t = !strcmp(key, "wt_up") ? s - 1 : s + 1;
        int o = w->org[s];
        char nm[40], id[17];
        memcpy(nm, w->name[s], sizeof nm);
        memcpy(id, w->id[s], sizeof id);
        wt_copy(w, s, t);
        w->org[t] = o;
        memcpy(w->name[t], nm, sizeof nm);
        memcpy(w->id[t], id, sizeof id);
        w->sel = t, w->dirty = 1;
    } else if (!strncmp(key, "wt_to", 5) && key[5] >= '1' && key[5] <= '3') {
        int to = key[5] - '1', n = wt_count(w, to);
        if (to == g) return 1;
        if (n >= 10) { wt_say_locked(m, K_ERR, "USER %d is full: delete or move a table out of it first.", to + 1); return 1; }
        int d = to * 10 + n;
        wt_copy(w, d, s);
        wt_take(w, s);
        w->sel = d, w->dirty = 1;
        wt_say_locked(m, K_OK, "%s moved to USER %d (not written yet: tap WRITE).", w->name[d], to + 1);
    } else if (!strcmp(key, "wt_del")) {
        char users[200];
        int c = wt_users(m, s, users, sizeof users);
        snprintf(w->cl[0], sizeof w->cl[0], "Delete %s from USER %d?", w->name[s], g + 1);
        if (c) {
            snprintf(w->cl[1], sizeof w->cl[1], "Used by your downloaded preset%s %s.", c == 1 ? "" : "s", users);
            snprintf(w->cl[2], sizeof w->cl[2], "Download the preset again to get the table back.");
        } else {
            snprintf(w->cl[1], sizeof w->cl[1], "No downloaded preset uses it.");
            snprintf(w->cl[2], sizeof w->cl[2], " ");
        }
        w->confirm = 1;
    }
    bump(m);
    return 1;
}

static int wt_get(const mgr_t *m, const char *key, char *b, int n) {
    const struct wt_state *w = m->wt;
    int over = w->confirm;
    int idle = w->loaded && !m->busy && !m->job;
    if (key[0] == 'w' && isdigit((unsigned char)key[1]) && key[4] == '_') {
        int s = (key[1] - '1') * 10 + atoi(key + 2) - 1;
        if (s < 0 || s >= WT_SLOTS) return 0;
        const char *f = key + 5;
        if (!strcmp(f, "st")) snprintf(b, n, "%d", !w->loaded ? 0 : !wt_used(w, s) ? 1 : w->sel == s ? 3 : 2);
        else if (!strcmp(f, "act")) snprintf(b, n, "0");
        else if (!strcmp(f, "txt")) {
            if (!w->loaded || over) snprintf(b, n, " ");
            else if (wt_used(w, s)) snprintf(b, n, "%02d   %s", s % 10 + 1, w->name[s]);
            else snprintf(b, n, "%02d   \xe2\x80\x94", s % 10 + 1);
        } else return 0;
        return 1;
    }
    if (strncmp(key, "wt_", 3)) return 0;
    const char *k = key + 3;
    int s = w->sel, g = s / 10;
    if (!strcmp(k, "status")) snprintf(b, n, "%s", over || w->kind == K_ERR ? " " : w->status);
    else if (!strcmp(k, "status_err")) snprintf(b, n, "%s", over || w->kind != K_ERR ? " " : w->status);
    else if (!strcmp(k, "kind")) snprintf(b, n, "%d", w->kind == K_ERR);
    else if (!strcmp(k, "head1") || !strcmp(k, "head2") || !strcmp(k, "head3")) {
        int gg = k[4] - '1';
        if (!w->loaded || over) snprintf(b, n, " ");
        else snprintf(b, n, "USER %d   \xc2\xb7   %d of 10", gg + 1, wt_count(w, gg));
    } else if (!strcmp(k, "sel_txt")) snprintf(b, n, "%s", over || s < 0 ? "Select a table" : w->name[s]);
    else if (!strcmp(k, "can_up")) snprintf(b, n, "%d", 1 + (idle && s >= 0 && s % 10 > 0));
    else if (!strcmp(k, "can_dn")) snprintf(b, n, "%d", 1 + (idle && s >= 0 && s % 10 < 9 && wt_used(w, s + 1)));
    else if (!strcmp(k, "can_1") || !strcmp(k, "can_2") || !strcmp(k, "can_3")) {
        int to = k[4] - '1';
        snprintf(b, n, "%d", 1 + (idle && s >= 0 && g != to && wt_count(w, to) < 10));
    } else if (!strcmp(k, "can_del")) snprintf(b, n, "%d", 1 + (idle && s >= 0));
    else if (!strcmp(k, "can_write")) snprintf(b, n, "%d", 1 + (idle && w->dirty));
    else if (!strcmp(k, "confirm")) snprintf(b, n, "%d", w->confirm);
    else if (!strcmp(k, "c1") || !strcmp(k, "c2") || !strcmp(k, "c3")) snprintf(b, n, "%s", w->confirm ? w->cl[k[1] - '1'] : " ");
    else if (!strcmp(k, "reload") || !strcmp(k, "write") || !strcmp(k, "up") || !strcmp(k, "down") || !strcmp(k, "to1") ||
             !strcmp(k, "to2") || !strcmp(k, "to3") || !strcmp(k, "del") || !strcmp(k, "c_ok") || !strcmp(k, "c_cancel"))
        snprintf(b, n, "0");
    else return 0;
    return 1;
}

static void wt_create(mgr_t *m) {
    struct wt_state *w = calloc(1, sizeof *w);
    m->wt = w;
    if (!w) return;
    w->sel = -1;
    for (int s = 0; s < WT_SLOTS; s++) w->org[s] = -1;
    snprintf(w->status, sizeof w->status, "Reading CTRL Giant's user lists\xe2\x80\xa6");
}
