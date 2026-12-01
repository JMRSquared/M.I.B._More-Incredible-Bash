#define FUEL_OVERLAY_NO_GL
#define CLUSTER_VIEW_CONF_PATH "/tmp/test_cluster_fueloverlay.conf"
#define CLUSTER_VIEW_PATH      "/tmp/test_cluster_view"
#define VDASH_TELEMETRY_PATH   "/tmp/test_cluster_telemetry"
#define VDASH_PAGES_TEST       "/tmp/test_cluster_pages"
#define VDASH_PEEK_TEST        "/tmp/test_cluster_peek"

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

    /* 4. Pages come from instruments.conf: comments and bad lines ignored, order kept. */
    VdashState s;
    vdash_init(&s);
    vdash_load_pages(&s, "instruments.conf");
    assert(s.page_count == 9 && s.reverse == 0);
    assert(strcmp(s.pages[0].label, "FUEL 1") == 0 && strcmp(s.pages[0].key, "f1") == 0);
    assert(s.pages[0].decimals == 0 && s.pages[0].unit[0] == '\0');
    assert(strcmp(s.pages[4].key, "o1_x10") == 0 && s.pages[4].decimals == 1);
    assert(strcmp(s.pages[8].label, "BATTERY") == 0 && strcmp(s.pages[8].unit, "V") == 0);
    write_file(VDASH_PAGES_TEST, "# c\nreverse=1\nA|k1|2|BAR\nno key here\n|k2|0|\nB | k 3 | 0 |\n  C|k4\n");
    VdashState r;
    vdash_init(&r);
    vdash_load_pages(&r, VDASH_PAGES_TEST);
    assert(r.page_count == 2 && r.reverse == 1);
    assert(strcmp(r.pages[1].label, "C") == 0 && strcmp(r.pages[1].key, "k4") == 0);
    vdash_init(&r);
    vdash_load_pages(&r, "/nonexistent/instruments.conf");
    assert(r.page_count == 1 && strcmp(r.pages[0].key, "batt_v10") == 0);

    /* 5. Raw values as sent, divided by 10^decimals; "na", missing keys and unknown keys are "-". */
    long ctr = -1;
    assert(vdash_parse_line("f1=19 f2=0 f3=na o1_x10=612 o2=51 c1_x10=-5 batt_v10=124 rpm=850 ctr=7\n", &s, &ctr) == 1);
    assert(ctr == 7);
    const char* want[9] = { "19", "0", "-", "-", "61.2", "51", "-", "-0.5", "12.4" };
    char buf[24];
    for (int i = 0; i < 9; i++) {
        int known = vdash_format_page(&s, i, buf, sizeof(buf));
        assert(strcmp(buf, want[i]) == 0);
        assert(known == (strcmp(want[i], "-") != 0));
    }
    assert(vdash_parse_line("f1=19\n", &s, &ctr) == 0);
    vdash_init(&r);
    vdash_load_pages_text(&r, "X|v|2|\nY|missing|0|\n");
    assert(vdash_parse_line("v=-1234 ctr=1\n", &r, &ctr) == 1);
    vdash_format_page(&r, 0, buf, sizeof(buf)); assert(strcmp(buf, "-12.34") == 0);
    vdash_format_page(&r, 1, buf, sizeof(buf)); assert(strcmp(buf, "-") == 0);

    /* 6. Stale telemetry (VehLog stopped) turns every value into "-". */
    write_file(VDASH_TELEMETRY_PATH, "f1=19 ctr=1\n");
    VdashState t;
    vdash_init(&t);
    vdash_load_pages_text(&t, "F|f1|0|\n");
    vdash_poll(&t, 1000000ULL);
    assert(vdash_format_page(&t, 0, buf, sizeof(buf)) == 1);
    vdash_poll(&t, 12000000ULL);
    assert(vdash_format_page(&t, 0, buf, sizeof(buf)) == 0 && strcmp(buf, "-") == 0);

    /* 7. The roller position picks the page, wrapping both ways; reverse=1 turns it round. */
    write_file(VDASH_PEEK_TEST, "12 0\n");
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 0);
    write_file(VDASH_PEEK_TEST, "13 10\n");
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 1);
    write_file(VDASH_PEEK_TEST, "14 -1\n");
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 8);
    write_file(VDASH_PEEK_TEST, "garbage\n");
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 8);
    s.reverse = 1; assert(vdash_page_index(&s) == 1); s.reverse = 0;

    /* 8. Label, value, unit and page dots fit inside each visible part, for long values too. */
    const int areas[3][2] = { { 733, 308 }, { 487, 306 }, { 480, 300 } };
    const char* values[4] = { "-", "12.4", "-1234.5", "123456" };
    static uint8_t img[733 * 308 * 4];
    for (int a = 0; a < 3; a++) {
        int w = areas[a][0], h = areas[a][1];
        for (int v = 0; v < 4; v++) {
            VdashLayout L = vdash_layout_page(w, h, "COOLANT 1", values[v], "V", 24);
            assert(L.value_x >= 0 && L.unit_x + vdash_text_w("V", L.unit_scale) <= w);
            assert(L.label_y + 7 * L.label_scale < L.value_y);
            assert(L.value_y + 7 * L.value_scale < L.dots_y);
            assert(L.dots_x >= 0 && L.dots_y + L.dot_size <= h);
            assert(L.value_scale >= 4);
        }
        s.peek_pos = a;
        vdash_render(&s, img, w, h);
    }
    VdashLayout big = vdash_layout_page(733, 308, "BATTERY", "12.4", "V", 9);
    assert(big.value_scale >= 12);

    unlink(CLUSTER_VIEW_CONF_PATH);
    unlink(CLUSTER_VIEW_PATH);
    unlink(VDASH_TELEMETRY_PATH);
    printf("cluster_test: ALL TESTS PASSED\n");
    return 0;
}
