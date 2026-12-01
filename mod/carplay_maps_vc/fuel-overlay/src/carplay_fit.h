/*
 * carplay_fit.h - places the 800x480 CarPlay mirror inside the visible part
 * of the cockpit map window: the full height of that part, the width that
 * keeps the phone's shape, centred, black on both sides. Nothing of the
 * phone picture is cut off and nothing is drawn over it.
 *
 * mirror_layout=off in /mnt/persist/fueloverlay.conf leaves upstream's own
 * placement untouched.
 *
 * License: GPL-3.0-or-later.
 */
#ifndef CARPLAY_FIT_H
#define CARPLAY_FIT_H

#include "cluster_view.h"

struct CarplayFitState {
    int loaded;
    int enabled;
    int log_key;
};

static CarplayFitState g_carplay_fit;

static inline void carplay_fit_load(CarplayFitState* s, const char* path) {
    s->loaded = 1;
    s->enabled = 1;
    s->log_key = -1;
    FILE* f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "mirror_layout=", 14) == 0) {
            const char* v = line + 14;
            s->enabled = !(strncmp(v, "off", 3) == 0 || v[0] == '0');
        }
    }
    fclose(f);
}

/*
 * Fills opengl_gpu.cc's TRIANGLE_FAN quad (BL, BR, TR, TL) and its texture
 * coordinates. Returns 0 (and changes nothing) for frames it does not handle.
 */
static inline int carplay_fit_compute(const ClusterRect* vis, int src_w, int src_h, int win_w, int win_h,
                                      float* verts_xyz_4, float* uvs_4) {
    if (src_w <= 0 || src_h <= 0 || src_w > 800 || win_w <= 0 || win_h <= 0) return 0;
    float vis_w = (float)(vis->right - vis->left);
    float vis_h = (float)(vis->bottom - vis->top);
    if (vis_w < 50.0f || vis_h < 50.0f) return 0;

    float aspect = (float)src_w / (float)src_h;
    float out_h = vis_h;
    float out_w = out_h * aspect;
    if (out_w > vis_w) {
        /* Only when the visible part is narrower than the phone's shape. */
        out_w = vis_w;
        out_h = out_w / aspect;
    }
    float x = (float)vis->left + (vis_w - out_w) * 0.5f;
    float y = (float)vis->top + (vis_h - out_h) * 0.5f;

    float x0 = 2.0f * x / (float)win_w - 1.0f;
    float x1 = 2.0f * (x + out_w) / (float)win_w - 1.0f;
    float y_top = 1.0f - 2.0f * y / (float)win_h;
    float y_bot = 1.0f - 2.0f * (y + out_h) / (float)win_h;

    verts_xyz_4[0] = x0; verts_xyz_4[1]  = y_bot; verts_xyz_4[2]  = 0.0f;
    verts_xyz_4[3] = x1; verts_xyz_4[4]  = y_bot; verts_xyz_4[5]  = 0.0f;
    verts_xyz_4[6] = x1; verts_xyz_4[7]  = y_top; verts_xyz_4[8]  = 0.0f;
    verts_xyz_4[9] = x0; verts_xyz_4[10] = y_top; verts_xyz_4[11] = 0.0f;

    uvs_4[0] = 0.0f; uvs_4[1] = 1.0f;
    uvs_4[2] = 1.0f; uvs_4[3] = 1.0f;
    uvs_4[4] = 1.0f; uvs_4[5] = 0.0f;
    uvs_4[6] = 0.0f; uvs_4[7] = 0.0f;
    return 1;
}

static inline void carplay_fit_adjust_quad(int src_w, int src_h, int win_w, int win_h,
                                           float* verts_xyz_4, float* uvs_4, uint64_t now_us) {
    if (!g_carplay_fit.loaded) carplay_fit_load(&g_carplay_fit, CLUSTER_VIEW_CONF_PATH);
    if (!g_carplay_fit.enabled) return;
    cluster_view_poll(&g_cluster_view, now_us);
    ClusterRect vis = cluster_visible_rect(&g_cluster_view, win_w, win_h);
    int ok = carplay_fit_compute(&vis, src_w, src_h, win_w, win_h, verts_xyz_4, uvs_4);
    /* One log line per change of frame size, window or view. */
    int key = ((src_w * 7 + src_h * 13 + win_w * 17 + win_h * 19) * 4 + g_cluster_view.view) * 2 + ok;
    if (key != g_carplay_fit.log_key) {
        g_carplay_fit.log_key = key;
        fprintf(stderr, "carplay_fit: %dx%d frame, %dx%d window, view %d, visible %d,%d..%d,%d: %s x %.0f..%.0f y %.0f..%.0f\n",
                src_w, src_h, win_w, win_h, g_cluster_view.view, vis.left, vis.top, vis.right, vis.bottom,
                ok ? "drawn at" : "not handled, upstream placement",
                (verts_xyz_4[0] + 1.0f) * win_w * 0.5f, (verts_xyz_4[3] + 1.0f) * win_w * 0.5f,
                (1.0f - verts_xyz_4[7]) * win_h * 0.5f, (1.0f - verts_xyz_4[1]) * win_h * 0.5f);
    }
}

#endif /* CARPLAY_FIT_H */
