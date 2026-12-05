/*
 * Writes what vehlog-dash draws as PPM pictures, one per page, view and data
 * set, using the real renderer (vehlog_dash.h) and the real instruments.conf.
 *
 *   ./build_cockpit_ui.sh preview OUT_DIR
 */
#define COCKPIT_UI_NO_GL 1
#define CLUSTER_VIEW_PATH "/tmp/vdash_preview_view"
#define CLUSTER_VIEW_CONF_PATH "/tmp/vdash_preview_view.conf"
#define VDASH_TELEMETRY_PATH "/tmp/vdash_preview_telemetry"
#include "../src/vehlog_dash.h"
#include <stdio.h>

static void write_ppm(const char* path, const uint8_t* rgba, int w, int h) {
    FILE* f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) fwrite(rgba + i * 4, 1, 3, f);
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s instruments.conf OUT_DIR\n", argv[0]);
        return 1;
    }
    struct { const char* name; int w, h; } views[3] = { { "sport", 410, 308 }, { "classic", 480, 300 },
                                                         { "large", 733, 308 } };
    struct { const char* name; const char* line; } data[4] = {
        { "normal", "f1=37 o2=81 batt_v10=124 ctr=1\n" },
        { "warning", "f1=8 o2=115 batt_v10=118 ctr=2\n" },
        { "full", "f1=100 o2=40 batt_v10=146 ctr=3\n" },
        { "no-data", "f1=na o2=na batt_v10=na ctr=4\n" },
    };
    static uint8_t img[1440 * 480 * 4];
    VdashState s;
    vdash_init(&s);
    vdash_load_pages(&s, argv[1]);
    for (int d = 0; d < 4; d++) {
        long ctr = 0;
        if (!vdash_parse_line(data[d].line, &s, &ctr)) return 1;
        for (int v = 0; v < 3; v++) {
            for (int r = 0; r < vdash_visible_count(&s); r++) {
                s.peek_pos = r;
                int p = vdash_page_index(&s);
                vdash_render(&s, img, views[v].w, views[v].h);
                char path[512];
                snprintf(path, sizeof(path), "%s/%d-%s-%s-%s.ppm", argv[2], p + 1, s.pages[p].label, data[d].name,
                         views[v].name);
                for (char* c = path + strlen(argv[2]); *c; c++) if (*c == ' ') *c = '-';
                write_ppm(path, img, views[v].w, views[v].h);
            }
        }
    }
    /* The start-up splash over the first page, every 100 ms (the cockpit UI's frame rate). */
    for (int v = 0; v < 3; v++) {
        for (int ms = 0; ms <= 3000; ms += 100) {
            s.peek_pos = 0;
            vdash_render(&s, img, views[v].w, views[v].h);
            vdash_splash(img, views[v].w, views[v].h, (uint64_t)ms * 1000ULL);
            char path[512];
            snprintf(path, sizeof(path), "%s/0-SPLASH-%s-%04d.ppm", argv[2], views[v].name, ms);
            write_ppm(path, img, views[v].w, views[v].h);
        }
    }
    printf("vdash_preview: %d pages on the roller x 3 views x 4 data sets in %s\n", vdash_visible_count(&s), argv[2]);
    return 0;
}
