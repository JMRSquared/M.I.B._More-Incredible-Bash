#define FUEL_OVERLAY_NO_GL
#define CLUSTER_VIEW_CONF_PATH "/tmp/test_cluster_fueloverlay.conf"
#define CLUSTER_VIEW_PATH      "/tmp/test_cluster_view"
#define VDASH_TELEMETRY_PATH   "/tmp/test_cluster_telemetry"

#include "../src/carplay_fit.h"
#include "../src/vehlog_dash.h"
#include <assert.h>
#include <math.h>
#include <unistd.h>

static void write_file(const char* path, const char* content) {
    FILE* f = fopen(path, "w");
    assert(f != NULL);
    fputs(content, f);
    fclose(f);
}

static float px_x(float ndc, int w) { return (ndc + 1.0f) * (float)w * 0.5f; }
static float px_y(float ndc, int h) { return (1.0f - ndc) * (float)h * 0.5f; }

int main() {
    unlink(CLUSTER_VIEW_CONF_PATH);
    unlink(CLUSTER_VIEW_PATH);
    unlink(VDASH_TELEMETRY_PATH);

    /* 1. CarPlay fills the visible height exactly, keeps 800:480, is centred, nothing cropped. */
    ClusterViewState v;
    memset(&v, 0, sizeof(v));
    cluster_view_poll(&v, 1000000ULL);
    assert(v.view == CLUSTER_VIEW_LARGE);
    ClusterRect vis = cluster_visible_rect(&v, 1440, 455);
    assert(vis.left == 354 && vis.top == 76 && vis.right == 1087 && vis.bottom == 384);
    float verts[12], uvs[8];
    assert(carplay_fit_compute(&vis, 800, 480, 1440, 455, verts, uvs) == 1);
    float top = px_y(verts[7], 455), bottom = px_y(verts[1], 455);
    float left = px_x(verts[0], 1440), right = px_x(verts[3], 1440);
    assert(fabsf(top - 76.0f) < 0.5f && fabsf(bottom - 384.0f) < 0.5f);
    assert(fabsf((right - left) / (bottom - top) - 800.0f / 480.0f) < 0.01f);
    assert(fabsf((left + right) * 0.5f - (354.0f + 1087.0f) * 0.5f) < 0.5f);
    assert(uvs[0] == 0.0f && uvs[2] == 1.0f && uvs[5] == 0.0f && uvs[1] == 1.0f);

    /* 2. A narrow visible part (sport view box) limits the width instead; still nothing cropped. */
    write_file(CLUSTER_VIEW_PATH, "sport\n");
    assert(cluster_view_poll(&v, 3000000ULL) == 1);
    vis = cluster_visible_rect(&v, 1440, 455);
    assert(vis.left == 25 && vis.right == 512);
    assert(carplay_fit_compute(&vis, 800, 480, 1440, 455, verts, uvs) == 1);
    left = px_x(verts[0], 1440); right = px_x(verts[3], 1440);
    top = px_y(verts[7], 455); bottom = px_y(verts[1], 455);
    assert(left >= 24.5f && right <= 512.5f && top >= 60.5f && bottom <= 367.5f);
    assert(fabsf((right - left) / (bottom - top) - 800.0f / 480.0f) < 0.01f);

    /* 3. Rectangles from the config override the measured defaults. */
    write_file(CLUSTER_VIEW_CONF_PATH, "large_rect=300,70,1100,390\nclassic_rect=bad\n");
    ClusterViewState w;
    memset(&w, 0, sizeof(w));
    cluster_view_poll(&w, 1000000ULL);
    assert(w.rect[CLUSTER_VIEW_LARGE].left == 300 && w.rect[CLUSTER_VIEW_LARGE].bottom == 390);
    assert(w.rect[CLUSTER_VIEW_CLASSIC].left == 480);

    /* 4. Raw candidate values: numbers as sent, "na" and missing keys stay unknown. */
    VdashState s;
    vdash_init(&s);
    long ctr = -1;
    assert(vdash_parse_line("f1=19 f2=0 f3=na o1_x10=612 o2=51 c1_x10=-5 batt_v10=124 ctr=7\n", &s, &ctr) == 1);
    assert(ctr == 7);
    char buf[16];
    vdash_format(&s, 0, buf, sizeof(buf)); assert(strcmp(buf, "19") == 0);
    vdash_format(&s, 1, buf, sizeof(buf)); assert(strcmp(buf, "0") == 0);
    vdash_format(&s, 2, buf, sizeof(buf)); assert(strcmp(buf, "-") == 0);
    vdash_format(&s, 3, buf, sizeof(buf)); assert(strcmp(buf, "-") == 0);
    vdash_format(&s, 4, buf, sizeof(buf)); assert(strcmp(buf, "61.2") == 0);
    vdash_format(&s, 5, buf, sizeof(buf)); assert(strcmp(buf, "51") == 0);
    vdash_format(&s, 6, buf, sizeof(buf)); assert(strcmp(buf, "-") == 0);
    vdash_format(&s, 7, buf, sizeof(buf)); assert(strcmp(buf, "-0.5") == 0);
    vdash_format(&s, 8, buf, sizeof(buf)); assert(strcmp(buf, "12.4") == 0);
    assert(vdash_parse_line("f1=19\n", &s, &ctr) == 0);

    /* 5. Stale telemetry (VehLog stopped) turns every value into "-". */
    write_file(VDASH_TELEMETRY_PATH, "f1=19 ctr=1\n");
    VdashState t;
    vdash_init(&t);
    vdash_poll(&t, 1000000ULL);
    assert(t.known[0] == 1);
    vdash_poll(&t, 12000000ULL);
    assert(t.known[0] == 0);

    /* 6. Every cell fits inside the visible part in both measured views. */
    int cols, rows, cw, ch;
    int sc = vdash_layout(733, 308, &cols, &rows, &cw, &ch);
    assert(cols * rows >= VDASH_COUNT);
    assert(14 + 8 + 7 * sc <= ch && 6 * 6 * sc <= cw);
    sc = vdash_layout(487, 306, &cols, &rows, &cw, &ch);
    assert(14 + 8 + 7 * sc <= ch && 6 * 6 * sc <= cw);
    for (int i = 0; i < VDASH_COUNT; i++) assert(vdash_text_w(kVdashItems[i].label, 2) <= 733 / 3 - 8);

    unlink(CLUSTER_VIEW_CONF_PATH);
    unlink(CLUSTER_VIEW_PATH);
    unlink(VDASH_TELEMETRY_PATH);
    printf("cluster_test: ALL TESTS PASSED\n");
    return 0;
}
