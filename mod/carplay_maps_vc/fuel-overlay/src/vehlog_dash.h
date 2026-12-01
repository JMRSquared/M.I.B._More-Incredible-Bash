/*
 * vehlog_dash.h - the instrument menu drawn on the cockpit by vehlog-dash.
 *
 * One instrument per page, as large as the visible part of the cockpit
 * allows. The steering-wheel roller moves between pages: VEHLOG.jar
 * (ScrollPeek) writes "<events> <position>" to /tmp/clustermap_peek and the
 * page is the position modulo the number of pages. cluster_screen.sh starts
 * this program on the first roller step and stops it 5 s after the last.
 *
 * The pages come from /mnt/persist/instruments.conf (copied from the SD card
 * by the installer), one per line:
 *
 *     label | telemetry key | decimals | unit
 *
 * The value is the raw integer VEHLOG writes for that key in
 * /tmp/vehlog_telemetry, divided by 10^decimals; nothing is converted or
 * estimated. A key the car has not sent, or data older than 10 s, is "-".
 * "reverse=1" on a line of its own turns the roller direction round.
 *
 * License: GPL-3.0-or-later.
 */
#ifndef VEHLOG_DASH_H
#define VEHLOG_DASH_H

#include <ctype.h>
#include "cluster_view.h"

#ifndef FUEL_OVERLAY_NO_GL
#include <GLES2/gl2.h>
#endif

#ifndef VDASH_TELEMETRY_PATH
#define VDASH_TELEMETRY_PATH "/tmp/vehlog_telemetry"
#endif
#ifndef VDASH_PAGES_PATH
#define VDASH_PAGES_PATH "/mnt/persist/instruments.conf"
#endif
#ifndef VDASH_PEEK_PATH
#define VDASH_PEEK_PATH "/tmp/clustermap_peek"
#endif

enum { VDASH_MAX_PAGES = 24, VDASH_MAX_KEYS = 40, VDASH_LABEL = 20, VDASH_KEY = 24, VDASH_UNIT = 8 };

struct VdashPage {
    char label[VDASH_LABEL];
    char key[VDASH_KEY];
    int decimals;
    char unit[VDASH_UNIT];
};

struct VdashState {
    int page_count;
    int reverse;
    VdashPage pages[VDASH_MAX_PAGES];
    int key_count;
    char keys[VDASH_MAX_KEYS][VDASH_KEY];
    int known[VDASH_MAX_KEYS];
    int value[VDASH_MAX_KEYS];
    long counter;
    long peek_pos;
    uint64_t last_read_us;
    uint64_t last_change_us;
#ifndef FUEL_OVERLAY_NO_GL
    int gl_ready;
    GLuint prog;
    GLuint tex;
    GLint loc_pos;
    GLint loc_uv;
    GLint loc_tex;
#endif
};

static VdashState g_vdash __attribute__((unused));

/* Used when instruments.conf is missing or has no valid line. */
static const char* const kVdashDefaultPages =
    "BATTERY | batt_v10 | 1 | V\n";

static inline void vdash_trim(char* s) {
    char* p = s;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
}

static inline void vdash_copy(char* dst, size_t n, const char* src, size_t len) {
    if (len >= n) len = n - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
    vdash_trim(dst);
}

/* Parses one instruments.conf line into s; returns 1 when it added a page. */
static inline int vdash_parse_page_line(VdashState* s, const char* line) {
    char buf[160];
    vdash_copy(buf, sizeof(buf), line, strlen(line));
    if (buf[0] == '\0' || buf[0] == '#') return 0;
    if (strncmp(buf, "reverse=", 8) == 0) { s->reverse = buf[8] == '1'; return 0; }
    if (s->page_count >= VDASH_MAX_PAGES) return 0;
    const char* f[4] = { buf, NULL, NULL, NULL };
    size_t fl[4] = { 0, 0, 0, 0 };
    int nf = 1;
    for (char* p = buf; *p; p++) {
        if (*p == '|' && nf < 4) { f[nf++] = p + 1; }
    }
    if (nf < 2) return 0;
    for (int i = 0; i < nf; i++) {
        const char* end = strchr(f[i], '|');
        fl[i] = end ? (size_t)(end - f[i]) : strlen(f[i]);
    }
    VdashPage* pg = &s->pages[s->page_count];
    memset(pg, 0, sizeof(*pg));
    vdash_copy(pg->label, sizeof(pg->label), f[0], fl[0]);
    vdash_copy(pg->key, sizeof(pg->key), f[1], fl[1]);
    if (nf > 2) {
        char d[8];
        vdash_copy(d, sizeof(d), f[2], fl[2]);
        pg->decimals = cluster_clamp(atoi(d), 0, 3);
    }
    if (nf > 3) vdash_copy(pg->unit, sizeof(pg->unit), f[3], fl[3]);
    if (pg->label[0] == '\0' || pg->key[0] == '\0' || strchr(pg->key, ' ')) return 0;
    s->page_count++;
    return 1;
}

static inline void vdash_load_pages_text(VdashState* s, const char* text) {
    const char* p = text;
    while (*p) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[160];
        vdash_copy(line, sizeof(line), p, len);
        vdash_parse_page_line(s, line);
        p += len;
        if (*p == '\n') p++;
    }
}

static inline void vdash_load_pages(VdashState* s, const char* path) {
    s->page_count = 0;
    s->reverse = 0;
    FILE* f = fopen(path, "r");
    if (f) {
        char line[160];
        while (fgets(line, sizeof(line), f)) vdash_parse_page_line(s, line);
        fclose(f);
    }
    if (s->page_count == 0) vdash_load_pages_text(s, kVdashDefaultPages);
}

static inline void vdash_init(VdashState* s) {
    memset(s, 0, sizeof(*s));
    s->counter = -1;
}

static inline int vdash_key_index(const VdashState* s, const char* key) {
    for (int i = 0; i < s->key_count; i++) {
        if (strcmp(s->keys[i], key) == 0) return i;
    }
    return -1;
}

/* Parses one telemetry line ("key=value ... ctr=N"); returns 1 when it carried a ctr. */
static inline int vdash_parse_line(const char* line, VdashState* s, long* out_ctr) {
    if (!line || !strchr(line, '\n')) return 0;
    char keys[VDASH_MAX_KEYS][VDASH_KEY];
    int known[VDASH_MAX_KEYS];
    int value[VDASH_MAX_KEYS];
    int n = 0;
    long ctr = -1;
    const char* p = line;
    while (*p && *p != '\n') {
        while (*p == ' ') p++;
        const char* eq = strchr(p, '=');
        const char* sp = strpbrk(p, " \n");
        if (!eq || (sp && eq > sp)) break;
        size_t kl = (size_t)(eq - p);
        const char* v = eq + 1;
        int is_na = strncmp(v, "na", 2) == 0;
        if (kl == 3 && strncmp(p, "ctr", 3) == 0) {
            if (!is_na) ctr = strtol(v, NULL, 10);
        } else if (kl > 0 && kl < VDASH_KEY && n < VDASH_MAX_KEYS) {
            memcpy(keys[n], p, kl);
            keys[n][kl] = '\0';
            known[n] = !is_na;
            value[n] = is_na ? 0 : (int)strtol(v, NULL, 10);
            n++;
        }
        p = sp ? sp : p + strlen(p);
    }
    if (ctr < 0) return 0;
    memcpy(s->keys, keys, sizeof(keys[0]) * (size_t)n);
    memcpy(s->known, known, sizeof(int) * (size_t)n);
    memcpy(s->value, value, sizeof(int) * (size_t)n);
    s->key_count = n;
    *out_ctr = ctr;
    return 1;
}

/* Reads the telemetry file at most every 300 ms; stale data becomes unknown. */
static inline void vdash_poll(VdashState* s, uint64_t now_us) {
    if (s->last_read_us != 0 && now_us - s->last_read_us < 300000ULL) return;
    s->last_read_us = now_us;
    FILE* f = fopen(VDASH_TELEMETRY_PATH, "r");
    if (f) {
        char buf[1024];
        long ctr = -1;
        if (fgets(buf, sizeof(buf), f) && vdash_parse_line(buf, s, &ctr) && ctr != s->counter) {
            s->counter = ctr;
            s->last_change_us = now_us;
        }
        fclose(f);
    }
    if (s->counter < 0 || now_us - s->last_change_us > 10000000ULL) {
        for (int i = 0; i < s->key_count; i++) s->known[i] = 0;
    }
}

/* The roller position from VEHLOG ("<events> <position>"); keeps the last one on a bad read. */
static inline void vdash_poll_peek(VdashState* s, const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return;
    char buf[64];
    long events = 0, pos = 0;
    if (fgets(buf, sizeof(buf), f) && sscanf(buf, "%ld %ld", &events, &pos) == 2) s->peek_pos = pos;
    fclose(f);
}

static inline int vdash_page_index(const VdashState* s) {
    if (s->page_count <= 0) return 0;
    long p = s->reverse ? -s->peek_pos : s->peek_pos;
    long m = p % s->page_count;
    if (m < 0) m += s->page_count;
    return (int)m;
}

/* The value of page i as text, "-" when unknown. Returns 1 when known. */
static inline int vdash_format_page(const VdashState* s, int i, char* out, size_t n) {
    const VdashPage* pg = &s->pages[i];
    int k = vdash_key_index(s, pg->key);
    if (k < 0 || !s->known[k]) { snprintf(out, n, "-"); return 0; }
    int v = s->value[k];
    if (pg->decimals <= 0) { snprintf(out, n, "%d", v); return 1; }
    int div = pg->decimals == 1 ? 10 : (pg->decimals == 2 ? 100 : 1000);
    int a = v < 0 ? -v : v;
    snprintf(out, n, "%s%d.%0*d", v < 0 ? "-" : "", a / div, pg->decimals, a % div);
    return 1;
}

/* 5x7 font: digits, A-Z and a few symbols. */
static inline const uint8_t* vdash_glyph(char ch) {
    static const uint8_t G_0[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
    static const uint8_t G_1[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t G_2[7] = {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F};
    static const uint8_t G_3[7] = {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E};
    static const uint8_t G_4[7] = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
    static const uint8_t G_5[7] = {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
    static const uint8_t G_6[7] = {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
    static const uint8_t G_7[7] = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
    static const uint8_t G_8[7] = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
    static const uint8_t G_9[7] = {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
    static const uint8_t G_A[7] = {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t G_B[7] = {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E};
    static const uint8_t G_C[7] = {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E};
    static const uint8_t G_D[7] = {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C};
    static const uint8_t G_E[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F};
    static const uint8_t G_F[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
    static const uint8_t G_I[7] = {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t G_K[7] = {0x11,0x12,0x14,0x18,0x14,0x12,0x11};
    static const uint8_t G_L[7] = {0x10,0x10,0x10,0x10,0x10,0x10,0x1F};
    static const uint8_t G_M[7] = {0x11,0x1B,0x15,0x15,0x11,0x11,0x11};
    static const uint8_t G_N[7] = {0x11,0x19,0x15,0x13,0x11,0x11,0x11};
    static const uint8_t G_O[7] = {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t G_P[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const uint8_t G_R[7] = {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11};
    static const uint8_t G_S[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const uint8_t G_T[7] = {0x1F,0x04,0x04,0x04,0x04,0x04,0x04};
    static const uint8_t G_U[7] = {0x11,0x11,0x11,0x11,0x11,0x11,0x0E};
    static const uint8_t G_V[7] = {0x11,0x11,0x11,0x11,0x11,0x0A,0x04};
    static const uint8_t G_W[7] = {0x11,0x11,0x11,0x15,0x15,0x1B,0x11};
    static const uint8_t G_G[7] = {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F};
    static const uint8_t G_H[7] = {0x11,0x11,0x11,0x1F,0x11,0x11,0x11};
    static const uint8_t G_J[7] = {0x07,0x02,0x02,0x02,0x02,0x12,0x0C};
    static const uint8_t G_Q[7] = {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D};
    static const uint8_t G_X[7] = {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11};
    static const uint8_t G_Y[7] = {0x11,0x11,0x0A,0x04,0x04,0x04,0x04};
    static const uint8_t G_Z[7] = {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F};
    static const uint8_t G_COL[7]  = {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00};
    static const uint8_t G_PLUS[7] = {0x00,0x04,0x04,0x1F,0x04,0x04,0x00};
    static const uint8_t G_COM[7]  = {0x00,0x00,0x00,0x00,0x0C,0x04,0x08};
    static const uint8_t G_PCT[7]  = {0x18,0x19,0x02,0x04,0x08,0x13,0x03};
    static const uint8_t G_DOT[7]  = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const uint8_t G_SL[7]   = {0x01,0x02,0x02,0x04,0x08,0x08,0x10};
    static const uint8_t G_DASH[7] = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const uint8_t G_DEG[7]  = {0x0C,0x12,0x12,0x0C,0x00,0x00,0x00};
    static const uint8_t G_SP[7]   = {0,0,0,0,0,0,0};
    ch = (char)toupper((unsigned char)ch);
    switch (ch) {
        case '0': return G_0; case '1': return G_1; case '2': return G_2;
        case '3': return G_3; case '4': return G_4; case '5': return G_5;
        case '6': return G_6; case '7': return G_7; case '8': return G_8;
        case '9': return G_9; case 'A': return G_A; case 'B': return G_B;
        case 'C': return G_C; case 'D': return G_D; case 'E': return G_E;
        case 'F': return G_F; case 'I': return G_I; case 'K': return G_K;
        case 'L': return G_L; case 'M': return G_M; case 'N': return G_N;
        case 'O': return G_O; case 'P': return G_P; case 'R': return G_R;
        case 'S': return G_S; case 'T': return G_T; case 'U': return G_U;
        case 'V': return G_V; case 'W': return G_W; case '%': return G_PCT;
        case '.': return G_DOT; case '/': return G_SL; case '-': return G_DASH;
        case 'G': return G_G; case 'H': return G_H; case 'J': return G_J;
        case 'Q': return G_Q; case 'X': return G_X; case 'Y': return G_Y;
        case 'Z': return G_Z; case ':': return G_COL; case '+': return G_PLUS;
        case ',': return G_COM; case '*': return G_DEG;
        default:  return G_SP;
    }
}

static inline int vdash_text_w(const char* str, int scale) {
    int n = (int)strlen(str);
    return n > 0 ? n * 6 * scale - scale : 0;
}

/*
 * Page layout inside a visible area of w x h: the label at the top, the
 * value (and unit) as large as fits in the middle, one dot per page at the
 * bottom. All y positions are from the top of the area.
 */
struct VdashLayout {
    int label_scale, label_y;
    int value_scale, value_y, value_x;
    int unit_scale, unit_x, unit_y;
    int dot_size, dot_gap, dots_x, dots_y;
};

static inline VdashLayout vdash_layout_page(int w, int h, const char* label, const char* value, const char* unit,
                                            int pages) {
    VdashLayout L;
    memset(&L, 0, sizeof(L));
    int margin = 12;
    L.label_scale = cluster_clamp(h / 70, 2, 4);
    while (L.label_scale > 1 && vdash_text_w(label, L.label_scale) > w - 2 * margin) L.label_scale--;
    L.label_y = margin;
    L.dot_size = cluster_clamp(h / 45, 4, 8);
    L.dot_gap = L.dot_size * 2;
    int dots_w = pages > 1 ? pages * L.dot_size + (pages - 1) * L.dot_gap : 0;
    L.dots_x = (w - dots_w) / 2;
    L.dots_y = h - margin - L.dot_size;
    int top = L.label_y + 7 * L.label_scale + margin;
    int bottom = (pages > 1 ? L.dots_y : h) - margin;
    int avail_h = bottom - top;
    int unit_len = (int)strlen(unit);
    int best = 1;
    for (int s = 1; s <= 24; s++) {
        int us = s / 2 > 1 ? s / 2 : 1;
        int vw = vdash_text_w(value, s) + (unit_len ? 2 * s + vdash_text_w(unit, us) : 0);
        if (vw <= w - 2 * margin && 7 * s <= avail_h) best = s;
    }
    L.value_scale = best;
    L.unit_scale = best / 2 > 1 ? best / 2 : 1;
    int vw = vdash_text_w(value, best);
    int total = vw + (unit_len ? 2 * best + vdash_text_w(unit, L.unit_scale) : 0);
    L.value_x = (w - total) / 2;
    L.value_y = top + (avail_h - 7 * best) / 2;
    L.unit_x = L.value_x + vw + 2 * best;
    L.unit_y = L.value_y + 7 * best - 7 * L.unit_scale;
    return L;
}

static inline void vdash_draw_str(uint8_t* rgba, int bw, int bh, int x0, int y0, int scale,
                                  const char* str, uint8_t r, uint8_t g, uint8_t b) {
    int cx = x0;
    for (const char* p = str; *p && cx + 5 * scale <= bw; p++) {
        const uint8_t* gl = vdash_glyph(*p);
        for (int y = 0; y < 7; y++) {
            for (int x = 0; x < 5; x++) {
                if (!(gl[y] & (1 << (4 - x)))) continue;
                for (int dy = 0; dy < scale; dy++) {
                    int py = y0 + y * scale + dy;
                    if (py < 0 || py >= bh) continue;
                    for (int dx = 0; dx < scale; dx++) {
                        int px = cx + x * scale + dx;
                        if (px < 0 || px >= bw) continue;
                        uint8_t* d = rgba + (py * bw + px) * 4;
                        d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
                    }
                }
            }
        }
        cx += 6 * scale;
    }
}

static inline void vdash_fill(uint8_t* rgba, int bw, int bh, int x0, int y0, int w, int h,
                              uint8_t r, uint8_t g, uint8_t b) {
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= bh) continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= bw) continue;
            uint8_t* d = rgba + (y * bw + x) * 4;
            d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
        }
    }
}

/* Renders the current page into rgba (bw x bh, black). */
static inline void vdash_render(const VdashState* s, uint8_t* rgba, int bw, int bh) {
    memset(rgba, 0, (size_t)bw * (size_t)bh * 4);
    for (int i = 0; i < bw * bh; i++) rgba[i * 4 + 3] = 255;
    if (s->page_count <= 0) return;
    int idx = vdash_page_index(s);
    const VdashPage* pg = &s->pages[idx];
    char val[24];
    int known = vdash_format_page(s, idx, val, sizeof(val));
    const char* unit = known ? pg->unit : "";
    VdashLayout L = vdash_layout_page(bw, bh, pg->label, val, unit, s->page_count);
    vdash_draw_str(rgba, bw, bh, (bw - vdash_text_w(pg->label, L.label_scale)) / 2, L.label_y, L.label_scale,
                   pg->label, 125, 135, 150);
    uint8_t c = known ? 255 : 110;
    vdash_draw_str(rgba, bw, bh, L.value_x, L.value_y, L.value_scale, val, c, c, c);
    if (unit[0]) vdash_draw_str(rgba, bw, bh, L.unit_x, L.unit_y, L.unit_scale, unit, 160, 170, 185);
    if (s->page_count > 1) {
        for (int i = 0; i < s->page_count; i++) {
            uint8_t d = i == idx ? 255 : 70;
            vdash_fill(rgba, bw, bh, L.dots_x + i * (L.dot_size + L.dot_gap), L.dots_y, L.dot_size, L.dot_size, d, d, d);
        }
    }
}

#ifndef FUEL_OVERLAY_NO_GL
static inline void vdash_init_gl(VdashState* s) {
    if (s->gl_ready) return;
    static const char* vs_src =
        "attribute vec2 aPos;\n"
        "attribute vec2 aUv;\n"
        "varying vec2 vUv;\n"
        "void main(){ vUv = aUv; gl_Position = vec4(aPos, 0.0, 1.0); }\n";
    static const char* fs_src =
        "precision mediump float;\n"
        "varying vec2 vUv;\n"
        "uniform sampler2D uTex;\n"
        "void main(){ gl_FragColor = texture2D(uTex, vUv); }\n";
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vs_src, NULL);
    glCompileShader(vs);
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fs_src, NULL);
    glCompileShader(fs);
    s->prog = glCreateProgram();
    glAttachShader(s->prog, vs);
    glAttachShader(s->prog, fs);
    glLinkProgram(s->prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    s->loc_pos = glGetAttribLocation(s->prog, "aPos");
    s->loc_uv = glGetAttribLocation(s->prog, "aUv");
    s->loc_tex = glGetUniformLocation(s->prog, "uTex");
    glGenTextures(1, &s->tex);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, s->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    s->gl_ready = 1;
}

static inline void vdash_blit(int win_w, int win_h, int bx, int by, int bw, int bh, const uint8_t* rgba) {
    float x0 = 2.0f * bx / (float)win_w - 1.0f;
    float x1 = 2.0f * (bx + bw) / (float)win_w - 1.0f;
    float y0 = 1.0f - 2.0f * (by + bh) / (float)win_h;
    float y1 = 1.0f - 2.0f * by / (float)win_h;
    GLfloat verts[8] = { x0, y0, x1, y0, x0, y1, x1, y1 };
    GLfloat uvs[8] = { 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, g_vdash.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glUseProgram(g_vdash.prog);
    glUniform1i(g_vdash.loc_tex, 3);
    glEnableVertexAttribArray(g_vdash.loc_pos);
    glVertexAttribPointer(g_vdash.loc_pos, 2, GL_FLOAT, GL_FALSE, 0, verts);
    glEnableVertexAttribArray(g_vdash.loc_uv);
    glVertexAttribPointer(g_vdash.loc_uv, 2, GL_FLOAT, GL_FALSE, 0, uvs);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(g_vdash.loc_pos);
    glDisableVertexAttribArray(g_vdash.loc_uv);
}

/*
 * Called every 100 ms. Draws a frame when the page, the data or the view
 * changed, and at least every 500 ms; returns 1 when it drew (swap needed).
 */
static inline int vdash_draw(int win_w, int win_h, uint64_t now_us) {
    static int loaded = 0;
    static int last_page = -1;
    static long last_ctr = -2;
    static int last_view = -1;
    static uint64_t last_draw_us = 0;
    if (win_w <= 0 || win_h <= 0) return 0;
    if (!loaded) {
        loaded = 1;
        vdash_init(&g_vdash);
        vdash_load_pages(&g_vdash, VDASH_PAGES_PATH);
        fprintf(stderr, "vehlog-dash: %d instrument pages from %s\n", g_vdash.page_count, VDASH_PAGES_PATH);
    }
    vdash_poll(&g_vdash, now_us);
    vdash_poll_peek(&g_vdash, VDASH_PEEK_PATH);
    cluster_view_poll(&g_cluster_view, now_us);
    int page = vdash_page_index(&g_vdash);
    if (page == last_page && g_vdash.counter == last_ctr && g_cluster_view.view == last_view &&
        now_us - last_draw_us < 500000ULL) {
        return 0;
    }
    last_page = page;
    last_ctr = g_vdash.counter;
    last_view = g_cluster_view.view;
    last_draw_us = now_us;
    vdash_init_gl(&g_vdash);

    glViewport(0, 0, win_w, win_h);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ClusterRect vis = cluster_visible_rect(&g_cluster_view, win_w, win_h);
    int bw = cluster_clamp(vis.right - vis.left, 1, 1440);
    int bh = cluster_clamp(vis.bottom - vis.top, 1, 480);
    static uint8_t rgba[1440 * 480 * 4];
    vdash_render(&g_vdash, rgba, bw, bh);
    vdash_blit(win_w, win_h, vis.left, vis.top, bw, bh, rgba);
    return 1;
}
#endif /* FUEL_OVERLAY_NO_GL */

#endif /* VEHLOG_DASH_H */
