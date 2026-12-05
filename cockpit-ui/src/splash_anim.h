/*
 * splash_anim.h - the start-up splash's animation, shared by the CarPlay
 * player (splash.h, drawn with OpenGL) and the cockpit UI (vehlog_dash.h,
 * drawn into a buffer), so both play the same thing:
 *
 *   0    - 0.75 s  the VAG Auto Tech logo slides in from the left and fades
 *                  up, Glen on Cars follows from the right
 *   0.6  - 0.95 s  a thin blue line grows between them
 *   0.9  - 1.65 s  a soft light sweeps across each logo in turn
 *   1.3  - 1.8 s   the websites fade in under their logos
 *   2.6  - 3.0 s   everything fades into the map or the page
 *
 * splash_frame() gives, for a time and a visible area, where each piece goes
 * and how strongly it shows. No drawing, no car classes: the host test runs it.
 * Pieces come from splash_art.h (LARGE for the large view, SMALL otherwise).
 * License: GPL-3.0-or-later.
 */
#ifndef SPLASH_ANIM_H
#define SPLASH_ANIM_H

#include <stdint.h>
#include "splash_art.h"

#define SPLASH_ANIM_HOLD_US 2600000ULL
#define SPLASH_ANIM_FADE_US 400000ULL
#define SPLASH_ANIM_TOTAL_US (SPLASH_ANIM_HOLD_US + SPLASH_ANIM_FADE_US)
#define SPLASH_ANIM_SMALL_W 600
#define SPLASH_ANIM_SLIDE 40.0f

enum { SPLASH_PIECE_VAG = 0, SPLASH_PIECE_GOC, SPLASH_PIECE_UVAG, SPLASH_PIECE_UGOC, SPLASH_PIECES };

struct SplashPiece {
    const unsigned char* art;   /* straight-alpha RGBA */
    int aw, ah;                 /* the art's size */
    float x, y, w, h;           /* where it goes, in the visible area's pixels */
    float alpha;                /* 0..1 */
    float shine;                /* where the light band is, 0..1 across; < 0: none */
};

struct SplashFrame {
    float cover;                /* the black behind it all, 0..1 */
    SplashPiece piece[SPLASH_PIECES];
    float line_x, line_y, line_w, line_h, line_alpha;  /* the blue line between the logos */
};

/* The blue line's colour. */
static const unsigned char kSplashLineRgb[3] = { 60, 110, 230 };

static inline float splash_ease(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

/* 0 before a, 1 after b, smooth in between (seconds). */
static inline float splash_ramp(float t, float a, float b) { return splash_ease((t - a) / (b - a)); }

/* The light band across a logo: from 0 to 1 over [a, b] seconds, < 0 outside. */
static inline float splash_sweep(float t, float a, float b) {
    return t <= a || t >= b ? -1.0f : splash_ramp(t, a, b);
}

/*
 * How strongly the band lights a logo pixel at u, v (0..1 across and down)
 * when the band is at pos: a slanted stripe, 60 art pixels wide, up to 0.6.
 */
static inline float splash_shine_at(float u, float v, float pos, int aw, int ah) {
    if (pos < 0.0f) return 0.0f;
    float centre = -0.3f + 1.6f * pos + 0.4f * (float)ah / (float)aw * (1.0f - 2.0f * v);
    float d = (u - centre) * (float)aw / 30.0f;
    d = d < 0.0f ? -d : d;
    return d >= 1.0f ? 0.0f : 0.6f * (1.0f - d);
}

/* The splash at el microseconds in a vw x vh visible area. */
static inline void splash_frame(uint64_t el, int vw, int vh, SplashFrame* f) {
    float t = (float)((double)el / 1000000.0);
    int small = vw < SPLASH_ANIM_SMALL_W;
    static const unsigned char* const kArt[2][SPLASH_PIECES] = {
        { kSPLASH_VAG_LARGE, kSPLASH_GOC_LARGE, kSPLASH_UVAG_LARGE, kSPLASH_UGOC_LARGE },
        { kSPLASH_VAG_SMALL, kSPLASH_GOC_SMALL, kSPLASH_UVAG_SMALL, kSPLASH_UGOC_SMALL } };
    static const int kSize[2][SPLASH_PIECES][2] = {
        { { SPLASH_VAG_LARGE_W, SPLASH_VAG_LARGE_H }, { SPLASH_GOC_LARGE_W, SPLASH_GOC_LARGE_H },
          { SPLASH_UVAG_LARGE_W, SPLASH_UVAG_LARGE_H }, { SPLASH_UGOC_LARGE_W, SPLASH_UGOC_LARGE_H } },
        { { SPLASH_VAG_SMALL_W, SPLASH_VAG_SMALL_H }, { SPLASH_GOC_SMALL_W, SPLASH_GOC_SMALL_H },
          { SPLASH_UVAG_SMALL_W, SPLASH_UVAG_SMALL_H }, { SPLASH_UGOC_SMALL_W, SPLASH_UGOC_SMALL_H } } };
    float out = t * 1000000.0f > (float)SPLASH_ANIM_HOLD_US
                    ? 1.0f - splash_ramp(t, SPLASH_ANIM_HOLD_US / 1e6f, SPLASH_ANIM_TOTAL_US / 1e6f)
                    : 1.0f;
    f->cover = out;
    /* Both logos side by side with the gap between them; smaller if the area is narrow. */
    float gap = small ? 26.0f : 44.0f;
    float k = 1.0f;
    float total = (float)kSize[small][0][0] + gap + (float)kSize[small][1][0];
    if (total > (float)vw - 40.0f && total > 0.0f) k = ((float)vw - 40.0f) / total;
    if (k < 0.1f) k = 0.1f;
    gap *= k;
    float vag_w = kSize[small][0][0] * k, vag_h = kSize[small][0][1] * k;
    float goc_w = kSize[small][1][0] * k, goc_h = kSize[small][1][1] * k;
    float x0 = ((float)vw - (vag_w + gap + goc_w)) / 2.0f;
    float cy = (float)vh / 2.0f - 14.0f;
    float a1 = splash_ramp(t, 0.0f, 0.6f), a2 = splash_ramp(t, 0.15f, 0.75f), a3 = splash_ramp(t, 1.3f, 1.8f);
    for (int i = 0; i < SPLASH_PIECES; i++) {
        SplashPiece* p = &f->piece[i];
        p->art = kArt[small][i];
        p->aw = kSize[small][i][0];
        p->ah = kSize[small][i][1];
        p->w = p->aw * k;
        p->h = p->ah * k;
        p->shine = -1.0f;
    }
    SplashPiece* v = &f->piece[SPLASH_PIECE_VAG];
    v->x = x0 - SPLASH_ANIM_SLIDE * (1.0f - a1);
    v->y = cy - vag_h / 2.0f;
    v->alpha = a1 * out;
    v->shine = splash_sweep(t, 0.9f, 1.5f);
    SplashPiece* g = &f->piece[SPLASH_PIECE_GOC];
    g->x = x0 + vag_w + gap + SPLASH_ANIM_SLIDE * (1.0f - a2);
    g->y = cy - goc_h / 2.0f;
    g->alpha = a2 * out;
    g->shine = splash_sweep(t, 1.05f, 1.65f);
    float url_y = cy + vag_h / 2.0f + 16.0f * k;
    SplashPiece* uv = &f->piece[SPLASH_PIECE_UVAG];
    uv->x = x0 + (vag_w - uv->w) / 2.0f;
    uv->y = url_y;
    uv->alpha = a3 * out;
    SplashPiece* ug = &f->piece[SPLASH_PIECE_UGOC];
    ug->x = x0 + vag_w + gap + (goc_w - ug->w) / 2.0f;
    ug->y = url_y;
    ug->alpha = a3 * out;
    float len = splash_ramp(t, 0.6f, 0.95f) * vag_h * 0.9f;
    f->line_w = 2.0f;
    f->line_x = x0 + vag_w + gap / 2.0f - 1.0f;
    f->line_h = len;
    f->line_y = cy - len / 2.0f;
    f->line_alpha = len > 1.0f ? out : 0.0f;
}

#endif /* SPLASH_ANIM_H */
