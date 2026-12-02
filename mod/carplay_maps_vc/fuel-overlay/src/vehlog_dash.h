/*
 * vehlog_dash.h - the instrument menu drawn on the cockpit by vehlog-dash.
 *
 * One instrument per page, as large as the visible part of the cockpit
 * allows. The steering-wheel roller moves between pages: VEHLOG.jar
 * (ScrollPeek) writes "<events> <position>" to /tmp/clustermap_peek and the
 * page is the position modulo the number of pages. cluster_screen.sh starts
 * this program on the first roller step and stops it on a short press of the
 * steering-wheel OK button. Where it draws follows the cockpit view in
 * /mnt/persist/clustermap_view (cluster_view.h), which VEHLOG.jar keeps in
 * step with the VIEW button.
 *
 * The pages come from /mnt/persist/instruments.conf (copied from the SD card
 * by the installer), one per line:
 *
 *     label | telemetry key | decimals | unit | style
 *
 * The value is the raw integer VEHLOG writes for that key in
 * /tmp/vehlog_telemetry, divided by 10^decimals; nothing is converted or
 * estimated. A key the car has not sent, or data older than 10 s, is "-".
 * "reverse=1" on a line of its own turns the roller direction round.
 *
 * The optional style draws more than the number:
 *   fuel [LOW]             level bar and, per blend, the litres of ethanol
 *                          fuel to add so the fuel in the tank becomes that
 *                          blend (settings tank_litres, ethanol_percent,
 *                          petrol_ethanol_percent, blends); amber below LOW %
 *   temp HOT [MIN MAX]     bar from MIN to MAX (40 to 130), red from HOT up
 *   battery LOW [MIN MAX]  bar from MIN to MAX (11 to 15), red below LOW
 *
 * Text is Titillium Web (vdash_font.h, made by tools/gen_vdash_font.py).
 *
 * License: GPL-3.0-or-later.
 */
#ifndef VEHLOG_DASH_H
#define VEHLOG_DASH_H

#include <ctype.h>
#include <math.h>
#include "cluster_view.h"
#include "vdash_font.h"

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

enum { VDASH_MAX_PAGES = 24, VDASH_MAX_KEYS = 40, VDASH_LABEL = 20, VDASH_KEY = 24, VDASH_UNIT = 8,
       VDASH_MAX_BLENDS = 8 };

enum { VDASH_PLAIN = 0, VDASH_FUEL, VDASH_TEMP, VDASH_BATTERY };

struct VdashPage {
    char label[VDASH_LABEL];
    char key[VDASH_KEY];
    int decimals;
    char unit[VDASH_UNIT];
    int style;
    int param_count;
    double param[3];
};

struct VdashState {
    int page_count;
    int reverse;
    VdashPage pages[VDASH_MAX_PAGES];
    /* Fuel page settings; 0 litres or 0 % ethanol means not set (amounts show "-"). */
    double tank_l;
    double pour_pct;
    double pump_pct;
    int blend_count;
    int blends[VDASH_MAX_BLENDS];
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

static inline void vdash_default_settings(VdashState* s) {
    static const int kBlends[] = { 10, 15, 20, 25, 30, 40, 85 };
    s->tank_l = 0.0;
    s->pour_pct = 0.0;
    s->pump_pct = 0.0;
    s->blend_count = (int)(sizeof(kBlends) / sizeof(kBlends[0]));
    memcpy(s->blends, kBlends, sizeof(kBlends));
}

/* "name=value" lines: the fuel page settings and reverse. */
static inline void vdash_parse_setting(VdashState* s, const char* buf) {
    const char* eq = strchr(buf, '=');
    char name[32];
    vdash_copy(name, sizeof(name), buf, (size_t)(eq - buf));
    const char* v = eq + 1;
    if (strcmp(name, "reverse") == 0) {
        s->reverse = atoi(v) == 1;
    } else if (strcmp(name, "tank_litres") == 0) {
        double d = strtod(v, NULL);
        s->tank_l = d > 0.0 && d < 1000.0 ? d : 0.0;
    } else if (strcmp(name, "ethanol_percent") == 0) {
        double d = strtod(v, NULL);
        s->pour_pct = d > 0.0 && d <= 100.0 ? d : 0.0;
    } else if (strcmp(name, "petrol_ethanol_percent") == 0) {
        double d = strtod(v, NULL);
        s->pump_pct = d >= 0.0 && d < 100.0 ? d : 0.0;
    } else if (strcmp(name, "blends") == 0) {
        int n = 0;
        char* end = NULL;
        const char* p = v;
        while (n < VDASH_MAX_BLENDS) {
            long b = strtol(p, &end, 10);
            if (end == p) break;
            if (b > 0 && b <= 100) s->blends[n++] = (int)b;
            p = end;
            while (*p == ' ' || *p == ',' || *p == '\t') p++;
        }
        if (n > 0) s->blend_count = n;
    }
}

/* The fifth field: "fuel [LOW]", "temp HOT [MIN MAX]" or "battery LOW [MIN MAX]". */
static inline void vdash_parse_style(VdashPage* pg, const char* text) {
    char word[16];
    const char* p = text;
    while (*p == ' ') p++;
    size_t n = 0;
    while (p[n] && p[n] != ' ' && n < sizeof(word) - 1) n++;
    vdash_copy(word, sizeof(word), p, n);
    for (char* c = word; *c; c++) *c = (char)tolower((unsigned char)*c);
    if (strcmp(word, "fuel") == 0) pg->style = VDASH_FUEL;
    else if (strcmp(word, "temp") == 0) pg->style = VDASH_TEMP;
    else if (strcmp(word, "battery") == 0) pg->style = VDASH_BATTERY;
    else return;
    p += n;
    char* end = NULL;
    while (pg->param_count < 3) {
        double d = strtod(p, &end);
        if (end == p) break;
        pg->param[pg->param_count++] = d;
        p = end;
    }
    /* Each style needs its limit; without it the page is drawn plain. */
    if ((pg->style == VDASH_TEMP || pg->style == VDASH_BATTERY) && pg->param_count < 1) pg->style = VDASH_PLAIN;
    if (pg->style == VDASH_TEMP && pg->param_count < 3) {
        pg->param[1] = 40.0;
        pg->param[2] = 130.0;
        pg->param_count = 3;
    }
    if (pg->style == VDASH_BATTERY && pg->param_count < 3) {
        pg->param[1] = 11.0;
        pg->param[2] = 15.0;
        pg->param_count = 3;
    }
    if ((pg->style == VDASH_TEMP || pg->style == VDASH_BATTERY) &&
        !(pg->param[1] < pg->param[0] && pg->param[0] < pg->param[2])) {
        pg->style = VDASH_PLAIN;
    }
}

/* Parses one instruments.conf line into s; returns 1 when it added a page. */
static inline int vdash_parse_page_line(VdashState* s, const char* line) {
    char buf[160];
    vdash_copy(buf, sizeof(buf), line, strlen(line));
    char* hash = strchr(buf, '#');
    if (hash) { *hash = '\0'; vdash_trim(buf); }
    if (buf[0] == '\0') return 0;
    if (!strchr(buf, '|')) {
        if (strchr(buf, '=')) vdash_parse_setting(s, buf);
        return 0;
    }
    if (s->page_count >= VDASH_MAX_PAGES) return 0;
    const char* f[5] = { buf, NULL, NULL, NULL, NULL };
    size_t fl[5] = { 0, 0, 0, 0, 0 };
    int nf = 1;
    for (char* p = buf; *p; p++) {
        if (*p == '|' && nf < 5) { f[nf++] = p + 1; }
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
    if (nf > 4) {
        char st[48];
        vdash_copy(st, sizeof(st), f[4], fl[4]);
        vdash_parse_style(pg, st);
    }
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
    vdash_default_settings(s);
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
    vdash_default_settings(s);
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

/* The value of page i in its unit (raw / 10^decimals). Returns 1 when known. */
static inline int vdash_page_value(const VdashState* s, int i, double* out) {
    const VdashPage* pg = &s->pages[i];
    int k = vdash_key_index(s, pg->key);
    if (k < 0 || !s->known[k]) return 0;
    double div = pg->decimals == 1 ? 10.0 : (pg->decimals == 2 ? 100.0 : (pg->decimals == 3 ? 1000.0 : 1.0));
    *out = s->value[k] / div;
    return 1;
}

/*
 * Adding only ethanol fuel to the fuel already in the tank so all of it
 * becomes blend target_pct. The fuel in the tank (level_pct of tank_l) counts
 * as pump petrol with pump_pct ethanol; the ethanol fuel has pour_pct.
 * Gives the litres of ethanol fuel to add. Returns 0 when that blend cannot
 * be reached (the tank would overflow, or the target is not between the two
 * fuels) or the settings are missing.
 *
 *   in tank = tank * level / 100
 *   add     = in tank * (target - pump) / (pour - target)
 */
static inline int vdash_blend_add(double tank_l, double level_pct, double target_pct, double pour_pct,
                                  double pump_pct, double* ethanol_l) {
    if (tank_l <= 0.0 || pour_pct <= 0.0 || pour_pct <= pump_pct || level_pct < 0.0) return 0;
    if (target_pct >= pour_pct) return 0;
    if (level_pct > 100.0) level_pct = 100.0;
    double in_tank = tank_l * level_pct / 100.0;
    double e = target_pct <= pump_pct ? 0.0 : in_tank * (target_pct - pump_pct) / (pour_pct - target_pct);
    if (in_tank + e > tank_l + 1e-9) return 0;
    *ethanol_l = e;
    return 1;
}

/* Litres as text with one decimal ("5.8", "28.9"). */
static inline void vdash_format_litres(double l, char* out, size_t n) {
    int t = (int)(l * 10.0 + 0.5);
    snprintf(out, n, "%d.%d", t / 10, t % 10);
}

/*
 * Drawing: anti-aliased text from vdash_font.h, blended into the RGBA
 * buffer. The look follows the cockpit's own screens: black, thin numerals,
 * grey captions, a level bar at the side; colour only says the state
 * (green fine, amber low fuel, red over a limit).
 */
struct VdashRgb { uint8_t r, g, b; };

static const VdashRgb kVdashWhite = { 232, 234, 238 };
static const VdashRgb kVdashGrey = { 132, 136, 144 };
static const VdashRgb kVdashDim = { 52, 55, 62 };
static const VdashRgb kVdashRed = { 232, 40, 48 };
static const VdashRgb kVdashAmber = { 255, 178, 40 };
static const VdashRgb kVdashGreen = { 64, 200, 120 };

static inline void vdash_px(uint8_t* rgba, int bw, int bh, int x, int y, VdashRgb c, int a) {
    if (x < 0 || y < 0 || x >= bw || y >= bh || a <= 0) return;
    uint8_t* d = rgba + (y * bw + x) * 4;
    if (a >= 255) { d[0] = c.r; d[1] = c.g; d[2] = c.b; return; }
    d[0] = (uint8_t)((d[0] * (255 - a) + c.r * a) / 255);
    d[1] = (uint8_t)((d[1] * (255 - a) + c.g * a) / 255);
    d[2] = (uint8_t)((d[2] * (255 - a) + c.b * a) / 255);
}

static inline void vdash_fill(uint8_t* rgba, int bw, int bh, int x0, int y0, int w, int h, VdashRgb c) {
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) vdash_px(rgba, bw, bh, x, y, c, 255);
}

/* Filled circle with a soft edge. */
static inline void vdash_dot(uint8_t* rgba, int bw, int bh, int cx, int cy, int r, VdashRgb c) {
    for (int y = cy - r - 1; y <= cy + r + 1; y++) {
        for (int x = cx - r - 1; x <= cx + r + 1; x++) {
            double d = sqrt((double)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
            double a = (double)r + 0.5 - d;
            vdash_px(rgba, bw, bh, x, y, c, a >= 1.0 ? 255 : (a <= 0.0 ? 0 : (int)(a * 255.0)));
        }
    }
}

static inline const VdashGlyph* vdash_find(const VdashFont* f, char ch) {
    for (int i = 0; i < f->count; i++)
        if (f->chars[i] == ch) return &f->glyphs[i];
    return &f->glyphs[0]; /* every set starts with the space */
}

/* Width in pixels of str; track is extra space after each letter but the last. */
static inline int vdash_text_w(const VdashFont* f, const char* str, int track) {
    int w16 = 0, n = 0;
    for (const char* p = str; *p; p++, n++) w16 += vdash_find(f, *p)->adv;
    return n > 0 ? (w16 + 8) / 16 + (n - 1) * track : 0;
}

/* Draws str with its capital letters' top at y; returns the width. */
static inline int vdash_text(uint8_t* rgba, int bw, int bh, const VdashFont* f, int x, int y, const char* str,
                             VdashRgb c, int track) {
    int pen16 = x * 16;
    int base = y + f->cap;
    for (const char* p = str; *p; p++) {
        const VdashGlyph* g = vdash_find(f, *p);
        int gx = (pen16 + 8) / 16 + g->x;
        const uint8_t* src = f->data + g->off;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++) vdash_px(rgba, bw, bh, gx + i, base + g->y + j, c, src[j * g->w + i]);
        pen16 += g->adv + track * 16;
    }
    return (pen16 + 8) / 16 - x - (*str ? track : 0);
}

enum { VDASH_ALIGN_LEFT = 0, VDASH_ALIGN_CENTRE, VDASH_ALIGN_RIGHT };

static inline void vdash_text_at(uint8_t* rgba, int bw, int bh, const VdashFont* f, int x, int y, const char* str,
                                 VdashRgb c, int track, int align) {
    int w = vdash_text_w(f, str, track);
    if (align == VDASH_ALIGN_CENTRE) x -= w / 2;
    if (align == VDASH_ALIGN_RIGHT) x -= w;
    vdash_text(rgba, bw, bh, f, x, y, str, c, track);
}

/*
 * Page layout in a visible area of w x h (y from the top of the area). Made
 * for the sport view (410 x 308); y positions scale with h, so the classic
 * (480 x 300) and large (733 x 308) views use the same layout, wider.
 */
struct VdashGlass {
    int bar_x, bar_y, bar_w, bar_h;   /* vertical level bar; bar_w 0 for a plain page */
    int text_x;                       /* left edge of the text */
    int label_y;
    const VdashFont* value_font;
    int value_y, value_w, unit_x, unit_y;
    const VdashFont* unit_font;
    int caption_y, names_y, values_y; /* fuel: blend table */
    const VdashFont* table_font;
    int cols, col_w;
    int note_y, range_y;              /* temperature and battery */
    int marks_x, marks_y, mark_step;  /* page marks down the right edge */
};

static inline int vdash_sy(int y, int h) { return (y * h + 154) / 308; }

static inline VdashGlass vdash_layout(int w, int h, int style, const char* value, const char* unit, int blends,
                                      int pages) {
    static const VdashFont* const kBig[4] = { &kVdashBIG96, &kVdashBIG80, &kVdashBIG64, &kVdashBIG48 };
    static const VdashFont* const kVal[3] = { &kVdashVAL26, &kVdashVAL22, &kVdashVAL18 };
    VdashGlass L;
    memset(&L, 0, sizeof(L));
    L.marks_x = w - 13;
    L.mark_step = pages > 1 ? cluster_clamp((h - 60) / pages, 6, 16) : 0;
    L.marks_y = h / 2 - (pages - 1) * L.mark_step / 2;
    if (style != VDASH_PLAIN) {
        L.bar_x = 24; L.bar_w = 4;
        L.bar_y = vdash_sy(40, h); L.bar_h = h - 2 * L.bar_y;
        L.text_x = 56;
    } else {
        L.text_x = 32;
    }
    int right = w - 26;
    L.label_y = vdash_sy(34, h);
    L.value_y = vdash_sy(style == VDASH_PLAIN ? 100 : 70, h);
    for (int i = 0; i < 4; i++) {
        L.value_font = kBig[i];
        L.unit_font = i < 2 ? &kVdashUNIT28 : &kVdashUNIT20;
        L.value_w = vdash_text_w(L.value_font, value, 0);
        int uw = unit[0] ? 6 + vdash_text_w(L.unit_font, unit, 0) : 0;
        if (L.text_x - 4 + L.value_w + uw <= right) break;
    }
    L.unit_x = L.text_x - 4 + L.value_w + 6;
    L.unit_y = L.value_y + 4;
    if (style == VDASH_FUEL) {
        L.caption_y = vdash_sy(186, h);
        L.names_y = L.caption_y + 22;
        L.values_y = L.caption_y + 42;
        L.cols = blends > 0 ? blends : 1;
        L.col_w = (w - L.text_x - 16) / L.cols;
        int i = w > 600 ? 0 : 1;
        while (i < 2 && vdash_text_w(kVal[i], "14.8", 0) > L.col_w - 6) i++;
        L.table_font = kVal[i];
    } else if (style != VDASH_PLAIN) {
        L.note_y = vdash_sy(200, h);
        L.range_y = vdash_sy(228, h);
    }
    return L;
}

/* Background: black with a faint lift in the middle, like the cockpit's glass. */
static inline void vdash_background(uint8_t* rgba, int bw, int bh) {
    int cx = bw / 2, cy = bh / 2;
    int rx = bw / 2 + 40, ry = bh / 2 + 30;
    for (int y = 0; y < bh; y++) {
        int dy = ((y - cy) * 256) / ry;
        for (int x = 0; x < bw; x++) {
            int dx = ((x - cx) * 256) / rx;
            int d = (dx * dx + dy * dy) >> 8;   /* 0 centre .. 256 edge */
            int v = d >= 256 ? 0 : (18 * (256 - d)) >> 8;
            uint8_t* p = rgba + (y * bw + x) * 4;
            p[0] = (uint8_t)v; p[1] = (uint8_t)v; p[2] = (uint8_t)(v + v / 6); p[3] = 255;
        }
    }
}

/* Level bar from the bottom; f 0..1, mark -1 for none (a red line at that level). */
static inline void vdash_level_bar(uint8_t* rgba, int bw, int bh, const VdashGlass* L, int known, double f,
                                   VdashRgb c, double mark) {
    vdash_fill(rgba, bw, bh, L->bar_x, L->bar_y, L->bar_w, L->bar_h, kVdashDim);
    for (int i = 0; i <= 4; i++) {
        int y = L->bar_y + (L->bar_h * i) / 4;
        vdash_fill(rgba, bw, bh, L->bar_x + L->bar_w + 6, y, 6, 1, kVdashDim);
    }
    if (mark >= 0.0) {
        int y = L->bar_y + (int)(L->bar_h * (1.0 - mark) + 0.5);
        vdash_fill(rgba, bw, bh, L->bar_x - 5, y, L->bar_w + 19, 2, kVdashRed);
    }
    if (!known) return;
    f = f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f);
    int fh = (int)(L->bar_h * f + 0.5);
    vdash_fill(rgba, bw, bh, L->bar_x, L->bar_y + L->bar_h - fh, L->bar_w, fh, c);
    vdash_dot(rgba, bw, bh, L->bar_x + L->bar_w / 2, L->bar_y + L->bar_h - fh, 5, kVdashWhite);
}

static inline void vdash_head(const VdashState* s, const VdashGlass* L, uint8_t* rgba, int bw, int bh,
                              const char* label, int idx, const char* val, const char* unit, VdashRgb vc,
                              VdashRgb uc) {
    vdash_text(rgba, bw, bh, &kVdashTEXT15, L->text_x, L->label_y, label, kVdashGrey, 3);
    vdash_text(rgba, bw, bh, L->value_font, L->text_x - 4, L->value_y, val, vc, 0);
    if (unit[0]) vdash_text(rgba, bw, bh, L->unit_font, L->unit_x, L->unit_y, unit, uc, 0);
    for (int i = 0; s->page_count > 1 && i < s->page_count; i++) {
        int y = L->marks_y + i * L->mark_step;
        if (i == idx) vdash_fill(rgba, bw, bh, L->marks_x - 1, y - 5, 4, 10, kVdashWhite);
        else vdash_fill(rgba, bw, bh, L->marks_x, y - 3, 2, 6, kVdashDim);
    }
}

/* Fuel: level, then per blend the litres of ethanol fuel to add. "fuel LOW": amber below LOW %. */
static inline void vdash_render_fuel(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    const VdashPage* pg = &s->pages[idx];
    char val[24];
    double level = 0.0;
    int known = vdash_format_page(s, idx, val, sizeof(val)) && vdash_page_value(s, idx, &level);
    const char* unit = known ? pg->unit : "";
    int low = known && pg->param_count > 0 && level < pg->param[0];
    VdashGlass L = vdash_layout(bw, bh, VDASH_FUEL, val, unit, s->blend_count, s->page_count);
    vdash_level_bar(rgba, bw, bh, &L, known, level / 100.0, low ? kVdashAmber : kVdashGreen, -1.0);
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, val, unit, !known ? kVdashGrey : (low ? kVdashAmber : kVdashWhite),
               low ? kVdashAmber : kVdashGrey);

    char cap[32];
    if (s->pour_pct > 0.0) snprintf(cap, sizeof(cap), "E%d TO ADD", (int)(s->pour_pct + 0.5));
    else snprintf(cap, sizeof(cap), "ETHANOL TO ADD");
    vdash_text(rgba, bw, bh, &kVdashCAP11, L.text_x, L.caption_y, cap, kVdashGrey, 3);
    vdash_text_at(rgba, bw, bh, &kVdashCAP11, bw - 22, L.caption_y, "LITRES", kVdashDim, 3, VDASH_ALIGN_RIGHT);
    for (int b = 0; b < s->blend_count; b++) {
        char head[8], e_txt[12];
        snprintf(head, sizeof(head), "E%d", s->blends[b]);
        double el = 0.0;
        int ok = known && vdash_blend_add(s->tank_l, level, s->blends[b], s->pour_pct, s->pump_pct, &el);
        if (ok) vdash_format_litres(el, e_txt, sizeof(e_txt));
        else snprintf(e_txt, sizeof(e_txt), "-");
        int x = L.text_x + b * L.col_w;
        vdash_text(rgba, bw, bh, &kVdashTEXT13, x, L.names_y, head, ok ? kVdashGrey : kVdashDim, 0);
        vdash_text(rgba, bw, bh, L.table_font, x, L.values_y, e_txt, ok ? kVdashWhite : kVdashDim, 0);
    }
}

/* Shows a limit or range number without needless decimals ("110", "12", "12.5"). */
static inline void vdash_num(double v, char* out, size_t n) {
    long t = (long)(v * 10.0 + (v < 0 ? -0.5 : 0.5));
    if (t % 10 == 0) snprintf(out, n, "%ld", t / 10);
    else snprintf(out, n, "%s%ld.%ld", t < 0 ? "-" : "", labs(t) / 10, labs(t) % 10);
}

/*
 * Temperature ("temp HOT [MIN MAX]") and battery ("battery LOW [MIN MAX]"):
 * the bar spans MIN to MAX with a red line at the limit; past the limit the
 * value, the bar and the note turn red.
 */
static inline void vdash_render_limit(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    const VdashPage* pg = &s->pages[idx];
    int is_temp = pg->style == VDASH_TEMP;
    double limit = pg->param[0], lo = pg->param[1], hi = pg->param[2];
    char val[24];
    double v = 0.0;
    int known = vdash_format_page(s, idx, val, sizeof(val)) && vdash_page_value(s, idx, &v);
    int warn = known && (is_temp ? v >= limit : v < limit);
    const char* unit = known ? pg->unit : "";
    VdashGlass L = vdash_layout(bw, bh, pg->style, val, unit, 0, s->page_count);
    vdash_level_bar(rgba, bw, bh, &L, known, (v - lo) / (hi - lo), warn ? kVdashRed : kVdashGreen,
                    (limit - lo) / (hi - lo));
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, val, unit, !known ? kVdashGrey : (warn ? kVdashRed : kVdashWhite),
               warn ? kVdashRed : kVdashGrey);

    char shown_unit[VDASH_UNIT + 2], lim[24], a[24], b[24], line[96];
    snprintf(shown_unit, sizeof(shown_unit), "%s%s", pg->unit[0] ? " " : "", pg->unit);
    vdash_num(limit, lim, sizeof(lim));
    vdash_num(lo, a, sizeof(a));
    vdash_num(hi, b, sizeof(b));
    snprintf(line, sizeof(line), is_temp ? "Hot from %s%s" : "Low below %s%s", lim, shown_unit);
    vdash_dot(rgba, bw, bh, L.text_x + 4, L.note_y + 6, 4, kVdashRed);
    vdash_text(rgba, bw, bh, &kVdashTEXT15, L.text_x + 16, L.note_y, line, warn ? kVdashRed : kVdashGrey, 0);
    snprintf(line, sizeof(line), "Scale %s - %s%s", a, b, shown_unit);
    vdash_text(rgba, bw, bh, &kVdashTEXT13, L.text_x + 16, L.range_y, line, kVdashDim, 0);
}

/* Renders the current page into rgba (bw x bh). */
static inline void vdash_render(const VdashState* s, uint8_t* rgba, int bw, int bh) {
    vdash_background(rgba, bw, bh);
    if (s->page_count <= 0) return;
    int idx = vdash_page_index(s);
    const VdashPage* pg = &s->pages[idx];
    if (pg->style == VDASH_FUEL) { vdash_render_fuel(s, idx, rgba, bw, bh); return; }
    if (pg->style == VDASH_TEMP || pg->style == VDASH_BATTERY) { vdash_render_limit(s, idx, rgba, bw, bh); return; }
    char val[24];
    int known = vdash_format_page(s, idx, val, sizeof(val));
    const char* unit = known ? pg->unit : "";
    VdashGlass L = vdash_layout(bw, bh, VDASH_PLAIN, val, unit, 0, s->page_count);
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, val, unit, known ? kVdashWhite : kVdashGrey, kVdashGrey);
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
    if (cluster_view_poll(&g_cluster_view, now_us) || last_view == -1) {
        static const char* kViewName[CLUSTER_VIEW_COUNT] = { "large", "classic", "sport" };
        ClusterRect r = g_cluster_view.rect[g_cluster_view.view];
        fprintf(stderr, "vehlog-dash: cockpit view %s (from %s), area %d,%d,%d,%d\n",
                kViewName[g_cluster_view.view], CLUSTER_VIEW_PATH, r.left, r.top, r.right, r.bottom);
    }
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
