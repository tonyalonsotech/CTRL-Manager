/* The ACCOUNT page. Included by manager.c.
 *
 * Signing in: pair_start gives a short code and a pool index (qr); the page shows the code and the matching QR picture
 * (art/qr/qNN.png), and a thread polls pair_poll every `interval` seconds until the phone approves
 * (or denies, or the code expires). Then "Signed in as <artist>. Is this you?": YES keeps the token (CTRL Manager Data/account.txt),
 * NO signs that device out on the website. Signed in: me (uploads left today) and mine (the artist's presets, live or queued).
 * A 401 "signed_out" from any call (the device was removed on the website) signs out quietly. Uploading comes in the next build. */

#define ACC_ROWS 6   /* MY PRESETS rows (tools/gen_params.py ACC_ROWS) */

enum { AC_OUT, AC_PAIRING, AC_CONFIRM, AC_IN };   /* acc_state options */

struct acc_state {
    int state;
    char token[80], artist[64], device[48];
    char pair_id[80], code[8];
    int qr, interval;
    long long expires_ms;
    char status[200];
    int kind;
    int left, limit, have_me;
    struct { char name[72], plugin[48], status[80]; } mine[ACC_ROWS];
    int nmine, more;
    pthread_t th;
    int th_on, cancel;
};

static void acc_say_locked(mgr_t *m, int kind, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m->acc->status, sizeof m->acc->status, fmt, ap);
    va_end(ap);
    m->acc->kind = kind;
    bump(m);
}

/* ---- calls to the website's API: JSON in, JSON out, the HTTP status kept (errors carry the website's message) ---- */

static void json_esc(const char *s, char *out, size_t n) {
    size_t o = 0;
    for (; *s && o + 7 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, n - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o] = 0;
}

/* POST body (JSON) or GET (body NULL), with the token if given. 0 = an answer came (any status, in *code); -1 = no connection */
static int api_call(const mgr_t *m, const char *action, const char *body, const char *token, sink_t *out, long *code) {
    char url[PATHN * 2];
    snprintf(url, sizeof url, "%splugins/presets/api/mpc.php?action=%s", m->site, action);
    *code = 0;
    if (!curl_load()) return -1;
    CURL *c = cu.init();
    if (!c) return -1;
    void *hdr = NULL;
    char ua[64], auth[128];
    snprintf(ua, sizeof ua, "CTRL Manager/%s (MPC; Gen%d)", CTRLM_VERSION_TEXT, m->gen);
    if (token && token[0]) { snprintf(auth, sizeof auth, "Authorization: Bearer %s", token); hdr = cu.slist_append(hdr, auth); }
    if (body) hdr = cu.slist_append(hdr, "Content-Type: application/json");
    cu.setopt(c, CU_URL, url);
    cu.setopt(c, CU_FOLLOWLOCATION, 1L);
    cu.setopt(c, CU_USERAGENT, ua);
    if (is_file("/etc/ssl/certs/ca-certificates.crt")) cu.setopt(c, CU_CAINFO, "/etc/ssl/certs/ca-certificates.crt");
    cu.setopt(c, CU_CONNECTTIMEOUT, 15L);
    cu.setopt(c, CU_TIMEOUT, 20L);
    if (hdr) cu.setopt(c, CU_HTTPHEADER, hdr);
    if (body) { cu.setopt(c, CU_POSTFIELDS, body); cu.setopt(c, CU_POSTFIELDSIZE, (long)strlen(body)); }
    cu.setopt(c, CU_WRITEFUNCTION, on_data);
    cu.setopt(c, CU_WRITEDATA, out);
    int rc = cu.perform(c);
    if (!rc) cu.getinfo(c, CU_INFO_RESPONSE_CODE, code);
    else logf_(m, "api %s: %s", action, cu.strerror(rc));
    cu.cleanup(c);
    if (hdr) cu.slist_free_all(hdr);
    return rc ? -1 : 0;
}

typedef struct { int ok; char error[160], code[24], status[16], token[80], artist[64], device[48], pair_id[80], pcode[8];
                 int qr, interval, expires, today, limit; } reply_t;

static const char *reply_member(void *ud, const char *key, const char *v) {
    reply_t *r = ud;
    if (!strcmp(key, "ok")) { r->ok = j_bool(v); return NULL; }
    if (!strcmp(key, "error")) return j_str(v, r->error, sizeof r->error);
    if (!strcmp(key, "code") && *j_ws(v) == '"') {   /* an error's code ("signed_out") or pair_start's sign-in code */
        char t[32];
        const char *e = j_str(v, t, sizeof t);
        snprintf(r->code, sizeof r->code, "%s", t);
        snprintf(r->pcode, sizeof r->pcode, "%s", t);
        return e;
    }
    if (!strcmp(key, "status")) return j_str(v, r->status, sizeof r->status);
    if (!strcmp(key, "token")) return j_str(v, r->token, sizeof r->token);
    if (!strcmp(key, "artist")) return j_str(v, r->artist, sizeof r->artist);
    if (!strcmp(key, "deviceId")) return j_str(v, r->device, sizeof r->device);
    if (!strcmp(key, "pairId")) return j_str(v, r->pair_id, sizeof r->pair_id);
    if (!strcmp(key, "qr")) { r->qr = (int)j_num(v); return NULL; }
    if (!strcmp(key, "interval")) { r->interval = (int)j_num(v); return NULL; }
    if (!strcmp(key, "expiresIn")) { r->expires = (int)j_num(v); return NULL; }
    if (!strcmp(key, "uploadsToday")) { r->today = (int)j_num(v); return NULL; }
    if (!strcmp(key, "uploadLimit")) { r->limit = (int)j_num(v); return NULL; }
    return NULL;
}

static int parse_reply(const char *text, reply_t *r) {
    memset(r, 0, sizeof *r);
    r->qr = -1;
    return text && j_object(text, reply_member, r) != NULL;
}

/* ---- the account file ---- */

static void acc_path(const mgr_t *m, char *out, size_t n) { ps_data_path(m, "account.txt", out, n); }

static void acc_save(const mgr_t *m, const struct acc_state *a) {
    char p[PATHN * 2], d[PATHN * 2], b[256];
    acc_path(m, p, sizeof p);
    dirname_of(p, d, sizeof d);
    mkdir_p(d);
    int n = snprintf(b, sizeof b, "%s\n%s\n%s\n", a->token, a->artist, a->device);
    write_atomic(p, b, (size_t)n);
    chmod(p, 0600);
}

static void acc_forget(const mgr_t *m) {
    char p[PATHN * 2];
    acc_path(m, p, sizeof p);
    unlink(p);
}

static void acc_load(mgr_t *m) {
    char p[PATHN * 2];
    acc_path(m, p, sizeof p);
    char *b = slurp(p, 4096, NULL);
    if (!b) return;
    char *t = strtok(b, "\n"), *ar = strtok(NULL, "\n"), *dv = strtok(NULL, "\n");
    if (t && strlen(t) == 64) {
        snprintf(m->acc->token, sizeof m->acc->token, "%s", t);
        snprintf(m->acc->artist, sizeof m->acc->artist, "%s", ar ? ar : "");
        snprintf(m->acc->device, sizeof m->acc->device, "%s", dv ? dv : "");
        m->acc->state = AC_IN;
    }
    free(b);
}

/* the device model for the website's device list: one of its MPC_MODELS, else "Other" */
static void mpc_model(char *out, size_t n) {
    static const char *MODELS[] = {"MPC Live III", "MPC One G2", "MPC Key G2", "Force G2", "MPC XL", "MPC Live II", "MPC One+",
                                   "MPC X SE", "MPC Key 37", "MPC Key 61", "MPC One", "MPC Live", "MPC X", "Force"};
    char *b = slurp("/proc/device-tree/model", 256, NULL);
    snprintf(out, n, "Other");
    for (size_t i = 0; b && i < sizeof MODELS / sizeof MODELS[0]; i++)
        if (strcasestr(b, MODELS[i])) { snprintf(out, n, "%s", MODELS[i]); break; }
    free(b);
}

/* ---- signing in: a thread of its own (it waits for the phone) ---- */

static void *acc_pair_thread(void *ud) {
    mgr_t *m = ud;
    struct acc_state *a = m->acc;
    char model[32], dir[PATHN * 2], body[PATHN * 3];
    mpc_model(model, sizeof model);
    json_esc(m->own_vst2, dir, sizeof dir);
    snprintf(body, sizeof body, "{\"model\": \"%s\", \"gen\": %d, \"pluginDir\": \"%s\", \"manager\": \"%s\"}", model, m->gen, dir,
             CTRLM_VERSION_TEXT);
    sink_t s = {0};
    long code;
    reply_t r;
    int rc = api_call(m, "pair_start", body, NULL, &s, &code);
    int ok = rc == 0 && parse_reply(s.buf, &r) && r.ok && r.pair_id[0] && r.pcode[0];
    free(s.buf);
    pthread_mutex_lock(&m->mu);
    if (!ok || a->cancel) {
        a->state = AC_OUT;
        if (!a->cancel) acc_say_locked(m, K_ERR, "%s", rc ? "No internet connection. Try again in a moment." : r.error[0] ? r.error : "Signing in didn't start. Try again.");
        a->th_on = 0;
        pthread_mutex_unlock(&m->mu);
        return NULL;
    }
    snprintf(a->pair_id, sizeof a->pair_id, "%s", r.pair_id);
    snprintf(a->code, sizeof a->code, "%s", r.pcode);
    a->qr = r.qr;
    a->interval = r.interval > 0 ? r.interval : 5;
    a->expires_ms = now_ms() + (r.expires > 0 ? r.expires : 600) * 1000LL;
    a->state = AC_PAIRING;
    acc_say_locked(m, K_OK, " ");
    pthread_mutex_unlock(&m->mu);
    trace("sign-in started: code %s, qr %d", r.pcode, r.qr);

    char pid[80], pbody[200];
    snprintf(pid, sizeof pid, "%s", r.pair_id);
    snprintf(pbody, sizeof pbody, "{\"pairId\": \"%s\"}", pid);
    int wait = a->interval * 10;   /* in tenths of a second */
    for (;;) {
        for (int t = 0; t < wait && !a->cancel && !m->quit; t++) usleep(100000);
        if (a->cancel || m->quit) break;
        wait = a->interval * 10;
        if (now_ms() > a->expires_ms) {
            pthread_mutex_lock(&m->mu);
            a->state = AC_OUT;
            acc_say_locked(m, K_ERR, "The code expired. Tap SIGN IN to get a new one.");
            pthread_mutex_unlock(&m->mu);
            break;
        }
        sink_t ps = {0};
        rc = api_call(m, "pair_poll", pbody, NULL, &ps, &code);
        int parsed = rc == 0 && parse_reply(ps.buf, &r);
        free(ps.buf);
        if (rc || !parsed) continue;   /* no connection for a moment: keep trying until the code expires */
        if (code == 429) { wait = a->interval * 20; continue; }
        if (!strcmp(r.status, "pending")) continue;
        pthread_mutex_lock(&m->mu);
        if (!strcmp(r.status, "approved") && r.token[0]) {
            snprintf(a->token, sizeof a->token, "%s", r.token);
            snprintf(a->artist, sizeof a->artist, "%s", r.artist);
            snprintf(a->device, sizeof a->device, "%s", r.device);
            a->state = AC_CONFIRM;   /* "Is this you?": the code pool is public */
            acc_say_locked(m, K_OK, " ");
        } else {
            a->state = AC_OUT;
            acc_say_locked(m, K_ERR, "%s", !strcmp(r.status, "denied") ? "Signing in was cancelled on the phone."
                                       : "The code expired. Tap SIGN IN to get a new one.");
        }
        pthread_mutex_unlock(&m->mu);
        trace("sign-in: %s", r.status);
        break;
    }
    pthread_mutex_lock(&m->mu);
    if (a->cancel && a->state == AC_PAIRING) { a->state = AC_OUT; acc_say_locked(m, K_OK, " "); }
    a->th_on = 0;
    bump(m);
    pthread_mutex_unlock(&m->mu);
    return NULL;
}

/* ---- signed in: the worker's job (J_ACCOUNT): me and mine, or signing out ---- */

typedef struct { struct acc_state *a; int n, total; } mine_ud_t;
typedef struct { char name[72], plugin[48], status[16], reason[48]; } mine_t;

static const char *mine_member(void *ud, const char *key, const char *v) {
    mine_t *x = ud;
    if (!strcmp(key, "name")) return j_str(v, x->name, sizeof x->name);
    if (!strcmp(key, "plugin")) return j_str(v, x->plugin, sizeof x->plugin);
    if (!strcmp(key, "status")) return j_str(v, x->status, sizeof x->status);
    if (!strcmp(key, "queueReason") && *j_ws(v) == '"') return j_str(v, x->reason, sizeof x->reason);
    return NULL;
}
static const char *mine_elem(void *ud, const char *v) {
    mine_ud_t *u = ud;
    mine_t x;
    memset(&x, 0, sizeof x);
    const char *e = j_object(v, mine_member, &x);
    if (e && u->n < ACC_ROWS) {
        snprintf(u->a->mine[u->n].name, sizeof u->a->mine[u->n].name, "%s", x.name);
        snprintf(u->a->mine[u->n].plugin, sizeof u->a->mine[u->n].plugin, "%s", x.plugin);
        if (!strcmp(x.status, "live")) snprintf(u->a->mine[u->n].status, sizeof u->a->mine[u->n].status, "Live");
        else snprintf(u->a->mine[u->n].status, sizeof u->a->mine[u->n].status, "Queued for review%s%s",
                      strstr(x.reason, "first_upload") ? " (first upload)" : strstr(x.reason, "no_preview") ? " (no preview)" : "", "");
        u->n++;
    }
    if (e) u->total++;
    return e;
}
static const char *mine_top(void *ud, const char *key, const char *v) {
    if (!strcmp(key, "presets")) return j_array(v, mine_elem, ud);
    return NULL;
}

/* 1 if the website said this MPC is signed out (or banned): handled here */
static int acc_gone(mgr_t *m, long code, const reply_t *r) {
    if (code == 401 && !strcmp(r->code, "signed_out")) {
        acc_forget(m);
        pthread_mutex_lock(&m->mu);
        m->acc->state = AC_OUT, m->acc->token[0] = 0, m->acc->have_me = 0, m->acc->nmine = 0;
        acc_say_locked(m, K_OK, "This MPC was signed out on the website.");
        pthread_mutex_unlock(&m->mu);
        return 1;
    }
    if (code == 403 && !strcmp(r->code, "banned")) {
        pthread_mutex_lock(&m->mu);
        acc_say_locked(m, K_ERR, "%s", r->error[0] ? r->error : "This account can't upload presets.");
        pthread_mutex_unlock(&m->mu);
        return 1;
    }
    return 0;
}

static int acc_signout_req;   /* set with mu held before J_ACCOUNT: sign out instead of reading */

static int up_shown(const mgr_t *m);   /* an upload page is open (upload.inc.c) */
static void acc_job(mgr_t *m) {
    struct acc_state *a = m->acc;
    char token[80];
    pthread_mutex_lock(&m->mu);
    snprintf(token, sizeof token, "%s", a->token);
    int out = acc_signout_req;
    acc_signout_req = 0;
    pthread_mutex_unlock(&m->mu);
    if (!token[0]) return;
    sink_t s = {0};
    long code;
    reply_t r;
    if (out) {   /* the website forgets this device; the MPC forgets the token whatever the answer */
        api_call(m, "signout", "{}", token, &s, &code);
        free(s.buf);
        acc_forget(m);
        pthread_mutex_lock(&m->mu);
        a->state = AC_OUT, a->token[0] = 0, a->have_me = 0, a->nmine = 0;
        acc_say_locked(m, K_OK, "Signed out.");
        pthread_mutex_unlock(&m->mu);
        return;
    }
    int rc = api_call(m, "me", NULL, token, &s, &code);
    int parsed = rc == 0 && parse_reply(s.buf, &r);
    free(s.buf);
    if (rc || !parsed) {
        pthread_mutex_lock(&m->mu);
        acc_say_locked(m, K_ERR, "No internet connection: your account couldn't be read. Tap REFRESH to try again.");
        pthread_mutex_unlock(&m->mu);
        return;
    }
    if (acc_gone(m, code, &r)) return;
    if (!r.ok) {
        pthread_mutex_lock(&m->mu);
        acc_say_locked(m, K_ERR, "%s", r.error[0] ? r.error : "Your account couldn't be read.");
        pthread_mutex_unlock(&m->mu);
        return;
    }
    pthread_mutex_lock(&m->mu);
    if (r.artist[0]) snprintf(a->artist, sizeof a->artist, "%s", r.artist);
    a->limit = r.limit > 0 ? r.limit : 10;
    a->left = a->limit - r.today < 0 ? 0 : a->limit - r.today;
    a->have_me = 1;
    bump(m);
    pthread_mutex_unlock(&m->mu);
    sink_t s2 = {0};
    rc = api_call(m, "mine", NULL, token, &s2, &code);
    mine_ud_t u = {a, 0, 0};
    if (rc == 0 && code == 200 && s2.buf) {
        pthread_mutex_lock(&m->mu);
        j_object(s2.buf, mine_top, &u);
        a->nmine = u.n, a->more = u.total - u.n;
        acc_say_locked(m, K_OK, "%s", u.total || up_shown(m) ? " " : "You haven't uploaded any presets yet.");
        pthread_mutex_unlock(&m->mu);
    } else if (rc == 0 && s2.buf && parse_reply(s2.buf, &r) && acc_gone(m, code, &r)) {
    } else {
        pthread_mutex_lock(&m->mu);
        acc_say_locked(m, K_ERR, "Your presets couldn't be read. Tap REFRESH to try again.");
        pthread_mutex_unlock(&m->mu);
    }
    free(s2.buf);
    pthread_mutex_lock(&m->mu);
    acc_save(m, a);   /* (the artist name may have changed on the website) */
    pthread_mutex_unlock(&m->mu);
}

/* ---- the screen ---- */

static void acc_start_pairing(mgr_t *m) {   /* mu held */
    struct acc_state *a = m->acc;
    if (a->th_on) return;
    a->cancel = 0, a->code[0] = 0, a->qr = -1;
    acc_say_locked(m, K_OK, "Starting\xe2\x80\xa6");
    a->th_on = pthread_create(&a->th, NULL, acc_pair_thread, m) == 0;
    if (a->th_on) pthread_detach(a->th);
}

static int acc_set(mgr_t *m, const char *key) {   /* mu held */
    struct acc_state *a = m->acc;
    if (strncmp(key, "acc_", 4)) return 0;
    if (!strcmp(key, "acc_signin") && a->state == AC_OUT) acc_start_pairing(m);
    else if (!strcmp(key, "acc_cancel") && a->state == AC_PAIRING) { a->cancel = 1; a->state = AC_OUT; acc_say_locked(m, K_OK, " "); }
    else if (!strcmp(key, "acc_yes") && a->state == AC_CONFIRM) {
        a->state = AC_IN;
        acc_save(m, a);
        acc_say_locked(m, K_OK, " ");
        start_job(m, J_ACCOUNT);
    } else if (!strcmp(key, "acc_no") && a->state == AC_CONFIRM) {
        acc_signout_req = 1;   /* the website signs that device out, and the token is dropped */
        a->state = AC_OUT;
        acc_say_locked(m, K_OK, "Not you: signed out.");
        if (m->busy || m->job) { acc_signout_req = 0; a->token[0] = 0; }
        else start_job(m, J_ACCOUNT);
    } else if (!strcmp(key, "acc_signout") && a->state == AC_IN && !m->busy && !m->job) {
        acc_signout_req = 1;
        start_job(m, J_ACCOUNT);
    } else if (!strcmp(key, "acc_refresh") && a->state == AC_IN && !m->busy && !m->job) start_job(m, J_ACCOUNT);
    return 1;
}

static void site_host(const mgr_t *m, char *out, size_t n) {   /* "tonyalonso.tech", or the address site.txt gives */
    const char *h = strstr(m->site, "://");
    snprintf(out, n, "%s", h ? h + 3 : m->site);
    size_t l = strlen(out);
    if (l && out[l - 1] == '/') out[l - 1] = 0;
}

static int acc_get(mgr_t *m, const char *key, char *b, int n) {   /* mu held */
    struct acc_state *a = m->acc;
    char host[PATHN];
    if (strncmp(key, "acc_", 4) && strcmp(key, "qr") && !(key[0] == 'm' && isdigit((unsigned char)key[1]) && key[2] == '_')) return 0;
    if (!strcmp(key, "acc_state")) snprintf(b, n, "%d", acc_view(m));   /* (4-7: the upload pages) */
    else if (!strcmp(key, "acc_kind")) snprintf(b, n, "%d", a->kind == K_ERR);
    else if (!strcmp(key, "acc_status")) snprintf(b, n, "%s", a->kind == K_OK ? a->status : " ");
    else if (!strcmp(key, "acc_status_err")) snprintf(b, n, "%s", a->kind == K_ERR ? a->status : " ");
    else if (!strcmp(key, "qr")) {   /* the QR picture: only for the live site (the pictures hold its address) */
        int live = !strcmp(m->site, SITE_URL);
        snprintf(b, n, "%d", a->state == AC_PAIRING && live && a->qr >= 0 && a->qr < 100 ? a->qr + 1 : 0);
    } else if (!strcmp(key, "acc_code")) {
        if (a->state == AC_PAIRING && strlen(a->code) == 6) snprintf(b, n, "%.3s-%.3s", a->code, a->code + 3);
        else snprintf(b, n, " ");
    } else if (!strcmp(key, "acc_link")) {
        site_host(m, host, sizeof host);
        if (a->state == AC_PAIRING && !strcmp(m->site, SITE_URL))
            snprintf(b, n, "Scan the QR code with your phone, or open %s/link and enter:", host);
        else if (a->state == AC_PAIRING) snprintf(b, n, "On your phone, open %s/link and enter this code:", host);
        else snprintf(b, n, " ");
    } else if (!strcmp(key, "acc_wait")) {
        if (a->state != AC_PAIRING) snprintf(b, n, " ");
        else {
            long long left = (a->expires_ms - now_ms()) / 60000;
            snprintf(b, n, "Waiting for your phone\xe2\x80\xa6  The code works for %lld more minute%s.", left + 1, left ? "s" : "");
        }
    } else if (!strcmp(key, "acc_who")) {
        if (a->state == AC_CONFIRM) snprintf(b, n, "Signed in as %s. Is this you?", a->artist);
        else if (a->state == AC_IN) snprintf(b, n, "Signed in as %s", a->artist);
        else snprintf(b, n, " ");
    } else if (!strcmp(key, "acc_left")) {
        if (a->state == AC_IN && a->have_me) snprintf(b, n, "%d of %d uploads left today", a->left, a->limit);
        else snprintf(b, n, " ");
    } else if (!strcmp(key, "acc_intro")) snprintf(b, n, "%s", a->state == AC_OUT ? "Sign in with your phone to upload presets from this MPC." : " ");
    else if (!strcmp(key, "acc_head")) snprintf(b, n, "%s", a->state == AC_IN && a->nmine ? "MY PRESETS" : " ");
    else if (!strcmp(key, "acc_more")) {
        if (a->state == AC_IN && a->more > 0) snprintf(b, n, "and %d more on the website", a->more);
        else snprintf(b, n, " ");
    } else if (key[0] == 'm' && isdigit((unsigned char)key[1]) && key[2] == '_') {
        int r = key[1] - '1', shown = acc_view(m) == AC_IN && r >= 0 && r < a->nmine;   /* (not on the upload pages: 1.1.2) */
        const char *f = key + 3;
        if (!strcmp(f, "vis")) snprintf(b, n, "%d", shown);
        else if (!shown) snprintf(b, n, " ");
        else if (!strcmp(f, "name")) snprintf(b, n, "%s", a->mine[r].name);
        else if (!strcmp(f, "plugin")) snprintf(b, n, "%s", a->mine[r].plugin);
        else if (!strcmp(f, "status")) snprintf(b, n, "%s", a->mine[r].status);
        else return 0;
    } else if (!strcmp(key, "acc_signin") || !strcmp(key, "acc_cancel") || !strcmp(key, "acc_yes") || !strcmp(key, "acc_no") ||
               !strcmp(key, "acc_signout") || !strcmp(key, "acc_refresh"))
        snprintf(b, n, "0");
    else return 0;
    return 1;
}

static void acc_create(mgr_t *m) {
    m->acc = calloc(1, sizeof *m->acc);
    if (!m->acc) return;
    m->acc->qr = -1;
    snprintf(m->acc->status, sizeof m->acc->status, " ");
    acc_load(m);
}

/* after the worker has stopped (m->quit set): the sign-in thread sees cancel within 0.1 s, or after its request (20 s at most) */
static void acc_destroy(mgr_t *m) {
    if (!m->acc) return;
    m->acc->cancel = 1;
    while (m->acc->th_on) usleep(50000);
    free(m->acc);
}
