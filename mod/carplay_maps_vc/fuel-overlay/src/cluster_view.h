/*
 * cluster_view.h - the part of the 1440x455 cockpit map window that the
 * driver can actually see, per cockpit view. Shared by the CarPlay player
 * (carplay_fit.h) and the vehicle screen (vehlog_dash.h).
 *
 * The cockpit draws its own panels (car status, dials, top and bottom bars)
 * over the map window, and which parts it covers depends on the view chosen
 * with the steering wheel VIEW button. VEHLOG.jar keeps it in
 * /mnt/persist/clustermap_view: the cockpit reports large map on or off with
 * each press (TelemetryExtra.cockpitPresentation); sport or classic comes
 * from GEM or from holding OK while the instrument menu shows.
 *
 * Rectangles are left,top,right,bottom in window pixels, measured from photos
 * of an Audi RS3 8V2 (MHI2_ER_AU37x_P5169) cockpit. Override them in
 * /mnt/persist/fueloverlay.conf with large_rect=, classic_rect=, sport_rect=.
 *
 * License: GPL-3.0-or-later.
 */
#ifndef CLUSTER_VIEW_H
#define CLUSTER_VIEW_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef CLUSTER_VIEW_CONF_PATH
#define CLUSTER_VIEW_CONF_PATH "/mnt/persist/fueloverlay.conf"
#endif

#ifndef CLUSTER_VIEW_PATH
#define CLUSTER_VIEW_PATH "/mnt/persist/clustermap_view"
#endif

enum ClusterView {
    CLUSTER_VIEW_LARGE = 0,
    CLUSTER_VIEW_CLASSIC = 1,
    CLUSTER_VIEW_SPORT = 2,
    CLUSTER_VIEW_COUNT = 3
};

struct ClusterRect {
    int left, top, right, bottom;
};

struct ClusterViewState {
    int loaded;
    int view;
    uint64_t last_check_us;
    ClusterRect rect[CLUSTER_VIEW_COUNT];
};

static ClusterViewState g_cluster_view;

static inline int cluster_clamp(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline ClusterRect cluster_rect_make(int l, int t, int r, int b) {
    ClusterRect c;
    c.left = l; c.top = t; c.right = r; c.bottom = b;
    return c;
}

static inline void cluster_view_defaults(ClusterViewState* s) {
    /* Large view (small dials in the corners): measured, IMG_1112/1114. */
    s->rect[CLUSTER_VIEW_LARGE] = cluster_rect_make(354, 76, 1087, 384);
    /* Sport view (large centre rev counter): the box left of it. Right edge
     * stops before the rev counter (about x 477 at its widest, IMG_1231-1233);
     * left edge clear of the display's cut corners; bottom above the street
     * name box (about y 385). */
    s->rect[CLUSTER_VIEW_SPORT] = cluster_rect_make(60, 72, 470, 380);
    /* Classic view: not measured yet; the centre between the two dials. */
    s->rect[CLUSTER_VIEW_CLASSIC] = cluster_rect_make(480, 70, 960, 370);
}

static inline int cluster_parse_rect(const char* val, ClusterRect* out) {
    int l = 0, t = 0, r = 0, b = 0;
    if (sscanf(val, "%d,%d,%d,%d", &l, &t, &r, &b) != 4) return 0;
    l = cluster_clamp(l, 0, 1920);
    r = cluster_clamp(r, 0, 1920);
    t = cluster_clamp(t, 0, 1080);
    b = cluster_clamp(b, 0, 1080);
    if (r - l < 100 || b - t < 80) return 0;
    *out = cluster_rect_make(l, t, r, b);
    return 1;
}

static inline void cluster_view_load(ClusterViewState* s, const char* path) {
    cluster_view_defaults(s);
    FILE* f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char* eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char* val = eq + 1;
        if (strcmp(line, "large_rect") == 0) cluster_parse_rect(val, &s->rect[CLUSTER_VIEW_LARGE]);
        else if (strcmp(line, "classic_rect") == 0) cluster_parse_rect(val, &s->rect[CLUSTER_VIEW_CLASSIC]);
        else if (strcmp(line, "sport_rect") == 0) cluster_parse_rect(val, &s->rect[CLUSTER_VIEW_SPORT]);
    }
    fclose(f);
}

static inline int cluster_parse_view(const char* buf) {
    if (strncmp(buf, "classic", 7) == 0) return CLUSTER_VIEW_CLASSIC;
    if (strncmp(buf, "sport", 5) == 0) return CLUSTER_VIEW_SPORT;
    return CLUSTER_VIEW_LARGE;
}

/* Reads the view file at most once a second; returns 1 when the view changed. */
static inline int cluster_view_poll(ClusterViewState* s, uint64_t now_us) {
    if (!s->loaded) {
        s->loaded = 1;
        cluster_view_load(s, CLUSTER_VIEW_CONF_PATH);
        s->last_check_us = 0;
    }
    if (s->last_check_us != 0 && now_us - s->last_check_us < 1000000ULL) return 0;
    s->last_check_us = now_us;
    FILE* f = fopen(CLUSTER_VIEW_PATH, "r");
    int view = CLUSTER_VIEW_LARGE;
    if (f) {
        char buf[32];
        if (fgets(buf, sizeof(buf), f)) view = cluster_parse_view(buf);
        fclose(f);
    }
    if (view == s->view) return 0;
    s->view = view;
    return 1;
}

/* The visible rectangle for the current view, clipped to the window. */
static inline ClusterRect cluster_visible_rect(const ClusterViewState* s, int win_w, int win_h) {
    ClusterRect r = s->rect[s->view];
    r.left = cluster_clamp(r.left, 0, win_w - 1);
    r.right = cluster_clamp(r.right, r.left + 1, win_w);
    r.top = cluster_clamp(r.top, 0, win_h - 1);
    r.bottom = cluster_clamp(r.bottom, r.top + 1, win_h);
    return r;
}

#endif /* CLUSTER_VIEW_H */
