/* Just enough JSON for the website's replies: strings (escapes and \u decoded to UTF-8), numbers, true/false,
 * and walking objects and arrays with a callback. Every function takes a pointer into a NUL-terminated text and returns the
 * pointer just past what it read, or NULL on malformed input. */
#pragma once
#include <stdlib.h>
#include <string.h>

static const char *j_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
    return p;
}

static int j_hex4(const char *p, unsigned *v) {
    *v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return 0;
        *v = *v << 4 | (unsigned)d;
    }
    return 1;
}

/* a string at p (after white space); out gets at most n-1 bytes (the rest is skipped) */
static const char *j_str(const char *p, char *out, size_t n) {
    size_t o = 0;
    p = j_ws(p);
    if (!p || *p != '"') return NULL;
    for (p++; *p && *p != '"'; p++) {
        unsigned c = (unsigned char)*p;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u': {
                unsigned u, lo;
                if (!j_hex4(p + 1, &u)) return NULL;
                p += 4;
                if (u >= 0xd800 && u < 0xdc00 && p[1] == '\\' && p[2] == 'u' && j_hex4(p + 3, &lo) && lo >= 0xdc00 && lo < 0xe000) {
                    u = 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00);
                    p += 6;
                }
                char enc[4];
                int k = u < 0x80 ? (enc[0] = (char)u, 1)
                      : u < 0x800 ? (enc[0] = (char)(0xc0 | u >> 6), enc[1] = (char)(0x80 | (u & 0x3f)), 2)
                      : u < 0x10000 ? (enc[0] = (char)(0xe0 | u >> 12), enc[1] = (char)(0x80 | (u >> 6 & 0x3f)), enc[2] = (char)(0x80 | (u & 0x3f)), 3)
                      : (enc[0] = (char)(0xf0 | u >> 18), enc[1] = (char)(0x80 | (u >> 12 & 0x3f)), enc[2] = (char)(0x80 | (u >> 6 & 0x3f)),
                         enc[3] = (char)(0x80 | (u & 0x3f)), 4);
                for (int i = 0; i < k; i++) if (out && o + 1 < n) out[o++] = enc[i];
                continue;
            }
            case 0: return NULL;
            default: c = (unsigned char)*p;   /* \" \\ \/ */
            }
        }
        if (out && o + 1 < n) out[o++] = (char)c;
    }
    if (*p != '"') return NULL;
    if (out && n) out[o] = 0;
    return p + 1;
}

static const char *j_skip(const char *p);

static const char *j_skip_seq(const char *p, char open, char close) {
    p = j_ws(p + 1);
    if (p && *p == close) return p + 1;
    for (;;) {
        if (!p) return NULL;
        if (open == '{') {
            p = j_str(p, NULL, 0);
            p = j_ws(p);
            if (!p || *p != ':') return NULL;
            p++;
        }
        p = j_ws(j_skip(p));
        if (!p) return NULL;
        if (*p == ',') { p = j_ws(p + 1); continue; }
        return *p == close ? p + 1 : NULL;
    }
}

/* any value */
static const char *j_skip(const char *p) {
    p = j_ws(p);
    if (!p || !*p) return NULL;
    if (*p == '"') return j_str(p, NULL, 0);
    if (*p == '{') return j_skip_seq(p, '{', '}');
    if (*p == '[') return j_skip_seq(p, '[', ']');
    if (!strncmp(p, "true", 4) || !strncmp(p, "null", 4)) return p + 4;
    if (!strncmp(p, "false", 5)) return p + 5;
    const char *s = p;
    while (*p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E' || (*p >= '0' && *p <= '9')) p++;
    return p > s ? p : NULL;
}

/* each member of an object: f(ud, key, value) reads the value and returns the pointer past it, or NULL to have it skipped */
typedef const char *(*j_member_fn)(void *ud, const char *key, const char *val);
static const char *j_object(const char *p, j_member_fn f, void *ud) {
    p = j_ws(p);
    if (!p || *p != '{') return NULL;
    p = j_ws(p + 1);
    if (*p == '}') return p + 1;
    for (;;) {
        char key[64];
        p = j_str(p, key, sizeof key);
        p = j_ws(p);
        if (!p || *p != ':') return NULL;
        const char *v = j_ws(p + 1), *e = f ? f(ud, key, v) : NULL;
        p = j_ws(e ? e : j_skip(v));
        if (!p) return NULL;
        if (*p == ',') { p = j_ws(p + 1); continue; }
        return *p == '}' ? p + 1 : NULL;
    }
}

/* each element of an array: f(ud, value) as above */
typedef const char *(*j_elem_fn)(void *ud, const char *val);
static const char *j_array(const char *p, j_elem_fn f, void *ud) {
    p = j_ws(p);
    if (!p || *p != '[') return NULL;
    p = j_ws(p + 1);
    if (*p == ']') return p + 1;
    for (;;) {
        const char *e = f ? f(ud, p) : NULL;
        p = j_ws(e ? e : j_skip(p));
        if (!p) return NULL;
        if (*p == ',') { p = j_ws(p + 1); continue; }
        return *p == ']' ? p + 1 : NULL;
    }
}

static int j_bool(const char *p) { p = j_ws(p); return p && !strncmp(p, "true", 4); }
static double j_num(const char *p) { p = j_ws(p); return p ? strtod(p, NULL) : 0; }
