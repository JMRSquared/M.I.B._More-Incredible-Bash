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
 *   fuel [LOW]             level in %, bar and status; amber below LOW %
 *   mix [LOW]              the same level in litres (% of tank_litres) and,
 *                          per blend, the litres of ethanol fuel to add so
 *                          the fuel in the tank becomes that blend (settings
 *                          tank_litres, ethanol_percent,
 *                          petrol_ethanol_percent, blends)
 *   temp HOT [MIN MAX]     bar from MIN to MAX (40 to 130), red from HOT up
 *   battery LOW [MIN MAX]  bar from MIN to MAX (11 to 15), red below LOW
 *   overview               the fuel, temp and battery pages on one page (its
 *                          key is not read; write "-")
 *
 * The credits page (VAG Auto Tech & Glen On Cars, the disclaimer, support,
 * version and both websites) is always the last page on the roller. It is
 * not in instruments.conf, so GEM cannot remove it.
 *
 * Text is Titillium Web (vdash_font.h, made by tools/gen_vdash_font.py).
 *
 * License: GPL-3.0-or-later.
 */
#ifndef VEHLOG_DASH_H
#define VEHLOG_DASH_H

#include <ctype.h>
#include <math.h>
#include <sys/stat.h>
#include "cluster_view.h"
#include "vdash_font.h"
#include "logo_art.h"
#include "splash_anim.h"
#include "credits_art.h"
#include "vdash_version.h"

#ifndef COCKPIT_UI_NO_GL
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

enum { VDASH_PLAIN = 0, VDASH_FUEL, VDASH_TEMP, VDASH_BATTERY, VDASH_MIX, VDASH_OVERVIEW, VDASH_CREDITS };

struct VdashPage {
    char label[VDASH_LABEL];
    char key[VDASH_KEY];
    int decimals;
    char unit[VDASH_UNIT];
    int style;
    int param_count;
    double param[3];
    int hidden;   /* "hidden" in the fifth field: off the roller, still on the overview */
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
#ifndef COCKPIT_UI_NO_GL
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

/* The fifth field: "fuel [LOW]", "mix [LOW]", "temp HOT [MIN MAX]", "battery LOW [MIN MAX]" or "overview". */
static inline void vdash_parse_style(VdashPage* pg, const char* text) {
    char word[16];
    const char* p = text;
    while (*p == ' ') p++;
    size_t n = 0;
    while (p[n] && p[n] != ' ' && n < sizeof(word) - 1) n++;
    vdash_copy(word, sizeof(word), p, n);
    for (char* c = word; *c; c++) *c = (char)tolower((unsigned char)*c);
    if (strcmp(word, "fuel") == 0) pg->style = VDASH_FUEL;
    else if (strcmp(word, "mix") == 0) pg->style = VDASH_MIX;
    else if (strcmp(word, "overview") == 0) pg->style = VDASH_OVERVIEW;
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

/*
 * Takes the word "hidden" out of the fifth field. A hidden page is left off
 * the roller (GEM removes a page this way) but the overview still shows its
 * value.
 */
static inline void vdash_take_hidden(VdashPage* pg, char* st) {
    for (char* p = st; (p = strstr(p, "hidden")) != NULL; p++) {
        int start = p == st || p[-1] == ' ' || p[-1] == '\t';
        int end = p[6] == '\0' || p[6] == ' ' || p[6] == '\t';
        if (start && end) {
            pg->hidden = 1;
            memset(p, ' ', 6);
            return;
        }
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
        vdash_take_hidden(pg, st);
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

/* Pages on the roller (not hidden). */
static inline int vdash_visible_count(const VdashState* s) {
    int n = 0;
    for (int i = 0; i < s->page_count; i++) n += !s->pages[i].hidden;
    return n;
}

/* The position of page idx among the pages on the roller, -1 when hidden. */
static inline int vdash_visible_pos(const VdashState* s, int idx) {
    if (idx < 0 || idx >= s->page_count || s->pages[idx].hidden) return -1;
    int n = 0;
    for (int i = 0; i < idx; i++) n += !s->pages[i].hidden;
    return n;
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
    /* Never an empty roller: with every page hidden, show them all. */
    if (vdash_visible_count(s) == 0)
        for (int i = 0; i < s->page_count; i++) s->pages[i].hidden = 0;
    /* The credits page, always last. */
    if (s->page_count >= VDASH_MAX_PAGES) s->page_count = VDASH_MAX_PAGES - 1;
    VdashPage* cr = &s->pages[s->page_count++];
    memset(cr, 0, sizeof(*cr));
    snprintf(cr->label, sizeof(cr->label), "CREDITS");
    snprintf(cr->key, sizeof(cr->key), "-");
    cr->style = VDASH_CREDITS;
}

/*
 * GEM adds and removes pages by editing the page file while the player runs.
 * Returns 1 when the file's size or time differs from the last call (the
 * first call only records it), checking at most once a second.
 */
static inline int vdash_pages_changed(const char* path, uint64_t now_us) {
    static uint64_t last_check_us = 0;
    static long long last_sig = -1;
    if (last_sig != -1 && now_us - last_check_us < 1000000ULL) return 0;
    last_check_us = now_us;
    struct stat st;
    long long sig = stat(path, &st) == 0 ? (long long)st.st_mtime * 1000003LL + (long long)st.st_size : 0;
    int changed = last_sig != -1 && sig != last_sig;
    last_sig = sig;
    return changed;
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

/* The page the roller is on (an index into pages, never a hidden one; 0 when none is visible). */
static inline int vdash_page_index(const VdashState* s) {
    int n = vdash_visible_count(s);
    if (n <= 0) return 0;
    long p = s->reverse ? -s->peek_pos : s->peek_pos;
    long m = p % n;
    if (m < 0) m += n;
    for (int i = 0; i < s->page_count; i++) {
        if (s->pages[i].hidden) continue;
        if (m-- == 0) return i;
    }
    return 0;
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
 * grey captions, a level bar like the cockpit's 8-block fuel gauge; colour
 * only says the state (white fine, amber low fuel, red over a limit).
 */
struct VdashRgb { uint8_t r, g, b; };

static const VdashRgb kVdashWhite = { 236, 238, 242 };
static const VdashRgb kVdashText = { 196, 200, 208 };  /* blend names */
static const VdashRgb kVdashGrey = { 150, 155, 165 };  /* labels, units, scale */
static const VdashRgb kVdashDim = { 70, 74, 82 };      /* no value */
static const VdashRgb kVdashRule = { 48, 50, 56 };     /* lines between blend columns */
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
 * (480 x 300) and large (733 x 308) views use the same layout, wider. The
 * small views (sport, classic) keep more room at the edges: the cockpit's
 * rounded corner cut into the top left there.
 */
struct VdashGlass {
    int text_x, right;                 /* left edge of the text, right edge of the bar and table */
    int top;                           /* extra room above everything in the small views */
    int label_y;
    const VdashFont* value_font;
    int value_y, value_w, unit_x, unit_y;
    const VdashFont* unit_font;
    int bar_base, scale_y;             /* styled pages: the bar's bottom line, the scale under it */
    int caption_y, names_y, values_y;  /* mix: blend table */
    const VdashFont* table_font;
    const VdashFont* litre_font;
    int cols, col_w;
    int status_y;                      /* fuel, temperature and battery */
    int marks_x, marks_y, mark_step;   /* page marks down the right edge */
};

enum { VDASH_BAR_H = 16, VDASH_HUMP_H = 5, VDASH_HUMP_W = 6, VDASH_BAR_SEGS = 8, VDASH_SMALL_W = 600 };

static inline int vdash_sy(int y, int h) { return (y * h + 154) / 308; }

static inline VdashGlass vdash_layout(int w, int h, int style, const char* value, const char* unit, int blends,
                                      int pages) {
    static const VdashFont* const kBig[4] = { &kVdashBIG96, &kVdashBIG80, &kVdashBIG64, &kVdashBIG48 };
    static const VdashFont* const kVal[6] = { &kVdashVAL26, &kVdashVAL22, &kVdashVAL20, &kVdashVAL18, &kVdashVAL16,
                                              &kVdashVAL14 };
    static const VdashFont* const kLit[6] = { &kVdashLIT15, &kVdashLIT13, &kVdashLIT12, &kVdashLIT10, &kVdashLIT10,
                                              &kVdashLIT10 };
    int small = w < VDASH_SMALL_W;
    VdashGlass L;
    memset(&L, 0, sizeof(L));
    L.marks_x = small ? w - 21 : w - 13;
    L.mark_step = pages > 1 ? cluster_clamp((h - 60) / pages, 6, 16) : 0;
    L.marks_y = h / 2 - (pages - 1) * L.mark_step / 2;
    L.text_x = small ? 40 : 28;
    L.right = small ? w - 42 : w - 30;
    L.top = small ? 12 : 0;
    L.label_y = vdash_sy(24, h) + L.top;
    L.value_y = vdash_sy(style == VDASH_PLAIN ? 100 : 58, h) + L.top;
    for (int i = 0; i < 4; i++) {
        L.value_font = kBig[i];
        L.unit_font = i < 2 ? &kVdashUNIT28 : &kVdashUNIT20;
        L.value_w = vdash_text_w(L.value_font, value, 0);
        int uw = unit[0] ? 8 + vdash_text_w(L.unit_font, unit, 0) : 0;
        if (L.text_x - 4 + L.value_w + uw <= L.right) break;
    }
    L.unit_x = L.text_x - 4 + L.value_w + 8;
    L.unit_y = L.value_y + 4;
    if (style == VDASH_PLAIN || style == VDASH_OVERVIEW) return L;
    L.bar_base = vdash_sy(170, h) + L.top;
    L.scale_y = L.bar_base + 10;
    if (style == VDASH_MIX) {
        L.caption_y = vdash_sy(212, h) + L.top;
        L.names_y = L.caption_y + 20;
        L.values_y = L.names_y + 18;
        L.cols = blends > 0 ? blends : 1;
        L.col_w = (L.right - L.text_x) / L.cols;
        /* One size for the whole row: the largest where the widest value with its "L" fits a column. */
        int i = w > VDASH_SMALL_W ? 0 : 1;
        while (i < 5 && vdash_text_w(kVal[i], "88.8", 0) + 2 + vdash_text_w(kLit[i], "L", 0) > L.col_w - 6) i++;
        L.table_font = kVal[i];
        L.litre_font = kLit[i];
    } else {
        L.status_y = vdash_sy(216, h) + L.top;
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

/*
 * The Glen on Cars icon, faint in the top-right corner behind the page.
 * kLogoArt holds the colour premultiplied by coverage, so a pixel adds
 * colour * opacity and keeps (1 - coverage * opacity) of the background.
 */
enum { VDASH_LOGO_OPACITY = 26 };   /* of 255: about 10 % */

static inline void vdash_logo(uint8_t* rgba, int bw, int bh) {
    int small = bw < VDASH_SMALL_W;
    int x0 = bw - (small ? 42 : 30) - LOGO_W;
    int y0 = small ? 26 : 14;
    for (int y = 0; y < LOGO_H; y++) {
        int dy = y0 + y;
        if (dy < 0 || dy >= bh) continue;
        for (int x = 0; x < LOGO_W; x++) {
            int dx = x0 + x;
            if (dx < 0 || dx >= bw) continue;
            const unsigned char* l = kLogoArt + (y * LOGO_W + x) * 4;
            if (!l[3]) continue;
            uint8_t* d = rgba + (dy * bw + dx) * 4;
            int keep = 255 * 255 - l[3] * VDASH_LOGO_OPACITY;
            for (int c = 0; c < 3; c++)
                d[c] = (uint8_t)((d[c] * keep + l[c] * VDASH_LOGO_OPACITY * 255) / (255 * 255));
        }
    }
}

/* The bar's shape: how far its bottom line rises above the base at x (a hump at each of the 8 block ends). */
struct VdashBarShape { int bar_h, hump_h, hump_w; };

static const VdashBarShape kVdashBarPage = { VDASH_BAR_H, VDASH_HUMP_H, VDASH_HUMP_W };
static const VdashBarShape kVdashBarSmall = { 10, 4, 5 };    /* overview rows */
static const VdashBarShape kVdashBarColumn = { 12, 4, 5 };   /* overview columns */

static inline double vdash_hump(double x, int x0, int w, const VdashBarShape* sh) {
    double seg = (double)w / VDASH_BAR_SEGS;
    double b = floor((x - x0) / seg + 0.5);
    double d = fabs(x - (x0 + b * seg));
    if (d >= sh->hump_w) return 0.0;
    return sh->hump_h * (1.0 + cos(3.14159265358979 * d / sh->hump_w)) / 2.0;
}

/*
 * The level bar: one unbroken line along the bottom that rises in a small
 * hump at each block end, like the 8 blocks of the cockpit's fuel gauge. Up
 * to the level a solid bar in colour c sits on it (rounded top corners) and
 * ends in a dot; past the level the line is grey, and dark red over
 * zone_a..zone_b (fractions; zone_b <= zone_a for none).
 */
static inline void vdash_hump_bar(uint8_t* rgba, int bw, int bh, int x0, int w, int base, int known, double f,
                                  VdashRgb c, double zone_a, double zone_b, const VdashBarShape* sh) {
    static const VdashRgb kLine = { 96, 100, 112 };
    static const VdashRgb kZone = { 150, 34, 40 };
    f = !known ? 0.0 : (f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f));
    double xf = x0 + w * f;
    int top = base - sh->bar_h;
    const double r = 4.0;
    /* the solid bar, its bottom edge on the line's centre */
    for (int x = x0; known && f > 0.0 && x < (int)ceil(xf); x++) {
        double cov_x = x + 1 > xf ? xf - x : 1.0;
        double yc = base - 1.0 - vdash_hump(x + 0.5, x0, w, sh);
        for (int y = top; y <= (int)yc; y++) {
            double a = cov_x;
            double py = y + 0.5, px = x + 0.5;
            double cx = px < x0 + r ? x0 + r : (px > xf - r ? xf - r : px);
            if (py < top + r && cx != px) {   /* rounded top corners */
                double d = sqrt((px - cx) * (px - cx) + (py - (top + r)) * (py - (top + r)));
                double e = r + 0.5 - d;
                a *= e >= 1.0 ? 1.0 : (e <= 0.0 ? 0.0 : e);
            }
            vdash_px(rgba, bw, bh, x, y, c, (int)(a * 255.0));
        }
    }
    /* the line, 2 px wide, anti-aliased by its distance to the curve */
    for (int x = x0 - 2; x <= x0 + w + 2; x++) {
        VdashRgb lc = kLine;
        double t = (x + 0.5 - x0) / w;
        if (known && x + 0.5 <= xf) lc = c;
        else if (zone_b > zone_a && t >= zone_a && t <= zone_b) lc = kZone;
        for (int y = base - sh->hump_h - 3; y <= base + 1; y++) {
            double best = 9.0;
            for (int k = -12; k <= 12; k++) {
                double sx = x + 0.5 + k * 0.25;
                if (sx < x0 || sx > x0 + w) continue;
                double sy = base - 1.0 - vdash_hump(sx, x0, w, sh);
                double d = sqrt((sx - x - 0.5) * (sx - x - 0.5) + (sy - y - 0.5) * (sy - y - 0.5));
                if (d < best) best = d;
            }
            double a = 1.0 + 0.5 - best;
            vdash_px(rgba, bw, bh, x, y, lc, a >= 1.0 ? 255 : (a <= 0.0 ? 0 : (int)(a * 255.0)));
        }
    }
    if (known) vdash_dot(rgba, bw, bh, (int)(xf + 0.5), base - 1, 3, c);
}

static inline void vdash_marks(const VdashState* s, const VdashGlass* L, uint8_t* rgba, int bw, int bh, int idx) {
    int n = vdash_visible_count(s), cur = vdash_visible_pos(s, idx);
    for (int i = 0; n > 1 && i < n; i++) {
        int y = L->marks_y + i * L->mark_step;
        if (i == cur) vdash_fill(rgba, bw, bh, L->marks_x - 1, y - 5, 4, 10, kVdashWhite);
        else vdash_fill(rgba, bw, bh, L->marks_x, y - 3, 2, 6, kVdashDim);
    }
}

static inline void vdash_head(const VdashState* s, const VdashGlass* L, uint8_t* rgba, int bw, int bh,
                              const char* label, int idx, const char* val, const char* unit, VdashRgb vc,
                              VdashRgb uc) {
    vdash_text(rgba, bw, bh, &kVdashLABEL15, L->text_x, L->label_y, label, kVdashGrey, 3);
    vdash_text(rgba, bw, bh, L->value_font, L->text_x - 4, L->value_y, val, vc, 0);
    if (unit[0]) vdash_text(rgba, bw, bh, L->unit_font, L->unit_x, L->unit_y, unit, uc, 0);
    vdash_marks(s, L, rgba, bw, bh, idx);
}

/* Shows a limit or range number without needless decimals ("110", "12", "12.5"). */
static inline void vdash_num(double v, char* out, size_t n) {
    long t = (long)(v * 10.0 + (v < 0 ? -0.5 : 0.5));
    if (t % 10 == 0) snprintf(out, n, "%ld", t / 10);
    else snprintf(out, n, "%s%ld.%ld", t < 0 ? "-" : "", labs(t) / 10, labs(t) % 10);
}

/*
 * One value as the pages show it: its text, where the bar stands, the
 * colour, the warning range on the bar and the status word. Shared by the
 * single pages and the overview so both always agree.
 */
struct VdashItem {
    const char* label;
    char val[24];
    const char* unit;
    int known, warn;
    double f, zone_a, zone_b;
    VdashRgb c;                /* value and bar: white, amber (low fuel) or red */
    const char* status;        /* NULL when unknown */
    VdashRgb sc;
    double level;              /* fuel: % */
};

static inline void vdash_item(const VdashState* s, int idx, VdashItem* it) {
    const VdashPage* pg = &s->pages[idx];
    memset(it, 0, sizeof(*it));
    it->label = pg->label;
    double v = 0.0;
    it->known = vdash_format_page(s, idx, it->val, sizeof(it->val)) && vdash_page_value(s, idx, &v);
    it->unit = it->known ? pg->unit : "";
    it->c = kVdashWhite;
    if (pg->style == VDASH_FUEL || pg->style == VDASH_MIX) {
        it->level = v;
        it->f = v / 100.0;
        it->warn = it->known && pg->param_count > 0 && v < pg->param[0];
        if (it->warn) it->c = kVdashAmber;
        if (it->known) { it->status = it->warn ? "Low" : "Normal"; it->sc = it->warn ? kVdashAmber : kVdashGreen; }
        return;
    }
    if (pg->style == VDASH_TEMP || pg->style == VDASH_BATTERY) {
        int is_temp = pg->style == VDASH_TEMP;
        double limit = pg->param[0], lo = pg->param[1], hi = pg->param[2];
        double lf = (limit - lo) / (hi - lo);
        it->f = (v - lo) / (hi - lo);
        it->zone_a = is_temp ? lf : 0.0;
        it->zone_b = is_temp ? 1.0 : lf;
        it->warn = it->known && (is_temp ? v >= limit : v < limit);
        if (it->warn) it->c = kVdashRed;
        if (it->known) {
            it->status = it->warn ? (is_temp ? "Too hot" : "Low") : "Normal";
            it->sc = it->warn ? kVdashRed : kVdashGreen;
        }
    }
}

/* Litres in the tank from the level in % (tank_litres); 0 when the level or the tank size is unknown. */
static inline int vdash_tank_litres(const VdashState* s, const VdashItem* it, char* out, size_t n) {
    if (!it->known || s->tank_l <= 0.0) { snprintf(out, n, "-"); return 0; }
    double l = s->tank_l * (it->level < 0.0 ? 0.0 : (it->level > 100.0 ? 100.0 : it->level)) / 100.0;
    vdash_format_litres(l, out, n);
    return 1;
}

/* Fuel ("fuel [LOW]"), temperature ("temp HOT [MIN MAX]") and battery ("battery LOW [MIN MAX]"). */
static inline void vdash_render_single(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    const VdashPage* pg = &s->pages[idx];
    VdashItem it;
    vdash_item(s, idx, &it);
    VdashGlass L = vdash_layout(bw, bh, pg->style, it.val, it.unit, 0, vdash_visible_count(s));
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, it.val, it.unit, it.known ? it.c : kVdashGrey,
               it.warn ? it.c : kVdashGrey);
    int bar_w = L.right - L.text_x;
    vdash_hump_bar(rgba, bw, bh, L.text_x, bar_w, L.bar_base, it.known, it.f, it.c, it.zone_a, it.zone_b,
                   &kVdashBarPage);
    if (pg->style == VDASH_FUEL) {
        vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.text_x, L.scale_y, "0", kVdashGrey, 0, VDASH_ALIGN_LEFT);
        vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.text_x + bar_w / 2, L.scale_y, "1/2", kVdashGrey, 0,
                      VDASH_ALIGN_CENTRE);
        vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.right, L.scale_y, "1/1", kVdashGrey, 0, VDASH_ALIGN_RIGHT);
    } else {
        int is_temp = pg->style == VDASH_TEMP;
        double limit = pg->param[0], lo = pg->param[1], hi = pg->param[2];
        char a[24], b[24], m[24];
        vdash_num(lo, a, sizeof(a));
        vdash_num(hi, b, sizeof(b));
        vdash_num(limit, m, sizeof(m));
        int aw = vdash_text_w(&kVdashSCALE13, a, 0), bw_ = vdash_text_w(&kVdashSCALE13, b, 0);
        int mw = vdash_text_w(&kVdashSCALE13, m, 0);
        int mx = L.text_x + (int)(bar_w * (is_temp ? it.zone_a : it.zone_b) + 0.5);
        vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.text_x, L.scale_y, a, kVdashGrey, 0, VDASH_ALIGN_LEFT);
        vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.right, L.scale_y, b, kVdashGrey, 0, VDASH_ALIGN_RIGHT);
        if (mx - mw / 2 > L.text_x + aw + 6 && mx + mw / 2 < L.right - bw_ - 6)
            vdash_text_at(rgba, bw, bh, &kVdashSCALE13, mx, L.scale_y, m, kVdashRed, 0, VDASH_ALIGN_CENTRE);
    }
    if (it.status) vdash_text(rgba, bw, bh, &kVdashSTATUS22, L.text_x, L.status_y, it.status, it.sc, 0);
}

/* "mix [LOW]": the level in litres (of tank_litres), then per blend the litres of ethanol fuel to add. */
static inline void vdash_render_mix(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    const VdashPage* pg = &s->pages[idx];
    VdashItem it;
    vdash_item(s, idx, &it);
    char litres[24];
    int known = vdash_tank_litres(s, &it, litres, sizeof(litres));
    const char* unit = known ? "L" : "";
    VdashGlass L = vdash_layout(bw, bh, VDASH_MIX, litres, unit, s->blend_count, vdash_visible_count(s));
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, litres, unit, known ? it.c : kVdashGrey,
               it.warn ? it.c : kVdashGrey);
    int bar_w = L.right - L.text_x;
    vdash_hump_bar(rgba, bw, bh, L.text_x, bar_w, L.bar_base, known, it.f, it.c, 0.0, 0.0, &kVdashBarPage);
    char tank[32], tl[24];
    vdash_num(s->tank_l, tl, sizeof(tl));
    snprintf(tank, sizeof(tank), "%s L", tl);
    vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.text_x, L.scale_y, "0", kVdashGrey, 0, VDASH_ALIGN_LEFT);
    vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.text_x + bar_w / 2, L.scale_y, "1/2", kVdashGrey, 0,
                  VDASH_ALIGN_CENTRE);
    vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.right, L.scale_y, s->tank_l > 0.0 ? tank : "1/1", kVdashGrey, 0,
                  VDASH_ALIGN_RIGHT);

    vdash_text(rgba, bw, bh, &kVdashCAP12, L.text_x, L.caption_y, "ETHANOL MIX", kVdashGrey, 2);
    int lit_dy = L.table_font->cap - L.litre_font->cap;   /* "L" on the value's baseline */
    for (int b = 0; b < s->blend_count; b++) {
        char head[8], e_txt[12];
        snprintf(head, sizeof(head), "E%d", s->blends[b]);
        double el = 0.0;
        int ok = it.known && vdash_blend_add(s->tank_l, it.level, s->blends[b], s->pour_pct, s->pump_pct, &el);
        int x = L.text_x + b * L.col_w, cx = x + L.col_w / 2;
        if (b > 0) vdash_fill(rgba, bw, bh, x, L.names_y - 2, 1, L.values_y + L.table_font->cap + 6 - L.names_y,
                              kVdashRule);
        vdash_text_at(rgba, bw, bh, &kVdashLABEL15, cx, L.names_y, head, ok ? kVdashText : kVdashDim, 0,
                      VDASH_ALIGN_CENTRE);
        if (!ok) {
            vdash_text_at(rgba, bw, bh, L.table_font, cx, L.values_y, "-", kVdashDim, 0, VDASH_ALIGN_CENTRE);
            continue;
        }
        vdash_format_litres(el, e_txt, sizeof(e_txt));
        int vw = vdash_text_w(L.table_font, e_txt, 0), lw = vdash_text_w(L.litre_font, "L", 0);
        int sx = cx - (vw + 2 + lw) / 2;
        vdash_text(rgba, bw, bh, L.table_font, sx, L.values_y, e_txt, kVdashWhite, 0);
        vdash_text(rgba, bw, bh, L.litre_font, sx + vw + 2, L.values_y + lit_dy, "L", kVdashGrey, 0);
    }
}

/*
 * The pages the overview shows: the fuel, temp and battery pages in their
 * order (a mix page only when there is no fuel page), at most
 * VDASH_OVERVIEW_MAX. Returns how many.
 */
enum { VDASH_OVERVIEW_MAX = 3 };

static inline int vdash_overview_pages(const VdashState* s, int* out) {
    int n = 0, has_fuel = 0;
    for (int i = 0; i < s->page_count; i++)
        if (s->pages[i].style == VDASH_FUEL) has_fuel = 1;
    for (int i = 0; i < s->page_count && n < VDASH_OVERVIEW_MAX; i++) {
        int st = s->pages[i].style;
        if (st == VDASH_FUEL || st == VDASH_TEMP || st == VDASH_BATTERY || (st == VDASH_MIX && !has_fuel)) out[n++] = i;
    }
    return n;
}

/* Overview layout: rows in the small views, columns in the large one. */
struct VdashOverview {
    int small, n;
    int title_y;
    int row_y0, row_h;          /* small: rows */
    int col_w, gap;             /* large: columns */
    int label_dy, value_dy, bar_dy, status_dy;
};

static inline VdashOverview vdash_overview_layout(const VdashGlass* L, int w, int h, int n) {
    VdashOverview O;
    memset(&O, 0, sizeof(O));
    O.small = w < VDASH_SMALL_W;
    O.n = n;
    O.title_y = L->label_y;
    if (O.small) {
        O.row_y0 = vdash_sy(52, h) + L->top;
        O.row_h = n > 0 ? (h - 8 - O.row_y0) / (n > 3 ? n : 3) : 0;
        O.label_dy = 0;
        O.value_dy = 18;
        O.bar_dy = 18 + kVdashBIG44.cap - 2;   /* the bar's base on the value's baseline */
    } else {
        O.gap = 26;
        O.col_w = n > 0 ? (L->right - L->text_x - O.gap * (n - 1)) / n : 0;
        O.row_y0 = vdash_sy(70, h);
        O.label_dy = 0;
        O.value_dy = vdash_sy(26, h);
        O.bar_dy = vdash_sy(122, h);
        O.status_dy = vdash_sy(144, h);
    }
    return O;
}

static inline void vdash_render_overview(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    int pages[VDASH_OVERVIEW_MAX];
    int n = vdash_overview_pages(s, pages);
    VdashGlass L = vdash_layout(bw, bh, VDASH_OVERVIEW, "", "", 0, vdash_visible_count(s));
    VdashOverview O = vdash_overview_layout(&L, bw, bh, n);
    vdash_text(rgba, bw, bh, &kVdashLABEL15, L.text_x, O.title_y, s->pages[idx].label, kVdashGrey, 3);
    vdash_marks(s, &L, rgba, bw, bh, idx);
    for (int i = 0; i < n; i++) {
        VdashItem it;
        vdash_item(s, pages[i], &it);
        int is_fuel = s->pages[pages[i]].style == VDASH_FUEL || s->pages[pages[i]].style == VDASH_MIX;
        char litres[24], extra[32] = "";
        if (is_fuel && vdash_tank_litres(s, &it, litres, sizeof(litres))) snprintf(extra, sizeof(extra), "%s L", litres);
        VdashRgb vc = it.known ? it.c : kVdashGrey, uc = it.warn ? it.c : kVdashGrey;
        if (O.small) {
            int y = O.row_y0 + i * O.row_h;
            if (i > 0) vdash_fill(rgba, bw, bh, L.text_x, y - 8, L.right - L.text_x, 1, kVdashRule);
            vdash_text(rgba, bw, bh, &kVdashCAP12, L.text_x, y, it.label, kVdashGrey, 2);
            int vw = vdash_text(rgba, bw, bh, &kVdashBIG44, L.text_x - 2, y + O.value_dy, it.val, vc, 0);
            int uw = 0;
            if (it.unit[0]) uw = 5 + vdash_text(rgba, bw, bh, &kVdashUNIT20, L.text_x - 2 + vw + 5, y + O.value_dy + 2,
                                                it.unit, uc, 0);
            int bx = L.text_x + 150;
            if (bx < L.text_x + vw + uw + 16) bx = L.text_x + vw + uw + 16;
            if (bx < L.right - 40)
                vdash_hump_bar(rgba, bw, bh, bx, L.right - bx, y + O.bar_dy, it.known, it.f, it.c, it.zone_a, it.zone_b,
                               &kVdashBarSmall);
            int sw = 0;
            if (it.status) {
                sw = vdash_text_w(&kVdashSCALE13, it.status, 0);
                vdash_text(rgba, bw, bh, &kVdashSCALE13, L.right - sw, y, it.status, it.sc, 0);
            }
            if (extra[0])
                vdash_text_at(rgba, bw, bh, &kVdashSCALE13, L.right - sw - (sw ? 12 : 0), y, extra, kVdashText, 0,
                              VDASH_ALIGN_RIGHT);
        } else {
            int x = L.text_x + i * (O.col_w + O.gap), y = O.row_y0;
            if (i > 0) vdash_fill(rgba, bw, bh, x - O.gap / 2, y, 1, O.status_dy + 36, kVdashRule);
            vdash_text(rgba, bw, bh, &kVdashSCALE13, x, y, it.label, kVdashGrey, 2);
            int vw = vdash_text(rgba, bw, bh, &kVdashBIG64, x - 3, y + O.value_dy, it.val, vc, 0);
            if (it.unit[0]) vdash_text(rgba, bw, bh, &kVdashUNIT20, x - 3 + vw + 6, y + O.value_dy + 3, it.unit, uc, 0);
            vdash_hump_bar(rgba, bw, bh, x, O.col_w, y + O.bar_dy, it.known, it.f, it.c, it.zone_a, it.zone_b,
                           &kVdashBarColumn);
            if (it.status) vdash_text(rgba, bw, bh, &kVdashSTATUS18, x, y + O.status_dy, it.status, it.sc, 0);
            if (extra[0])
                vdash_text_at(rgba, bw, bh, &kVdashLABEL15, x + O.col_w, y + O.status_dy + 2, extra, kVdashText, 0,
                              VDASH_ALIGN_RIGHT);
        }
    }
}

/*
 * The start-up splash: the first time the menu opens after a reboot it plays
 * the VAG Auto Tech and Glen on Cars splash (splash_anim.h, the same as the
 * CarPlay player's), then fades into the page. The marker in /tmp goes with
 * the reboot; ui_splash=off in fueloverlay.conf turns it off.
 */
#define VDASH_SPLASH_MARKER "/tmp/clustermap-ui-splash-shown"
#define VDASH_SPLASH_CONF "/mnt/persist/fueloverlay.conf"

/* 1 when ui_splash= in the settings file says off. */
static inline int vdash_splash_off(const char* conf) {
    FILE* f = fopen(conf, "r");
    if (!f) return 0;
    char line[128];
    int off = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "ui_splash=", 10) == 0) off = strncmp(line + 10, "off", 3) == 0 || line[10] == '0';
    }
    fclose(f);
    return off;
}

/* 1 while the splash still shows at el microseconds. */
static inline int vdash_splash_running(uint64_t el) { return el < SPLASH_ANIM_TOTAL_US; }

/* Lays one splash piece over rgba, scaled with bilinear sampling, with its light band. */
static inline void vdash_splash_piece(uint8_t* rgba, int bw, int bh, const SplashPiece* p) {
    if (p->alpha <= 0.0f || p->w < 1.0f || p->h < 1.0f) return;
    int x0 = (int)floorf(p->x), y0 = (int)floorf(p->y);
    int x1 = (int)ceilf(p->x + p->w), y1 = (int)ceilf(p->y + p->h);
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < bh; y++) {
        float v = ((float)y + 0.5f - p->y) / p->h;
        if (v < 0.0f || v >= 1.0f) continue;
        float sy = v * p->ah - 0.5f;
        int iy = (int)floorf(sy);
        float fy = sy - iy;
        for (int x = x0 < 0 ? 0 : x0; x < x1 && x < bw; x++) {
            float u = ((float)x + 0.5f - p->x) / p->w;
            if (u < 0.0f || u >= 1.0f) continue;
            float sx = u * p->aw - 0.5f;
            int ix = (int)floorf(sx);
            float fx = sx - ix;
            float acc[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < 2; j++)
                for (int i = 0; i < 2; i++) {
                    int cx = cluster_clamp(ix + i, 0, p->aw - 1), cyy = cluster_clamp(iy + j, 0, p->ah - 1);
                    float wgt = (i ? fx : 1.0f - fx) * (j ? fy : 1.0f - fy);
                    const unsigned char* s = p->art + (cyy * p->aw + cx) * 4;
                    float a = s[3] / 255.0f * wgt;
                    acc[0] += s[0] * a; acc[1] += s[1] * a; acc[2] += s[2] * a; acc[3] += a;
                }
            if (acc[3] <= 0.0f) continue;
            float a = acc[3] * p->alpha;
            float sh = splash_shine_at(u, v, p->shine, p->aw, p->ah);
            uint8_t* d = rgba + (y * bw + x) * 4;
            for (int c = 0; c < 3; c++) {
                float col = acc[c] / acc[3];
                col += (255.0f - col) * sh;
                d[c] = (uint8_t)(d[c] * (1.0f - a) + col * a + 0.5f);
            }
        }
    }
}

/* Lays the splash at el microseconds over the rendered page. */
static inline void vdash_splash(uint8_t* rgba, int bw, int bh, uint64_t el) {
    if (!vdash_splash_running(el)) return;
    SplashFrame f;
    splash_frame(el, bw, bh, &f);
    for (int i = 0; i < bw * bh; i++) {
        uint8_t* d = rgba + i * 4;
        for (int c = 0; c < 3; c++) d[c] = (uint8_t)(d[c] * (1.0f - f.cover));
    }
    for (int i = 0; i < SPLASH_PIECES; i++) vdash_splash_piece(rgba, bw, bh, &f.piece[i]);
    if (f.line_alpha > 0.0f) {
        VdashRgb c = { kSplashLineRgb[0], kSplashLineRgb[1], kSplashLineRgb[2] };
        for (int y = (int)f.line_y; y < (int)(f.line_y + f.line_h); y++)
            for (int x = (int)f.line_x; x < (int)(f.line_x + f.line_w); x++)
                vdash_px(rgba, bw, bh, x, y, c, (int)(255.0f * f.line_alpha));
    }
}

/*
 * The credits page. Laid out like the approved mockup (credits-page-mockup.png
 * on tank): the title on the label line, the disclaimer under it, then at the
 * bottom the support line and the version over a thin rule, and the two logos
 * with their websites under them. The small views keep the same edges as the
 * other pages (the cockpit's rounded corner).
 */
static const VdashRgb kVdashSoft = { 120, 125, 135 };   /* small print */

static inline const char* const* vdash_credits_text(void) {
    static const char* const kText[] = {
        "A PRODUCT OF VAG AUTO TECH & GLEN ON CARS",
        "DISCLAIMER",
        "You install and use this software at your own risk. VAG Auto Tech & Glen On Cars accept no liability for "
        "any damage, loss of function or loss of warranty. Not made or approved by Volkswagen AG.",
        "For support, DM GlenOnCars on Facebook",
        "https://vagautotech.co.za",
        "https://glenoncars.com",
    };
    return kText;
}

/* Draws text word-wrapped to width from cap-top y, line step apart; returns the y after the last line. */
static inline int vdash_wrap(uint8_t* rgba, int bw, int bh, const VdashFont* f, int x, int y, int width, int step,
                             const char* text, VdashRgb c) {
    char line[160] = "";
    const char* p = text;
    while (*p) {
        while (*p == ' ') p++;
        const char* e = p;
        while (*e && *e != ' ') e++;
        char word[64];
        size_t n = (size_t)(e - p) < sizeof(word) - 1 ? (size_t)(e - p) : sizeof(word) - 1;
        memcpy(word, p, n);
        word[n] = '\0';
        char next[160];
        snprintf(next, sizeof(next), "%s%s%s", line, line[0] ? " " : "", word);
        if (line[0] && vdash_text_w(f, next, 0) > width) {
            vdash_text(rgba, bw, bh, f, x, y, line, c, 0);
            y += step;
            snprintf(line, sizeof(line), "%s", word);
        } else {
            snprintf(line, sizeof(line), "%s", next);
        }
        p = e;
    }
    if (line[0]) {
        vdash_text(rgba, bw, bh, f, x, y, line, c, 0);
        y += step;
    }
    return y;
}

/* Lays a straight-alpha RGBA picture at x, y. */
static inline void vdash_art(uint8_t* rgba, int bw, int bh, const unsigned char* art, int aw, int ah, int x0,
                             int y0) {
    for (int y = 0; y < ah; y++)
        for (int x = 0; x < aw; x++) {
            const unsigned char* p = art + (y * aw + x) * 4;
            VdashRgb c = { p[0], p[1], p[2] };
            vdash_px(rgba, bw, bh, x0 + x, y0 + y, c, p[3]);
        }
}

static inline void vdash_render_credits(const VdashState* s, int idx, uint8_t* rgba, int bw, int bh) {
    const char* const* t = vdash_credits_text();
    int small = bw < VDASH_SMALL_W;
    VdashGlass L = vdash_layout(bw, bh, VDASH_PLAIN, "", "", 0, vdash_visible_count(s));
    int x = L.text_x, inner = L.right - L.text_x;
    /* The title: the largest of 14, 13 and 12 px that fits on one line. */
    static const VdashFont* const kTitle[3] = { &kVdashCR14, &kVdashCR13, &kVdashCR12 };
    const VdashFont* tf = kTitle[2];
    for (int i = 0; i < 3; i++)
        if (vdash_text_w(kTitle[i], t[0], 2) <= inner) { tf = kTitle[i]; break; }
    vdash_text(rgba, bw, bh, tf, x, L.label_y, t[0], kVdashGrey, 2);
    int y = vdash_sy(104, bh) + L.top;
    vdash_text(rgba, bw, bh, &kVdashCR11, x, y, t[1], kVdashSoft, 2);
    const VdashFont* df = small ? &kVdashCR11 : &kVdashCR12;
    vdash_wrap(rgba, bw, bh, df, x, y + 18, inner, df->px + 3, t[2], kVdashWhite);
    /* From the bottom up: websites, logos, rule, support and version. */
    const VdashFont* uf = small ? &kVdashCR12 : &kVdashCR13;
    const unsigned char* va = small ? kCREDITS_VAG_SMALL : kCREDITS_VAG_LARGE;
    const unsigned char* ga = small ? kCREDITS_GOC_SMALL : kCREDITS_GOC_LARGE;
    int vw = small ? CREDITS_VAG_SMALL_W : CREDITS_VAG_LARGE_W, vh = small ? CREDITS_VAG_SMALL_H : CREDITS_VAG_LARGE_H;
    int gw = small ? CREDITS_GOC_SMALL_W : CREDITS_GOC_LARGE_W, gh = small ? CREDITS_GOC_SMALL_H : CREDITS_GOC_LARGE_H;
    int url_y = bh - 18 - uf->cap;
    int logo_y = url_y - 9 - vh;
    vdash_art(rgba, bw, bh, va, vw, vh, x, logo_y);
    vdash_art(rgba, bw, bh, ga, gw, gh, L.right - gw, logo_y + (vh - gh) / 2);
    int uw = vdash_text_w(uf, t[4], 0);
    vdash_text(rgba, bw, bh, uf, cluster_clamp(x + (vw - uw) / 2, x, L.right - uw), url_y, t[4], kVdashText, 0);
    uw = vdash_text_w(uf, t[5], 0);
    vdash_text(rgba, bw, bh, uf, cluster_clamp(L.right - gw + (gw - uw) / 2, x, L.right - uw), url_y, t[5],
               kVdashText, 0);
    int rule_y = logo_y - 10;
    vdash_fill(rgba, bw, bh, x, rule_y, inner, 1, kVdashRule);
    int small_y = rule_y - 7 - kVdashCR11.cap;
    vdash_text(rgba, bw, bh, &kVdashCR11, x, small_y, t[3], kVdashSoft, 0);
    vdash_text_at(rgba, bw, bh, &kVdashCR11, L.right, small_y, "V" VDASH_VERSION, kVdashSoft, 0, VDASH_ALIGN_RIGHT);
    vdash_marks(s, &L, rgba, bw, bh, idx);
}

/* Renders the current page into rgba (bw x bh). */
static inline void vdash_render(const VdashState* s, uint8_t* rgba, int bw, int bh) {
    vdash_background(rgba, bw, bh);
    if (vdash_visible_count(s) <= 0) return;
    int idx = vdash_page_index(s);
    const VdashPage* pg = &s->pages[idx];
    /* The credits page has both logos in full; the faint corner icon would sit on its title. */
    if (pg->style != VDASH_CREDITS) vdash_logo(rgba, bw, bh);
    switch (pg->style) {
    case VDASH_FUEL:
    case VDASH_TEMP:
    case VDASH_BATTERY: vdash_render_single(s, idx, rgba, bw, bh); return;
    case VDASH_MIX: vdash_render_mix(s, idx, rgba, bw, bh); return;
    case VDASH_OVERVIEW: vdash_render_overview(s, idx, rgba, bw, bh); return;
    case VDASH_CREDITS: vdash_render_credits(s, idx, rgba, bw, bh); return;
    default: break;
    }
    char val[24];
    int known = vdash_format_page(s, idx, val, sizeof(val));
    const char* unit = known ? pg->unit : "";
    VdashGlass L = vdash_layout(bw, bh, VDASH_PLAIN, val, unit, 0, vdash_visible_count(s));
    vdash_head(s, &L, rgba, bw, bh, pg->label, idx, val, unit, known ? kVdashWhite : kVdashGrey, kVdashGrey);
}

#ifndef COCKPIT_UI_NO_GL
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
        vdash_pages_changed(VDASH_PAGES_PATH, now_us);
        fprintf(stderr, "vehlog-dash: %d instrument pages (%d on the roller) from %s\n", g_vdash.page_count,
                vdash_visible_count(&g_vdash), VDASH_PAGES_PATH);
    } else if (vdash_pages_changed(VDASH_PAGES_PATH, now_us)) {
        /* Values and the roller position live outside the pages, so only the pages reload. */
        vdash_load_pages(&g_vdash, VDASH_PAGES_PATH);
        last_page = -1;
        fprintf(stderr, "vehlog-dash: pages changed, %d (%d on the roller)\n", g_vdash.page_count,
                vdash_visible_count(&g_vdash));
    }
    vdash_poll(&g_vdash, now_us);
    vdash_poll_peek(&g_vdash, VDASH_PEEK_PATH);
    if (cluster_view_poll(&g_cluster_view, now_us) || last_view == -1) {
        static const char* kViewName[CLUSTER_VIEW_COUNT] = { "large", "classic", "sport" };
        ClusterRect r = g_cluster_view.rect[g_cluster_view.view];
        fprintf(stderr, "vehlog-dash: cockpit view %s (from %s), area %d,%d,%d,%d\n",
                kViewName[g_cluster_view.view], CLUSTER_VIEW_PATH, r.left, r.top, r.right, r.bottom);
    }
    /* The splash: decided once per start of this program, shown once per boot. */
    static uint64_t splash_start_us = 0;
    static int splash_state = -1; /* -1 undecided, 1 showing, 0 done or off */
    if (splash_state < 0) {
        struct stat st;
        splash_state = stat(VDASH_SPLASH_MARKER, &st) != 0 && !vdash_splash_off(VDASH_SPLASH_CONF);
        if (splash_state) {
            FILE* m = fopen(VDASH_SPLASH_MARKER, "w");
            if (m) fclose(m);
            splash_start_us = now_us;
            fprintf(stderr, "vehlog-dash: start-up splash, first menu after this boot\n");
        }
    }
    uint64_t splash_el = now_us - splash_start_us;
    int splash_on = splash_state && vdash_splash_running(splash_el);
    if (splash_state && !splash_on) {
        splash_state = 0;
        last_page = -1; /* draw the page without it */
    }
    int page = vdash_page_index(&g_vdash);
    if (!splash_on && page == last_page && g_vdash.counter == last_ctr && g_cluster_view.view == last_view &&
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
    if (splash_on) vdash_splash(rgba, bw, bh, splash_el);
    vdash_blit(win_w, win_h, vis.left, vis.top, bw, bh, rgba);
    return 1;
}
#endif /* COCKPIT_UI_NO_GL */

#endif /* VEHLOG_DASH_H */
