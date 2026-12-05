#define COCKPIT_UI_NO_GL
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
    assert(vis.left == 60 && vis.right == 470 && vis.top == 72 && vis.bottom == 380);
    assert(carplay_fit_compute(&vis, 800, 480, 1440, 455, verts, uvs) == 1);
    left = px_x(verts[0], 1440); right = px_x(verts[3], 1440);
    top = px_y(verts[7], 455); bottom = px_y(verts[1], 455);
    assert(left >= 59.5f && right <= 470.5f && top >= 71.5f && bottom <= 380.5f);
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
    /* overview, fuel %, fuel with the ethanol mix, gearbox oil, battery */
    assert(s.page_count == 6 && s.reverse == 0);  /* 5 from the file and the credits page */
    assert(strcmp(s.pages[0].label, "OVERVIEW") == 0 && strcmp(s.pages[0].key, "-") == 0);
    assert(strcmp(s.pages[1].label, "FUEL") == 0 && strcmp(s.pages[1].key, "f1") == 0);
    assert(s.pages[1].decimals == 0 && strcmp(s.pages[1].unit, "%") == 0);
    assert(strcmp(s.pages[2].label, "FUEL") == 0 && strcmp(s.pages[2].key, "f1") == 0);
    assert(strcmp(s.pages[3].label, "GEARBOX OIL") == 0 && strcmp(s.pages[3].key, "o2") == 0);
    assert(s.pages[3].decimals == 0 && strcmp(s.pages[3].unit, "*C") == 0);
    assert(strcmp(s.pages[4].label, "BATTERY") == 0 && strcmp(s.pages[4].unit, "V") == 0);
    write_file(VDASH_PAGES_TEST, "# c\nreverse=1\nA|k1|2|BAR\nno key here\n|k2|0|\nB | k 3 | 0 |\n  C|k4\n");
    VdashState r;
    vdash_init(&r);
    vdash_load_pages(&r, VDASH_PAGES_TEST);
    assert(r.page_count == 3 && r.reverse == 1);
    assert(strcmp(r.pages[1].label, "C") == 0 && strcmp(r.pages[1].key, "k4") == 0);
    vdash_init(&r);
    vdash_load_pages(&r, "/nonexistent/instruments.conf");
    assert(r.page_count == 2 && strcmp(r.pages[0].key, "batt_v10") == 0 && r.pages[1].style == VDASH_CREDITS);

    /* 5. Raw values as sent, divided by 10^decimals; "na", missing keys and unknown keys are "-". */
    long ctr = -1;
    assert(vdash_parse_line("f1=19 f2=0 f3=na o1_x10=612 o2=51 c1_x10=-5 batt_v10=124 rpm=850 ctr=7\n", &s, &ctr) == 1);
    assert(ctr == 7);
    const char* want[4] = { "-", "19", "51", "12.4" };   /* the overview's "-" key is never sent */
    const int wpage[4] = { 0, 1, 3, 4 };
    char buf[24];
    for (int i = 0; i < 4; i++) {
        int known = vdash_format_page(&s, wpage[i], buf, sizeof(buf));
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
    write_file(VDASH_PEEK_TEST, "13 13\n");  /* 6 pages with the credits page */
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 1);
    write_file(VDASH_PEEK_TEST, "14 -1\n");  /* one back from the first: the credits page */
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 5);
    write_file(VDASH_PEEK_TEST, "garbage\n");
    vdash_poll_peek(&s, VDASH_PEEK_TEST); assert(vdash_page_index(&s) == 5);
    s.reverse = 1; assert(vdash_page_index(&s) == 1); s.reverse = 0;

    /* 8. Label, value, unit and page marks fit inside each visible part, for long values too. */
    const int areas[3][2] = { { 733, 308 }, { 410, 308 }, { 480, 300 } };
    const char* values[4] = { "-", "12.4", "-1234.5", "123456" };
    static uint8_t img[733 * 308 * 4];
    for (int a = 0; a < 3; a++) {
        int w = areas[a][0], h = areas[a][1];
        for (int v = 0; v < 4; v++) {
            VdashGlass L = vdash_layout(w, h, VDASH_PLAIN, values[v], "*C", 0, 24);
            assert(L.text_x - 4 >= 0 && L.unit_x + vdash_text_w(L.unit_font, "*C", 0) <= L.marks_x - 4);
            assert(L.label_y + kVdashLABEL15.cap < L.value_y);
            assert(L.value_y + L.value_font->cap < h);
            assert(L.marks_y - 5 >= 0 && L.marks_y + 23 * L.mark_step + 5 <= h);
        }
        s.peek_pos = a;
        vdash_render(&s, img, w, h);
    }
    /* Short values get the largest numerals in every view. */
    for (int a = 0; a < 3; a++) {
        assert(vdash_layout(areas[a][0], areas[a][1], VDASH_BATTERY, "12.4", "V", 0, 3).value_font == &kVdashBIG96);
        assert(vdash_layout(areas[a][0], areas[a][1], VDASH_FUEL, "100", "%", 6, 3).value_font == &kVdashBIG96);
    }

    /* 9. Styles and fuel settings come from instruments.conf. */
    assert(s.pages[0].style == VDASH_OVERVIEW);
    assert(s.pages[1].style == VDASH_FUEL && s.pages[1].param_count == 1 && s.pages[1].param[0] == 15.0);
    assert(s.pages[2].style == VDASH_MIX && s.pages[2].param_count == 1 && s.pages[2].param[0] == 15.0);
    assert(s.pages[3].style == VDASH_TEMP && s.pages[3].param[0] == 110.0);
    assert(s.pages[3].param[1] == 40.0 && s.pages[3].param[2] == 130.0);
    assert(s.pages[4].style == VDASH_BATTERY && s.pages[4].param[0] == 12.0);
    assert(s.pages[4].param[1] == 11.0 && s.pages[4].param[2] == 15.0);
    /* The overview shows fuel %, gearbox and battery; a mix page only stands in when there is no fuel page. */
    int ov[VDASH_OVERVIEW_MAX];
    assert(vdash_overview_pages(&s, ov) == 3 && ov[0] == 1 && ov[1] == 3 && ov[2] == 4);
    VdashState m;
    vdash_init(&m);
    vdash_load_pages_text(&m, "O|-|0||overview\nM|f1|0|%|mix\nB|b|1|V|battery 12\n");
    assert(vdash_overview_pages(&m, ov) == 2 && ov[0] == 1 && ov[1] == 2);
    /* Litres: % of tank_litres (55), one decimal; unknown without a level or a tank size. */
    {
        VdashItem it;
        long c2 = 0;
        assert(vdash_parse_line("f1=37 o2=81 batt_v10=124 ctr=30\n", &s, &c2) == 1);
        vdash_item(&s, 2, &it);
        char l[24];
        assert(vdash_tank_litres(&s, &it, l, sizeof(l)) == 1 && strcmp(l, "20.4") == 0);
        assert(it.status && strcmp(it.status, "Normal") == 0 && !it.warn);
        assert(vdash_parse_line("f1=8 ctr=31\n", &s, &c2) == 1);
        vdash_item(&s, 1, &it);
        assert(it.warn && strcmp(it.status, "Low") == 0);
        double keep = s.tank_l;
        s.tank_l = 0.0;
        assert(vdash_tank_litres(&s, &it, l, sizeof(l)) == 0 && strcmp(l, "-") == 0);
        s.tank_l = keep;
    }
    assert(s.tank_l == 55.0 && s.pour_pct == 95.0 && s.pump_pct == 0.0);
    assert(s.blend_count == 6 && s.blends[0] == 10 && s.blends[3] == 30 && s.blends[5] == 85);
    VdashState q;
    vdash_init(&q);
    vdash_load_pages_text(&q, "A|a|0||temp\nB|b|0||temp 100 120 90\nC|c|0||battery\nD|d|0||nonsense 3\n"
                              "E|e|0||temp 105 30 150\nblends=20, 30\ntank_litres=-4\nethanol_percent=150\n"
                              "F|f|1||battery 12.5 10 16\nG|g|1||battery 9\nH|h|0||fuel 15\n");
    assert(q.page_count == 8);
    assert(q.pages[5].style == VDASH_BATTERY && q.pages[5].param[1] == 10.0 && q.pages[5].param[2] == 16.0);
    assert(q.pages[6].style == VDASH_PLAIN);  /* 9 V is below the 11 V scale */
    assert(q.pages[7].style == VDASH_FUEL && q.pages[7].param_count == 1 && q.pages[7].param[0] == 15.0);
    assert(q.pages[0].style == VDASH_PLAIN && q.pages[1].style == VDASH_PLAIN);
    assert(q.pages[2].style == VDASH_PLAIN && q.pages[3].style == VDASH_PLAIN);
    assert(q.pages[4].style == VDASH_TEMP && q.pages[4].param[1] == 30.0 && q.pages[4].param[2] == 150.0);
    assert(q.blend_count == 2 && q.blends[1] == 30);
    assert(q.tank_l == 0.0 && q.pour_pct == 0.0);

    /* 10. Blend amounts: tank 55 L at 37 % of E0, only E95 added. */
    double el = 0.0;
    char lt[16];
    const char* want37[6] = { "2.4", "3.8", "5.4", "7.3", "9.4", "14.8" };
    const int b37[6] = { 10, 15, 20, 25, 30, 40 };
    for (int i = 0; i < 6; i++) {
        assert(vdash_blend_add(55.0, 37.0, b37[i], 95.0, 0.0, &el) == 1);
        vdash_format_litres(el, lt, sizeof(lt)); assert(strcmp(lt, want37[i]) == 0);
        /* All the fuel in the tank is the target blend. */
        assert(fabs(el * 0.95 / (55.0 * 0.37 + el) - b37[i] / 100.0) < 1e-9);
    }
    assert(vdash_blend_add(55.0, 37.0, 85.0, 95.0, 0.0, &el) == 0);  /* needs 173 L, tank holds 55 */
    assert(vdash_blend_add(55.0, 8.0, 85.0, 95.0, 0.0, &el) == 1);
    vdash_format_litres(el, lt, sizeof(lt)); assert(strcmp(lt, "37.4") == 0);
    assert(vdash_blend_add(55.0, 11.0, 85.0, 95.0, 0.0, &el) == 0);  /* 6.05 L * 9.5 > 55 L */
    assert(vdash_blend_add(55.0, 100.0, 10.0, 95.0, 0.0, &el) == 0); /* full tank */
    assert(vdash_blend_add(55.0, 100.0, 0.0, 95.0, 0.0, &el) == 1 && el == 0.0);
    assert(vdash_blend_add(55.0, 0.0, 10.0, 95.0, 0.0, &el) == 1 && el == 0.0);
    assert(vdash_blend_add(55.0, 37.0, 95.0, 95.0, 0.0, &el) == 0);  /* never reaches the poured fuel */
    assert(vdash_blend_add(0.0, 37.0, 10.0, 95.0, 0.0, &el) == 0);   /* tank not set */
    assert(vdash_blend_add(55.0, 37.0, 10.0, 0.0, 0.0, &el) == 0);   /* ethanol not set */
    assert(vdash_blend_add(55.0, 37.0, 10.0, 85.0, 10.0, &el) == 1 && el == 0.0);  /* pump already E10 */
    assert(vdash_blend_add(55.0, 37.0, 20.0, 85.0, 10.0, &el) == 1);
    assert(fabs((el * 0.85 + 55.0 * 0.37 * 0.10) / (55.0 * 0.37 + el) - 0.20) < 1e-9);

    /* 11. Styled pages fit their visible area in every view, for short, long and unknown values. */
    const char* fvals[3] = { "-", "8", "100" };
    for (int a = 0; a < 3; a++) {
        int w = areas[a][0], h = areas[a][1];
        for (int v = 0; v < 3; v++) {
            const char* un = strcmp(fvals[v], "-") == 0 ? "" : "%";
            /* 6 blends (the config) up to the most: the widest value with its "L" fits a column everywhere. */
            for (int nb = 6; nb <= VDASH_MAX_BLENDS; nb++) {
                VdashGlass F = vdash_layout(w, h, VDASH_MIX, fvals[v], un, nb, 5);
                assert(F.label_y + kVdashLABEL15.cap < F.value_y);
                assert(F.value_y + F.value_font->cap < F.bar_base - VDASH_BAR_H - 4);
                assert(F.unit_x + vdash_text_w(F.unit_font, un, 0) <= F.marks_x - 4 && F.right < F.marks_x - 4);
                assert(F.scale_y + kVdashSCALE13.cap < F.caption_y);
                assert(F.caption_y + kVdashCAP12.cap < F.names_y && F.names_y + kVdashLABEL15.cap < F.values_y);
                assert(F.values_y + F.table_font->cap + 6 < h);
                assert(F.text_x + F.cols * F.col_w <= F.right);
                assert(vdash_text_w(F.table_font, "88.8", 0) + 2 + vdash_text_w(F.litre_font, "L", 0) <= F.col_w - 6);
                assert(vdash_text_w(&kVdashLABEL15, "E85", 0) <= F.col_w - 6);
            }

            /* Fuel % page: the status line fits under the scale. */
            VdashGlass P = vdash_layout(w, h, VDASH_FUEL, fvals[v], un, 0, 5);
            assert(P.scale_y + kVdashSCALE13.cap < P.status_y && P.status_y + kVdashSTATUS22.cap + 6 < h);
            /* Small views keep clear of the cockpit's rounded corner. */
            if (w < VDASH_SMALL_W) assert(P.text_x >= 40 && P.label_y >= 30 && P.right <= w - 40 && P.marks_x <= w - 20);

            const char* tv = v == 0 ? "-" : (v == 1 ? "81" : "115");
            const char* bv = v == 0 ? "-" : (v == 1 ? "12.4" : "14.6");
            for (int st = 0; st < 2; st++) {
                VdashGlass T = vdash_layout(w, h, st ? VDASH_BATTERY : VDASH_TEMP, st ? bv : tv, v ? "*C" : "", 0, 3);
                assert(T.label_y + kVdashLABEL15.cap < T.value_y);
                assert(T.value_y + T.value_font->cap < T.bar_base - VDASH_BAR_H - 4);
                assert(T.scale_y + kVdashSCALE13.cap < T.status_y);
                assert(T.status_y + kVdashSTATUS22.cap + 6 < h);
                assert(T.text_x + vdash_text_w(&kVdashSTATUS22, "Too hot", 0) <= T.right);
                assert(T.value_font == &kVdashBIG96);
            }
        }
    }
    /* Overview: three rows (small views) or three columns (large) inside the visible area. */
    for (int a = 0; a < 3; a++) {
        int w = areas[a][0], h = areas[a][1];
        VdashGlass L = vdash_layout(w, h, VDASH_OVERVIEW, "", "", 0, 5);
        VdashOverview O = vdash_overview_layout(&L, w, h, 3);
        if (O.small) {
            assert(O.row_y0 > L.label_y + kVdashLABEL15.cap + 6);
            assert(O.row_y0 + 2 * O.row_h + O.value_dy + kVdashBIG44.cap + 4 <= h);
            assert(O.row_h > O.value_dy + kVdashBIG44.cap + 6);
            assert(L.text_x + 150 + 80 <= L.right);
        } else {
            assert(O.col_w > vdash_text_w(&kVdashBIG64, "12.4", 0) + 30);
            assert(O.row_y0 + O.status_dy + kVdashSTATUS18.cap + 6 < h);
            assert(O.row_y0 + O.value_dy + kVdashBIG64.cap < O.row_y0 + O.bar_dy - 12 - 4);
        }
    }
    /* Hidden pages: off the roller and its marks, still on the overview; never an empty roller. */
    {
        VdashState h;
        vdash_init(&h);
        vdash_load_pages_text(&h, "O|-|0||overview #id=overview\nF|f1|0|%|fuel 15 hidden #id=fuel\n"
                                  "G|o2|0|*C|temp 110 hidden\nB|b|1|V|battery 12 #id=battery\nP|x|0||hidden\n");
        assert(h.page_count == 5 && vdash_visible_count(&h) == 2);
        assert(h.pages[1].hidden && h.pages[1].style == VDASH_FUEL && h.pages[1].param[0] == 15.0);
        assert(h.pages[2].hidden && h.pages[2].style == VDASH_TEMP && h.pages[2].param_count == 3);
        assert(h.pages[4].hidden && h.pages[4].style == VDASH_PLAIN);
        assert(!h.pages[0].hidden && !h.pages[3].hidden);
        h.peek_pos = 0; assert(vdash_page_index(&h) == 0);
        h.peek_pos = 1; assert(vdash_page_index(&h) == 3);
        h.peek_pos = 2; assert(vdash_page_index(&h) == 0);
        h.peek_pos = -1; assert(vdash_page_index(&h) == 3);
        assert(vdash_visible_pos(&h, 3) == 1 && vdash_visible_pos(&h, 1) == -1);
        int ovh[VDASH_OVERVIEW_MAX];
        assert(vdash_overview_pages(&h, ovh) == 3 && ovh[0] == 1 && ovh[1] == 2 && ovh[2] == 3);
        /* "hidden" inside another word is not the flag. */
        VdashState w;
        vdash_init(&w);
        vdash_load_pages_text(&w, "A|k|0||unhiddenx\n");
        assert(w.page_count == 1 && !w.pages[0].hidden);
        /* All hidden: the file is shown whole. */
        write_file(VDASH_PAGES_TEST, "A|k1|0||hidden\nB|k2|0||temp 100 hidden\n");
        VdashState a;
        vdash_init(&a);
        vdash_load_pages(&a, VDASH_PAGES_TEST);
        assert(a.page_count == 3 && vdash_visible_count(&a) == 3);
        /* A changed page file is noticed (at most once a second). */
        assert(vdash_pages_changed(VDASH_PAGES_TEST, 1000000ULL) == 0);
        write_file(VDASH_PAGES_TEST, "A|k1|0||\n");
        assert(vdash_pages_changed(VDASH_PAGES_TEST, 1500000ULL) == 0);
        assert(vdash_pages_changed(VDASH_PAGES_TEST, 2100000ULL) == 1);
        assert(vdash_pages_changed(VDASH_PAGES_TEST, 3200000ULL) == 0);
        uint8_t* himg = (uint8_t*)malloc(733 * 308 * 4);
        for (int pg = -3; pg < 4; pg++) { h.peek_pos = pg; vdash_render(&h, himg, 410, 308); }
        free(himg);
    }
    /* Every page of the real file renders in every view, known and unknown. */
    const char* tele[3] = { "f1=37 o2=81 batt_v10=124 ctr=20\n", "f1=8 o2=115 batt_v10=118 ctr=21\n",
                            "f1=na o2=na batt_v10=na ctr=22\n" };
    for (int d = 0; d < 3; d++) {
        assert(vdash_parse_line(tele[d], &s, &ctr) == 1);
        for (int a = 0; a < 3; a++) {
            for (int pg = 0; pg < s.page_count; pg++) {
                s.peek_pos = pg;
                vdash_render(&s, img, areas[a][0], areas[a][1]);
            }
        }
    }

    /* Start-up splash (splash_anim.h): the pieces come in, hold, then fade out. */
    {
        SplashFrame f;
        splash_frame(0, 733, 308, &f);
        assert(f.cover == 1.0f && f.piece[SPLASH_PIECE_VAG].alpha == 0.0f && f.line_alpha == 0.0f);
        assert(f.piece[SPLASH_PIECE_VAG].x < 0.0f + 733 && f.piece[SPLASH_PIECE_UVAG].alpha == 0.0f);
        splash_frame(1200000ULL, 733, 308, &f);  /* logos in, line up, the light on the VAG logo */
        assert(f.piece[SPLASH_PIECE_VAG].alpha == 1.0f && f.piece[SPLASH_PIECE_GOC].alpha == 1.0f);
        assert(f.line_alpha == 1.0f && f.piece[SPLASH_PIECE_VAG].shine > 0.0f);
        assert(f.piece[SPLASH_PIECE_GOC].x > f.piece[SPLASH_PIECE_VAG].x + f.piece[SPLASH_PIECE_VAG].w);
        assert(f.line_x > f.piece[SPLASH_PIECE_VAG].x + f.piece[SPLASH_PIECE_VAG].w &&
               f.line_x < f.piece[SPLASH_PIECE_GOC].x);
        splash_frame(2000000ULL, 733, 308, &f);  /* all in, no light */
        for (int i = 0; i < SPLASH_PIECES; i++) assert(f.piece[i].alpha == 1.0f && f.piece[i].shine < 0.0f);
        splash_frame(2800000ULL, 733, 308, &f);  /* half way out */
        assert(f.cover > 0.3f && f.cover < 0.7f);
        assert(!vdash_splash_running(SPLASH_ANIM_TOTAL_US) && vdash_splash_running(SPLASH_ANIM_TOTAL_US - 1));
        /* Every view: everything inside the visible area. */
        const int vv[3][2] = { { 733, 308 }, { 410, 308 }, { 480, 300 } };
        for (int v = 0; v < 3; v++) {
            splash_frame(2000000ULL, vv[v][0], vv[v][1], &f);
            for (int i = 0; i < SPLASH_PIECES; i++) {
                const SplashPiece* p = &f.piece[i];
                assert(p->x >= 0.0f && p->y >= 0.0f && p->x + p->w <= vv[v][0] && p->y + p->h <= vv[v][1]);
            }
        }
        assert(splash_shine_at(0.5f, 0.5f, -1.0f, 100, 50) == 0.0f);
        assert(splash_shine_at(0.5f, 0.5f, 0.5f, 100, 50) > 0.5f);
    }
    {
        static uint8_t a[733 * 308 * 4], b[733 * 308 * 4];
        int vw[3][2] = { { 733, 308 }, { 410, 308 }, { 480, 300 } };
        for (int v = 0; v < 3; v++) {
            int w = vw[v][0], h = vw[v][1];
            vdash_render(&s, a, w, h);
            memcpy(b, a, (size_t)w * h * 4);
            vdash_splash(b, w, h, SPLASH_ANIM_TOTAL_US);
            assert(memcmp(a, b, (size_t)w * h * 4) == 0);
            vdash_splash(b, w, h, 2000000ULL);
            /* Full splash: black outside the pieces. */
            assert(b[0] == 0 && b[1] == 0 && b[2] == 0);
            /* Something of the logo is drawn in the middle band. */
            int lit = 0;
            for (int x = 0; x < w; x++) {
                const uint8_t* p = b + ((h / 2 - 20) * w + x) * 4;
                if (p[0] > 128 || p[1] > 128) lit++;
            }
            assert(lit > 20);
        }
        FILE* f = fopen("/tmp/cluster_test_splash.conf", "w");
        assert(f != NULL);
        fputs("mirror_layout=on\nui_splash=off\n", f);
        fclose(f);
        assert(vdash_splash_off("/tmp/cluster_test_splash.conf") == 1);
        f = fopen("/tmp/cluster_test_splash.conf", "w");
        fputs("ui_splash=on\n", f);
        fclose(f);
        assert(vdash_splash_off("/tmp/cluster_test_splash.conf") == 0);
        assert(vdash_splash_off("/tmp/cluster_test_splash.missing") == 0);
        unlink("/tmp/cluster_test_splash.conf");
    }

    unlink(CLUSTER_VIEW_CONF_PATH);
    unlink(CLUSTER_VIEW_PATH);
    unlink(VDASH_TELEMETRY_PATH);
    /* The credits page: last on the roller, both logos and the white disclaimer in every view. */
    {
        VdashState c;
        vdash_init(&c);
        vdash_load_pages(&c, "instruments.conf");
        int last = c.page_count - 1;
        assert(c.pages[last].style == VDASH_CREDITS && !c.pages[last].hidden);
        c.peek_pos = vdash_visible_count(&c) - 1;
        assert(vdash_page_index(&c) == last);
        static uint8_t cimg[733 * 308 * 4];
        const int views[3][2] = { { 733, 308 }, { 410, 308 }, { 480, 300 } };
        for (int v = 0; v < 3; v++) {
            int w = views[v][0], hh = views[v][1];
            vdash_render(&c, cimg, w, hh);
            int blue = 0, red = 0, white = 0;
            for (int y = 0; y < hh; y++)
                for (int x = 0; x < w; x++) {
                    const uint8_t* p = cimg + (y * w + x) * 4;
                    if (p[2] > 180 && p[0] < 90) blue += x < w / 2;       /* VAG Auto Tech, left */
                    if (p[0] > 180 && p[1] < 90) red += x >= w / 2;       /* Glen on Cars, right */
                    if (p[0] > 200 && p[1] > 200 && p[2] > 200 && y < hh / 2) white++;  /* disclaimer */
                }
            assert(blue > 200 && red > 200 && white > 40);
        }
        assert(strncmp(VDASH_VERSION, "2.", 2) == 0);
    }
    printf("cluster_test: ALL TESTS PASSED\n");
    return 0;
}
