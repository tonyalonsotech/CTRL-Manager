/* tilezip.inc.c: CTRL Manager's launcher tile (MPC OS 3.11: MPC's mode menu) as a zip, CTRL-Manager-Tile-<x.y.z>.zip, one for both Gens. The
 * plugin installs it from the PLUGINS page (1.7.3) and the tile updates itself with it; both check it here. Included by manager.c. */
#define TU_TOP "Launchers/CTRL Manager/"
static int tu_sha(const char *path, char hex[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    static uint8_t b[1 << 16];
    uint8_t d[32];
    sha256_t s;
    size_t k;
    sha256_init(&s);
    while ((k = fread(b, 1, sizeof b, f)) > 0) sha256_update(&s, b, k);
    int bad = ferror(f);
    fclose(f);
    sha256_final(&s, d);
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
    return bad ? -1 : 0;
}
static const char *tu_check(const mgr_t *m, const char *dir, const char *ver) {   /* tile.json (build.sh): the version, and each file's SHA-256 */
    static const char *const NEED[] = {"launch.sh", "launcher.json", "pages.bin", "tile-gen1", "tile-gen2"};
    char p[PATHN * 2], v[32], want[80], hex[65];
    int files = 0;
    snprintf(p, sizeof p, "%s/tile.json", dir);
    char *js = slurp(p, 65536, NULL);
    if (!js) return "it isn't the CTRL Manager App";
    const char *why = json_str(js, "version", v, sizeof v) && !strcmp(v, ver) ? NULL : "its version is not the one on the website";
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && !why && (e = readdir(d))) {
        struct stat st;
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "tile.json")) continue;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (lstat(p, &st) || !S_ISREG(st.st_mode) || !json_str(js, e->d_name, want, sizeof want) || tu_sha(p, hex) || strcmp(hex, want)) why = "a file in it is damaged";
        files++;
    }
    if (d) closedir(d);
    for (size_t i = 0; i < sizeof NEED / sizeof NEED[0] && !why; i++) { snprintf(p, sizeof p, "%s/%s", dir, NEED[i]); if (!is_file(p)) why = "a file is missing in it"; }
    if (!why && (!json_str(js, "files", v, sizeof v) || atoi(v) != files)) why = "a file is missing in it";
    free(js);
    if (why) return why;
    /* does its program run on this MPC? A copy, as launch.sh makes: the drive may not allow it */
    static const char *const T[] = {"/tmp", "/run", "/dev/shm"};
    char from[PATHN * 2], outp[PATHN + 32];
    snprintf(from, sizeof from, "%s/tile-gen%d", dir, m->gen);
    snprintf(outp, sizeof outp, "%s/version.txt", m->work);
    snprintf(want, sizeof want, "CTRL Manager tile %s", ver);
    int runs = 0;
    for (int i = 0; i < 3 && !runs; i++) {
        snprintf(p, sizeof p, "%s/ctrl-tile-new", T[i]);
        char *cp[] = {"cp", from, p, NULL}, *av[] = {p, "--version", NULL};
        if (run_to(m, cp, NULL) == 0 && !chmod(p, 0755) && run_to(m, av, outp) == 0) {
            char *o = slurp(outp, 4096, NULL);
            if (o) { o[strcspn(o, "\r\n")] = 0; runs = !strcmp(o, want); free(o); }
        }
        unlink(p);
    }
    return runs ? NULL : "its program doesn't run on this MPC";
}
