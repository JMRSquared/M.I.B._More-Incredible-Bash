/*
 * splash_player.h - the CarPlay player's start-up splash, in place of
 * mib-cluster-map's player/splash.h (build_cockpit_ui.sh copies it over).
 *
 * When the cockpit switches to the player (the phone's first keyframe), the
 * VAG Auto Tech and Glen on Cars splash plays (splash_anim.h, the same as the
 * cockpit UI's) in the part of the cockpit window the driver can see
 * (cluster_view.h), then fades into the phone's map. Decoding and ACKs carry
 * on underneath, so the phone sees no difference. Drawn after the video in
 * the same frame: OpenGL paths only. CLUSTERMAP_SPLASH=0 turns it off.
 * Same functions as upstream's splash.h: splash_init, splash_active and
 * splash_draw. License: GPL-3.0-or-later.
 */
#include "cluster_view.h"
#include "splash_anim.h"

static bool g_splashOn = true;            /* CLUSTERMAP_SPLASH, 0 = off */
static bool g_splashDone = false;
static uint64_t g_splashStartUs = 0;
static GLuint g_splashProg = 0, g_splashBlankTex = 0;
static GLuint g_splashTex[2][SPLASH_PIECES];  /* [small][piece] */
static GLint g_splashPos = -1, g_splashUv = -1, g_splashTexLoc = -1, g_splashTintLoc = -1;
static GLint g_splashShineLoc = -1;

static const char* kSplashVs =
    "attribute vec2 p; attribute vec2 uv; varying vec2 v;\n"
    "void main() { v = uv; gl_Position = vec4(p, 0.0, 1.0); }\n";
/* shine: x = band position (< 0 none), y = art height / width. Same band as splash_shine_at(). */
static const char* kSplashFs =
    "precision mediump float; varying vec2 v; uniform sampler2D t; uniform vec4 tint; uniform vec3 shine;\n"
    "void main() {\n"
    "  vec4 c = texture2D(t, v);\n"
    "  float s = 0.0;\n"
    "  if (shine.x >= 0.0) {\n"
    "    float centre = -0.3 + 1.6 * shine.x + 0.4 * shine.y * (1.0 - 2.0 * v.y);\n"
    "    s = 0.6 * max(0.0, 1.0 - abs(v.x - centre) * shine.z / 30.0);\n"
    "  }\n"
    "  gl_FragColor = vec4(mix(c.rgb, vec3(1.0), s) * tint.rgb, c.a * tint.a);\n"
    "}\n";

static bool splash_active() { return g_splashOn && !g_splashDone; }

static GLuint splash_texture(int w, int h, const unsigned char* px) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glActiveTexture(GL_TEXTURE0);
    return t;
}

/* After InitGL. Any failure just turns the splash off. */
static void splash_init() {
    if (!g_splashOn) { LOG("splash: off (CLUSTERMAP_SPLASH=0)"); return; }
    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &kSplashVs, NULL);
    glCompileShader(vs);
    check_shader(vs, "vert-splash");
    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &kSplashFs, NULL);
    glCompileShader(fs);
    check_shader(fs, "frag-splash");
    g_splashProg = glCreateProgram();
    glAttachShader(g_splashProg, vs);
    glAttachShader(g_splashProg, fs);
    glLinkProgram(g_splashProg);
    check_program(g_splashProg, "splash");
    GLint linked = 0;
    glGetProgramiv(g_splashProg, GL_LINK_STATUS, &linked);
    g_splashPos = glGetAttribLocation(g_splashProg, "p");
    g_splashUv = glGetAttribLocation(g_splashProg, "uv");
    g_splashTexLoc = glGetUniformLocation(g_splashProg, "t");
    g_splashTintLoc = glGetUniformLocation(g_splashProg, "tint");
    g_splashShineLoc = glGetUniformLocation(g_splashProg, "shine");
    if (!linked || g_splashPos < 0 || g_splashUv < 0) {
        LOGE("splash: shader not usable; no splash");
        g_splashOn = false;
        return;
    }
    /* The pieces for both sizes, from a frame where everything shows. */
    for (int small = 0; small < 2; ++small) {
        SplashFrame f;
        splash_frame(2000000ULL, small ? 410 : 733, 308, &f);
        for (int i = 0; i < SPLASH_PIECES; ++i)
            g_splashTex[small][i] = splash_texture(f.piece[i].aw, f.piece[i].ah, f.piece[i].art);
    }
    static const unsigned char blank[4] = { 255, 255, 255, 255 };
    g_splashBlankTex = splash_texture(1, 1, blank);
    LOG("splash: ready (VAG Auto Tech and Glen on Cars, %llu ms then a %llu ms fade)",
        (unsigned long long)(SPLASH_ANIM_HOLD_US / 1000), (unsigned long long)(SPLASH_ANIM_FADE_US / 1000));
}

/* One textured rectangle, in window pixels from the top left. */
static void splash_quad(float x0, float y0, float x1, float y1, int winW, int winH,
                        GLuint tex, float r, float g, float b, float a) {
    float l = x0 / winW * 2.0f - 1.0f, rt = x1 / winW * 2.0f - 1.0f;
    float t = 1.0f - y0 / winH * 2.0f, bt = 1.0f - y1 / winH * 2.0f;
    const GLfloat pos[8] = { l, t,  rt, t,  rt, bt,  l, bt };
    static const GLfloat uv[8] = { 0, 0,  1, 0,  1, 1,  0, 1 };
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform4f(g_splashTintLoc, r, g, b, a);
    glVertexAttribPointer(g_splashPos, 2, GL_FLOAT, GL_FALSE, 0, pos);
    glVertexAttribPointer(g_splashUv, 2, GL_FLOAT, GL_FALSE, 0, uv);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
}

/* Render loop, after the video and before the swap. The first call starts it. */
static void splash_draw(int winW, int winH, uint64_t nowUs) {
    if (!splash_active()) return;
    if (g_splashStartUs == 0) { g_splashStartUs = nowUs; LOG("splash: shown"); }
    uint64_t el = nowUs - g_splashStartUs;
    if (el >= SPLASH_ANIM_TOTAL_US) {
        g_splashDone = true;
        LOG("splash: done, the phone's map is up");
        return;
    }
    /* The visible part of the cockpit window for the current view. */
    cluster_view_poll(&g_cluster_view, nowUs);
    ClusterRect vis = cluster_visible_rect(&g_cluster_view, winW, winH);
    int vw = vis.right - vis.left, vh = vis.bottom - vis.top;
    SplashFrame f;
    splash_frame(el, vw, vh, &f);
    int small = vw < SPLASH_ANIM_SMALL_W;

    glUseProgram(g_splashProg);
    glActiveTexture(GL_TEXTURE3);
    glUniform1i(g_splashTexLoc, 3);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableVertexAttribArray(g_splashPos);
    glEnableVertexAttribArray(g_splashUv);
    glUniform3f(g_splashShineLoc, -1.0f, 0.0f, 1.0f);
    splash_quad(0, 0, (float)winW, (float)winH, winW, winH, g_splashBlankTex, 0, 0, 0, f.cover);
    for (int i = 0; i < SPLASH_PIECES; ++i) {
        const SplashPiece* p = &f.piece[i];
        if (p->alpha <= 0.0f) continue;
        glUniform3f(g_splashShineLoc, p->shine, (float)p->ah / (float)p->aw, (float)p->aw);
        float x = vis.left + p->x, y = vis.top + p->y;
        splash_quad(x, y, x + p->w, y + p->h, winW, winH, g_splashTex[small][i], 1, 1, 1, p->alpha);
    }
    if (f.line_alpha > 0.0f) {
        glUniform3f(g_splashShineLoc, -1.0f, 0.0f, 1.0f);
        float x = vis.left + f.line_x, y = vis.top + f.line_y;
        splash_quad(x, y, x + f.line_w, y + f.line_h, winW, winH, g_splashBlankTex, kSplashLineRgb[0] / 255.0f,
                    kSplashLineRgb[1] / 255.0f, kSplashLineRgb[2] / 255.0f, f.line_alpha);
    }
    glDisableVertexAttribArray(g_splashPos);
    glDisableVertexAttribArray(g_splashUv);
    glDisable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
}
