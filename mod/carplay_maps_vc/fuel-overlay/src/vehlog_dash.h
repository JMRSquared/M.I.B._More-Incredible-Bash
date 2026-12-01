/*
 * vehlog_dash.h - the vehicle screen shown on the cockpit by vehlog-dash.
 *
 * It lists raw values exactly as VehLog (VEHLOG.jar) reads them from the car,
 * one cell per candidate, with no unit conversion and no estimate. A value
 * the car has not sent (or that VehLog has not refreshed for 10 s) is "-".
 * The driver tells which candidate matches the cockpit; that one is kept.
 *
 * Reads /tmp/vehlog_telemetry ("key=value ... ctr=N", "na" = not received).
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

/* How a raw value is printed: as an integer, or tenths as "12.3". */
enum VdashFormat { VDASH_INT = 0, VDASH_X10 = 1 };

struct VdashItem {
    const char* key;    /* key in /tmp/vehlog_telemetry */
    const char* label;  /* shown above the value */
    VdashFormat fmt;
};

/* Order on screen, row by row. */
static const VdashItem kVdashItems[] = {
    { "f1",       "FUEL 1",    VDASH_INT },  /* DSICarKombi BCTankLevel1.tankLevelValue */
    { "f2",       "FUEL 2",    VDASH_INT },  /* DSICarKombi BCTankLevel2.tankLevelValue */
    { "f3",       "FUEL 3",    VDASH_INT },  /* DSICarKombi BCRefuelVolume1.refuelVolumeValue */
    { "f4",       "FUEL 4",    VDASH_INT },  /* DSICarKombi BCRefuelVolume2.refuelVolumeValue */
    { "o1_x10",   "OIL 1",     VDASH_X10 },  /* DSICarKombi BCOilTemperatureValue.temperatureValue */
    { "o2",       "OIL 2",     VDASH_INT },  /* DynamicVehicleInfoMidFrequent.gearboxOilTemperature */
    { "o3",       "OIL 3",     VDASH_INT },  /* OilLevelData.level */
    { "c1_x10",   "COOLANT 1", VDASH_X10 },  /* DSICarKombi BCCoolantTemperature.temperatureValue */
    { "batt_v10", "BATTERY",   VDASH_X10 },  /* DynamicVehicleInfoMidFrequent.batteryVoltage, volts */
};
enum { VDASH_COUNT = (int)(sizeof(kVdashItems) / sizeof(kVdashItems[0])) };

struct VdashState {
    int known[VDASH_COUNT];
    int value[VDASH_COUNT];
    long counter;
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

static inline void vdash_init(VdashState* s) {
    memset(s, 0, sizeof(*s));
    s->counter = -1;
}

/* Parses one telemetry line into s; returns 1 when it carried a ctr. */
static inline int vdash_parse_line(const char* line, VdashState* s, long* out_ctr) {
    if (!line || !strchr(line, '\n')) return 0;
    int known[VDASH_COUNT];
    int value[VDASH_COUNT];
    for (int i = 0; i < VDASH_COUNT; i++) { known[i] = 0; value[i] = 0; }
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
        } else {
            for (int i = 0; i < VDASH_COUNT; i++) {
                if (strlen(kVdashItems[i].key) == kl && strncmp(p, kVdashItems[i].key, kl) == 0) {
                    if (!is_na) { known[i] = 1; value[i] = (int)strtol(v, NULL, 10); }
                    break;
                }
            }
        }
        p = sp ? sp : p + strlen(p);
    }
    if (ctr < 0) return 0;
    memcpy(s->known, known, sizeof(known));
    memcpy(s->value, value, sizeof(value));
    *out_ctr = ctr;
    return 1;
}

/* Reads the telemetry file at most every 300 ms; stale data becomes unknown. */
static inline void vdash_poll(VdashState* s, uint64_t now_us) {
    if (s->last_read_us != 0 && now_us - s->last_read_us < 300000ULL) return;
    s->last_read_us = now_us;
    FILE* f = fopen(VDASH_TELEMETRY_PATH, "r");
    if (f) {
        char buf[512];
        long ctr = -1;
        if (fgets(buf, sizeof(buf), f) && vdash_parse_line(buf, s, &ctr) && ctr != s->counter) {
            s->counter = ctr;
            s->last_change_us = now_us;
        }
        fclose(f);
    }
    if (s->counter < 0 || now_us - s->last_change_us > 10000000ULL) {
        for (int i = 0; i < VDASH_COUNT; i++) s->known[i] = 0;
    }
}

static inline void vdash_format(const VdashState* s, int i, char* out, size_t n) {
    if (!s->known[i]) { snprintf(out, n, "-"); return; }
    int v = s->value[i];
    if (kVdashItems[i].fmt == VDASH_X10) {
        int a = v < 0 ? -v : v;
        snprintf(out, n, "%s%d.%d", v < 0 ? "-" : "", a / 10, a % 10);
    } else {
        snprintf(out, n, "%d", v);
    }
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
        case ',': return G_COM;
        default:  return G_SP;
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
#endif

static inline int vdash_text_w(const char* str, int scale) {
    int n = (int)strlen(str);
    return n > 0 ? n * 6 * scale - scale : 0;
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

/*
 * Lays the cells out as a grid inside the visible rectangle: 3 columns,
 * as many rows as needed, the value as large as the cell allows.
 * Returns the cell value scale (also used by the tests).
 */
static inline int vdash_layout(int vis_w, int vis_h, int* cols, int* rows, int* cell_w, int* cell_h) {
    *cols = 3;
    *rows = (VDASH_COUNT + *cols - 1) / *cols;
    *cell_w = vis_w / *cols;
    *cell_h = vis_h / *rows;
    /* Up to 6 characters across a cell, value + 2x label height down a cell. */
    int by_w = (*cell_w - 16) / (6 * 6);
    int by_h = (*cell_h - 14 - 8 - 8) / 7;
    int scale = by_w < by_h ? by_w : by_h;
    return cluster_clamp(scale, 2, 6);
}

#ifndef FUEL_OVERLAY_NO_GL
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

/* Draws one complete frame: black window, cells inside the visible rectangle. */
static inline void vdash_draw(int win_w, int win_h, uint64_t now_us) {
    if (win_w <= 0 || win_h <= 0) return;
    vdash_poll(&g_vdash, now_us);
    cluster_view_poll(&g_cluster_view, now_us);
    vdash_init_gl(&g_vdash);

    glViewport(0, 0, win_w, win_h);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ClusterRect vis = cluster_visible_rect(&g_cluster_view, win_w, win_h);
    int bw = cluster_clamp(vis.right - vis.left, 1, 1440);
    int bh = cluster_clamp(vis.bottom - vis.top, 1, 480);
    static uint8_t rgba[1440 * 480 * 4];
    memset(rgba, 0, (size_t)bw * (size_t)bh * 4);
    for (int i = 0; i < bw * bh; i++) rgba[i * 4 + 3] = 255;

    int cols, rows, cell_w, cell_h;
    int scale = vdash_layout(bw, bh, &cols, &rows, &cell_w, &cell_h);
    int block_h = 14 + 8 + 7 * scale;
    for (int i = 0; i < VDASH_COUNT; i++) {
        int cx = (i % cols) * cell_w + 8;
        int cy = (i / cols) * cell_h + (cell_h - block_h) / 2;
        char val[16];
        vdash_format(&g_vdash, i, val, sizeof(val));
        vdash_draw_str(rgba, bw, bh, cx, cy, 2, kVdashItems[i].label, 125, 135, 150);
        if (g_vdash.known[i]) vdash_draw_str(rgba, bw, bh, cx, cy + 22, scale, val, 255, 255, 255);
        else vdash_draw_str(rgba, bw, bh, cx, cy + 22, scale, val, 110, 118, 130);
    }
    vdash_blit(win_w, win_h, vis.left, vis.top, bw, bh, rgba);
}
#endif /* FUEL_OVERLAY_NO_GL */

#endif /* VEHLOG_DASH_H */
