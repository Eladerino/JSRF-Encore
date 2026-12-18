/*
 * encore_menu_gl.cpp -- hosts JSRF Encore's settings menu on Android.
 *
 * The menu itself is the Switch's: its core (nv2a_dk_menu.c: the
 * pages, rows, settings files and the music, map and cheat state
 * machines) and its Dear ImGui front-end (nv2a_dk_menu_imgui.cpp: the
 * Graffiti look, the Deck and Classic HUDs and the NOW PLAYING banner).
 * Both talk to their renderer through nv2a_dk_ui.h; on the Switch that
 * is nv2a_dk.c, here it is this file, over nv2a_gl's GL ES context.
 *
 *   - Rendering: Dear ImGui's own OpenGL 3 backend (third_party/imgui),
 *     drawn into the window's framebuffer just before the swap.
 *   - Placement: docked to the right side, the game visible beside it
 *     (dk_ui_menu_panel), the way Phantom Tracks' Android menu sits.
 *   - Input: the pad reaches the core through xinput_device.c, as on the
 *     Switch; the finger comes from the activity (encore_menu_touch) and
 *     is queued, every down, move and up, for the front-end (dk_ui_pointer_events).
 *   - Renderer settings the GL renderer has no counterpart for (the
 *     Switch's dynamic scale and its GPU diagnostics) answer "off" and
 *     ignore requests; Android leaves their rows out by name
 *     (nv2a_dk_menu.c, pages_for_android).
 */
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <SDL.h>
#include <GLES3/gl3.h>

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include "encore_menu_gl.h"
extern "C" {
#include "nv2a_dk_ui.h"
#include "nv2a_dk_menu.h"
#include "nv2a_dk_menu_state.h"
}

extern "C" {
void nv2a_dk_menu_draw(void);
void dk_imgui_menu_back(void);
void xbox_music_mix_select(int mix) __attribute__((weak));
int  nv_window_pref_show_fps(void) __attribute__((weak));
/* The GL renderer's own state for the rows that share it (nv2a_gl.c). */
void nv2a_gl_set_fps_cap(int fps) __attribute__((weak));
void nv2a_gl_set_show_fps(int on) __attribute__((weak));
unsigned nv2a_gl_draws(void) __attribute__((weak));
void nv2a_set_smaa(int on) __attribute__((weak));
}

namespace {

SDL_Window *g_win;
std::atomic<int> g_fb_w{0}, g_fb_h{0};
std::atomic<unsigned> g_frames{0};
int g_pic[4];
std::atomic<int> g_fps_on{-1};
char g_dir[1024];

/* The finger: fractions of the screen, packed so a reader sees one
 * consistent sample. */
/* The finger, as a queue of every down, move and up the activity saw,
 * in order and timed, drained by the menu at the top of each frame. A
 * single "where is it now" sample lost any tap that went down and up
 * between two frames. Moves next to each other are merged (only the
 * last matters between a down and an up); 256 is far more than a frame
 * ever gathers. */
struct TouchEv { float x, y; int down; double t; };
std::mutex g_tmu;
std::vector<TouchEv> g_tq;

}  // namespace

/* ── The front-end's backend (nv2a_dk_imgui_dk.h on the Switch) ─────── */

static bool g_gl_ready = false;  // the backend's shader and buffers exist

bool dk_imgui_backend_init(void)
{
    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        fprintf(stderr, "[MENU] Encore menu: the OpenGL ES backend did not start\n");
        return false;
    }
    /* The backend makes its shader and its vertex and index buffers
     * in ImGui_ImplOpenGL3_NewFrame, which this menu never calls (the
     * shared front-end has no backend NewFrame hook, deko3d needs
     * none). Without them every draw ran with buffer 0 bound, so the
     * GLES driver read ImGui's index offsets as client pointers and
     * crashed on the first menu frame. Make them here, on the thread
     * and context that draws the menu, and keep the menu shut if they
     * cannot be made. */
    if (!ImGui_ImplOpenGL3_CreateDeviceObjects()) {
        fprintf(stderr, "[MENU] Encore menu: the OpenGL ES shader or buffers could not be made; menu off\n");
        ImGui_ImplOpenGL3_Shutdown();
        return false;
    }
    g_gl_ready = true;
    ImGui::GetIO().BackendPlatformName = "jsrf_android";
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;
    return true;
}

void dk_imgui_render(ImDrawData *d, int, int)
{
    if (!g_gl_ready) return;
    ImGui_ImplOpenGL3_RenderDrawData(d);
}


/* ── Host hooks for the front-end (weak there) ─────────────────────── */

static std::atomic<int> g_want_back{0};  // the phone's Back, for the draw thread

extern "C" void dk_ui_menu_panel(int fb_w, int fb_h, float *x, float *y, float *w, float *h)
{
    /* Phantom Tracks' side panel: flush to the right edge, the full
     * height, a little over half the width (58%, never narrower than
     * the menu's own layout needs), the game left of it under a
     * scrim. Upright, the panel takes the whole screen. */
    if (fb_w <= fb_h) {
        *x = 0.0f; *y = 0.0f; *w = float(fb_w); *h = float(fb_h);
        return;
    }
    float pw = fb_w * 0.58f;
    if (pw < fb_h * 0.95f) pw = fb_h * 0.95f;
    if (pw > float(fb_w)) pw = float(fb_w);
    *w = pw;
    *h = float(fb_h);
    *x = float(fb_w) - pw;
    *y = 0.0f;
}

/* The touch panel's manners (Phantom Tracks' GameMenu): a scrim over
 * the game, tabs and a close button that answer a tap, a footer that
 * talks to a finger, not a pad, while no controller is connected. */
extern "C" int dk_ui_touch_overlay(void) { return 1; }

/* The touch panel's scale step, sized for a finger: the menu's 17 px
 * body type lands near 15 dp on the phone's own screen (Android's
 * reading size), so a row is a thumb's height. The display's density
 * comes from SDL (Android's densityDpi / 160), corrected for a drawable
 * that is smaller than the screen. Never under the old 1.5 step, and
 * never so big that the panel's header, tabs, rows and footer stop
 * fitting the height (about 470 menu pixels at u = 1). */
extern "C" float dk_ui_touch_scale(int fb_w, int fb_h)
{
    static float density = -1.0f;
    static int screen_short = 0;
    if (density < 0.0f) {
        float ddpi = 0.0f;
        density = 0.0f;
        if (SDL_GetDisplayDPI(0, &ddpi, nullptr, nullptr) == 0 && ddpi > 0.0f) density = ddpi / 160.0f;
        SDL_DisplayMode m;
        if (SDL_GetDesktopDisplayMode(0, &m) == 0) screen_short = m.w < m.h ? m.w : m.h;
    }
    const int fb_short = fb_w < fb_h ? fb_w : fb_h;
    float u = fb_short >= 1000 ? 1.5f : 1.0f;
    if (density > 0.0f) {
        float d = density;
        if (screen_short > 0 && fb_short > 0) d *= float(fb_short) / float(screen_short);
        /* The type at 18 dp (it is 17 design pixels), so a row with
         * its touch padding is about 40 dp and a row and its gap
         * about 48 dp, a finger's width (0.2.8: 15 dp before was too
         * small to hit). */
        const float want = d * 18.0f / 17.0f;
        if (want > u) u = want;
    }
    /* Never so large that the short side holds less than 370 design
     * pixels (about five rows under the tabs on a phone held flat). */
    const float fit = float(fb_short) / 370.0f;
    if (u > fit) u = fit;
    if (u < 1.0f) u = 1.0f;
    return u;
}

static std::atomic<int> g_pad_seen{0};
extern "C" int dk_ui_pad_connected(void) { return g_pad_seen.load(std::memory_order_relaxed); }

/* The menu's side of the queue: up to max events, oldest first, in
 * framebuffer pixels with their time in seconds; how many were taken. */
extern "C" int dk_ui_pointer_events(float *x, float *y, int *down, double *t, int max)
{
    std::lock_guard<std::mutex> lk(g_tmu);
    const int n = int(g_tq.size()) < max ? int(g_tq.size()) : max;
    const float w = float(g_fb_w.load()), h = float(g_fb_h.load());
    for (int i = 0; i < n; i++) {
        x[i] = g_tq[i].x * w;
        y[i] = g_tq[i].y * h;
        down[i] = g_tq[i].down;
        t[i] = g_tq[i].t;
    }
    g_tq.erase(g_tq.begin(), g_tq.begin() + n);
    return n;
}

extern "C" void encore_menu_touch(float fx, float fy, int down)
{
    const double t = double(SDL_GetPerformanceCounter()) / double(SDL_GetPerformanceFrequency());
    std::lock_guard<std::mutex> lk(g_tmu);
    /* A move after a move: keep only the newer one. */
    if (down && g_tq.size() >= 2 && g_tq.back().down && g_tq[g_tq.size() - 2].down) {
        g_tq.back() = TouchEv{fx, fy, 1, t};
        return;
    }
    if (g_tq.size() >= 256) g_tq.erase(g_tq.begin());
    g_tq.push_back(TouchEv{fx, fy, down ? 1 : 0, t});
}

extern "C" void encore_menu_set_pic_rect(int x, int y, int w, int h)
{
    g_pic[0] = x; g_pic[1] = y; g_pic[2] = w; g_pic[3] = h;
}

/* ── nv2a_dk_ui.h over the GL renderer ─────────────────────────────── */

extern "C" {

int  dk_ui_fb_w(void) { return g_fb_w.load(); }
int  dk_ui_fb_h(void) { return g_fb_h.load(); }
void dk_ui_pic_rect(int *r)
{
    if (g_pic[2] > 0 && g_pic[3] > 0) { memcpy(r, g_pic, sizeof g_pic); return; }
    r[0] = 0; r[1] = 0; r[2] = g_fb_w.load(); r[3] = g_fb_h.load();
}

int         dk_ui_scale_choice(void) { return 0; }
float       dk_ui_scale_fixed(void) { return -1.0f; }
/* The scale this run draws at (RECOMP_GL_SCALE, which the launcher sets
 * from the settings file), for the INFO page. */
const char *dk_ui_scale_name(void)
{
    static char name[8];
    const char *e = getenv("RECOMP_GL_SCALE");
    int v = e ? atoi(e) : 1;
    snprintf(name, sizeof name, "%dX", v < 1 ? 1 : v);
    return name;
}
int         dk_ui_fps_state(void)
{
    int v = g_fps_on.load();
    if (v < 0) v = nv_window_pref_show_fps ? nv_window_pref_show_fps() : 0;
    return v;
}
/* The counter's two extras, as on the Switch: off unless options.txt
 * says show_fps_ms=1 / show_fps_drw=1 (the launcher maps those to these
 * variables), set live by the rows. */
static std::atomic<int> g_fps_ms{-1}, g_fps_drw{-1};
static int env_on(const char *v) { const char *e = getenv(v); return e && atoi(e) != 0; }
int         dk_ui_fps_ms_state(void)
{
    int v = g_fps_ms.load();
    if (v < 0) { v = env_on("RECOMP_DK_FPS_MS"); g_fps_ms.store(v); }
    return v;
}
int         dk_ui_fps_drw_state(void)
{
    int v = g_fps_drw.load();
    if (v < 0) { v = env_on("RECOMP_DK_FPS_DRW"); g_fps_drw.store(v); }
    return v;
}
int         dk_ui_aniso_index(void) { return 4; }
/* Post-processing: the Switch's four picture treatments, the same steps
 * and the same options.txt lines (RECOMP_DK_POST_*), drawn here by a GL
 * ES pass over the fitted picture (post_present, below). Latched from the
 * environment at first read, set live by the rows. */
static int s_post[4] = { -1, -1, -1, -1 };   /* crt, vignette, aa, sharpen */
static const char *const k_post_var[4] = {
    "RECOMP_DK_POST_CRT", "RECOMP_DK_POST_VIGNETTE", "RECOMP_DK_POST_AA", "RECOMP_DK_POST_SHARPEN" };
static const int k_post_max[4] = { 4, 4, 1, 3 };
static int post_step(int k)
{
    if (s_post[k] < 0) {
        const char *e = getenv(k_post_var[k]);
        int v = e ? atoi(e) : 0;
        s_post[k] = v < 0 ? 0 : v > k_post_max[k] ? k_post_max[k] : v;
    }
    return s_post[k];
}
static void post_set(int k, int v) { s_post[k] = v < 0 ? 0 : v > k_post_max[k] ? k_post_max[k] : v; }
int         dk_ui_post_crt(void) { return post_step(0); }
void        dk_ui_set_post_crt(int v) { post_set(0, v); }
int         dk_ui_post_vig(void) { return post_step(1); }
void        dk_ui_set_post_vig(int v) { post_set(1, v); }
int         dk_ui_post_aa(void) { return post_step(2); }
void        dk_ui_set_post_aa(int v) { post_set(2, v); }
int         dk_ui_post_sharp(void) { return post_step(3); }
void        dk_ui_set_post_sharp(int v) { post_set(3, v); }
unsigned    dk_ui_frames(void) { return g_frames.load(); }
unsigned    dk_ui_draws(void) { return nv2a_gl_draws ? nv2a_gl_draws() : 0; }

/* The folder the settings file sits in (JSRF_SETTINGS_FILE, which the
 * activity sets), with its slash. */
const char *dk_ui_data_dir(void)
{
    if (!g_dir[0]) {
        const char *f = getenv("JSRF_SETTINGS_FILE");
        if (f && *f) {
            snprintf(g_dir, sizeof g_dir, "%s", f);
            char *slash = strrchr(g_dir, '/');
            if (slash) slash[1] = '\0';
            else g_dir[0] = '\0';
        }
        if (!g_dir[0]) snprintf(g_dir, sizeof g_dir, "./");
    }
    return g_dir;
}

void dk_ui_request_scale(int) {}
void dk_ui_request_fps(int on)
{
    g_fps_on.store(on ? 1 : 0);
    if (nv2a_gl_set_show_fps) nv2a_gl_set_show_fps(on);   // the counter itself, and show_fps= in the settings
}
void dk_ui_request_fps_ms(int on) { g_fps_ms.store(on ? 1 : 0); }
void dk_ui_request_fps_drw(int on) { g_fps_drw.store(on ? 1 : 0); }
void dk_ui_request_music(int mix)
{
    if (mix >= 0 && mix <= 18 && xbox_music_mix_select) xbox_music_mix_select(mix);
}
void dk_ui_request_fps_cap(int fps) { if (nv2a_gl_set_fps_cap) nv2a_gl_set_fps_cap(fps); }
int  dk_ui_gpu_slow_ms(void) { return -1; }
void dk_ui_request_gpu_slow_ms(int) {}
int  dk_ui_hitch_ms(void) { return 0; }
void dk_ui_request_hitch_ms(int) {}
int  dk_ui_tex_every(void) { return 0; }
void dk_ui_request_tex_every(int) {}
int  dk_ui_nodraw(void) { return 0; }
void dk_ui_request_nodraw(int) {}
int  dk_ui_trace(void) { return 0; }
void dk_ui_request_trace(int) {}
int  dk_ui_at_prove(void) { return 0; }
void dk_ui_request_at_prove(int) {}
int  dk_ui_ez_test(void) { return 0; }
void dk_ui_request_ez_test(int) {}

/* ── Post-processing on GL ES ─────────────────────────────────────────
 * The Switch's Build J pass (nv2a_dk.c, post_present), ported: the same
 * tables and the same fragment maths in GLSL ES 3.00. It runs after
 * nv2a_gl has fitted the picture into the window and before the menu and
 * the HUD overlay are drawn, so the effects sit on the game only. The
 * fitted picture is copied out of the default framebuffer into a texture
 * the size of the picture rect, then drawn back over the same rect
 * through the shader. All four steps at 0 (the default): no copy, no
 * draw, the frame is untouched. */
namespace post {

const float k_crt[5][3] = {
    { 0.00f, 0.000f, 1.00f }, { 0.38f, 0.025f, 1.22f }, { 0.55f, 0.04f, 1.25f },
    { 0.70f, 0.06f, 1.32f }, { 0.85f, 0.09f, 1.38f },
};
const float k_grade[5][2] = {
    { 1.00f, 1.00f }, { 1.16f, 1.06f }, { 1.28f, 1.10f }, { 1.36f, 1.13f }, { 1.45f, 1.16f },
};
const float k_sharp[4] = { 0.00f, 0.35f, 0.65f, 1.00f };
const float k_vig[5] = { 1.00f, 0.82f, 0.64f, 0.42f, 0.18f };
const float kVigExp = 2.6f, kVigRad = 0.90f;

const char kVs[] =
    "#version 300 es\n"
    "layout(location = 0) in vec2 inPos;\n"
    "layout(location = 1) in vec2 inUv;\n"
    "layout(location = 2) in vec2 inPix;\n"
    "out vec2 vUv;\n"
    "out vec2 vPix;\n"
    "void main() {\n"
    "    vUv = inUv;\n"
    "    vPix = inPix;\n"
    "    gl_Position = vec4(inPos, 0.0, 1.0);\n"
    "}\n";
const char kFs[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec2 vUv;\n"
    "in vec2 vPix;\n"
    "out vec4 outColor;\n"
    "uniform sampler2D image;\n"
    "uniform vec4 u_dst;\n"
    "uniform vec4 u_crt;\n"
    "uniform vec4 u_vig;\n"
    "uniform vec4 u_grade;\n"
    "uniform vec4 u_fx;\n"
    "const vec3 kL = vec3(0.299, 0.587, 0.114);\n"
    "void main() {\n"
    "    vec3 c = texture(image, vUv).rgb;\n"
    "    if (u_fx.z > 0.5 || u_fx.w > 0.0) {\n"
    "        vec3 tNW = texture(image, vUv + vec2(-u_fx.x,  u_fx.y)).rgb;\n"
    "        vec3 tNE = texture(image, vUv + vec2( u_fx.x,  u_fx.y)).rgb;\n"
    "        vec3 tSW = texture(image, vUv + vec2(-u_fx.x, -u_fx.y)).rgb;\n"
    "        vec3 tSE = texture(image, vUv + vec2( u_fx.x, -u_fx.y)).rgb;\n"
    "        if (u_fx.z > 0.5) {\n"
    "            float lNW = dot(tNW, kL), lNE = dot(tNE, kL);\n"
    "            float lSW = dot(tSW, kL), lSE = dot(tSE, kL);\n"
    "            float lM = dot(c, kL);\n"
    "            float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));\n"
    "            float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));\n"
    "            if (lMax - lMin > max(0.03125, lMax * 0.125)) {\n"
    "                vec2 dir;\n"
    "                dir.x = -((lNW + lNE) - (lSW + lSE));\n"
    "                dir.y =  ((lNW + lSW) - (lNE + lSE));\n"
    "                float dirReduce = max((lNW + lNE + lSW + lSE) * (0.25 * 0.125), 1.0 / 128.0);\n"
    "                float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);\n"
    "                dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * u_fx.xy * vec2(1.0, -1.0);\n"
    "                vec3 rgbA = 0.5 * (texture(image, vUv + dir * (1.0 / 3.0 - 0.5)).rgb +\n"
    "                                   texture(image, vUv + dir * (2.0 / 3.0 - 0.5)).rgb);\n"
    "                vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(image, vUv + dir * -0.5).rgb +\n"
    "                                                 texture(image, vUv + dir * 0.5).rgb);\n"
    "                float lB = dot(rgbB, kL);\n"
    "                c = (lB < lMin || lB > lMax) ? rgbA : rgbB;\n"
    "            }\n"
    "        }\n"
    "        if (u_fx.w > 0.0) {\n"
    "            vec3 blur = 0.25 * (tNW + tNE + tSW + tSE);\n"
    "            c = clamp(c + u_fx.w * (c - blur), 0.0, 1.0);\n"
    "        }\n"
    "    }\n"
    "    vec2 lp = vPix - u_dst.xy;\n"
    "    float scan = 1.0 - u_crt.y * step(1.0 - 1.0 / u_crt.x, fract(lp.y / u_crt.x));\n"
    "    vec3 grille = vec3(1.0 - u_crt.z);\n"
    "    float gph = mod(lp.x, 3.0);\n"
    "    if (gph < 1.0) grille.r = 1.0 + 2.0 * u_crt.z;\n"
    "    else if (gph < 2.0) grille.g = 1.0 + 2.0 * u_crt.z;\n"
    "    else grille.b = 1.0 + 2.0 * u_crt.z;\n"
    "    c *= scan * grille * u_crt.w;\n"
    "    float lum = dot(c, kL);\n"
    "    c = mix(vec3(lum), c, u_grade.x);\n"
    "    c = (c - 0.5) * u_grade.y + 0.5;\n"
    "    vec2 q = vec2((lp.x - 0.5 * u_dst.z) / (u_dst.z * u_vig.z),\n"
    "                  (lp.y - 0.5 * u_dst.w) / (u_dst.w * u_vig.z));\n"
    "    float r = clamp(length(q), 0.0, 1.0);\n"
    "    c *= 1.0 - (1.0 - u_vig.x) * pow(r, u_vig.y);\n"
    "    outColor = vec4(c, 1.0);\n"
    "}\n";

int state;                 // 0 untried, 1 ready, -1 failed for the session
GLuint prog, vao, vbo, tex, fbo;
bool fbo_ok;            // the RGBA8 target the frame is blitted into
GLint u_dst, u_crt, u_vig, u_grade, u_fx, u_img;
int tex_w, tex_h;

GLuint compile(GLenum type, const char *src)
{
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {0};
        glGetShaderInfoLog(sh, sizeof log - 1, nullptr, log);
        fprintf(stderr, "[MENU] post pass: shader did not compile: %s\n", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

bool init()
{
    if (state) return state > 0;
    state = -1;
    GLuint vs = compile(GL_VERTEX_SHADER, kVs), fs = compile(GL_FRAGMENT_SHADER, kFs);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        fprintf(stderr, "[MENU] post pass off for this session; the picture stays as drawn\n");
        return false;
    }
    prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512] = {0};
        glGetProgramInfoLog(prog, sizeof log - 1, nullptr, log);
        fprintf(stderr, "[MENU] post pass: link failed: %s\n", log);
        glDeleteProgram(prog);
        prog = 0;
        return false;
    }
    u_dst = glGetUniformLocation(prog, "u_dst");
    u_crt = glGetUniformLocation(prog, "u_crt");
    u_vig = glGetUniformLocation(prog, "u_vig");
    u_grade = glGetUniformLocation(prog, "u_grade");
    u_fx = glGetUniformLocation(prog, "u_fx");
    u_img = glGetUniformLocation(prog, "image");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenTextures(1, &tex);
    glGenFramebuffers(1, &fbo);
    GLint old_tex = 0, old_vao = 0, old_buf = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_tex);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_buf);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, 4 * 6 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void *)(4 * sizeof(float)));
    glBindVertexArray((GLuint)old_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)old_buf);
    glBindTexture(GL_TEXTURE_2D, (GLuint)old_tex);
    state = 1;
    fprintf(stderr, "[MENU] post pass ready (Graphics: CRT FILTER / VIGNETTE / ANTI-ALIASING / SHARPEN)\n");
    return true;
}

/* Over the picture rect (top-left origin, frame pixels) of a fw x fh
 * window. */
void present(int fw, int fh)
{
    int crt = dk_ui_post_crt(), vig = dk_ui_post_vig();
    int aa = dk_ui_post_aa(), sharp = dk_ui_post_sharp();
    if (!crt && !vig && !aa && !sharp) return;
    int x = g_pic[0], y = g_pic[1], w = g_pic[2], h = g_pic[3];
    if (w <= 0 || h <= 0) { x = 0; y = 0; w = fw; h = fh; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > fw) w = fw - x;
    if (y + h > fh) h = fh - y;
    if (w <= 0 || h <= 0 || !init()) return;

    GLint o_prog, o_tex, o_active, o_vao, o_buf, o_read, o_draw, o_vp[4], o_sc[4];
    GLboolean o_blend = glIsEnabled(GL_BLEND), o_scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean o_depth = glIsEnabled(GL_DEPTH_TEST), o_cull = glIsEnabled(GL_CULL_FACE);
    GLboolean o_stencil = glIsEnabled(GL_STENCIL_TEST);
    GLboolean o_mask[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &o_prog);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &o_active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &o_tex);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &o_vao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &o_buf);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &o_read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &o_draw);
    glGetIntegerv(GL_VIEWPORT, o_vp);
    glGetIntegerv(GL_SCISSOR_BOX, o_sc);
    glGetBooleanv(GL_COLOR_WRITEMASK, o_mask);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, tex);
    /* 0.2.9: the frame is taken by a blit into the pass's own RGBA8
     * texture, not by glCopyTexSubImage2D. GL ES refuses a copy into a
     * texture with a channel the window lacks, and an Android window is
     * usually RGB with no alpha (or 565), so on a phone the old copy into
     * RGBA8 failed and the pass drew an empty texture over the game: a
     * black picture whenever any of the four was on. A blit converts
     * between colour formats (the same call already puts the game's
     * frame on the screen, sdl_present). Should it be refused anyway,
     * an unsized GL_RGB copy (accepted from any colour window) is
     * tried; and should that fail too, the pass turns itself off for
     * the session and the picture is left as the game drew it. */
    while (glGetError() != GL_NO_ERROR) {}
    if (tex_w != w || tex_h != h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        tex_w = w; tex_h = h;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        fbo_ok = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        if (!fbo_ok) fprintf(stderr, "[MENU] post pass: no RGBA8 target here; copying instead\n");
    }
    const int gy = fh - y - h;   // GL's rows count up from the bottom
    GLenum e = GL_NO_ERROR;
    if (fbo_ok) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glBlitFramebuffer(x, gy, x + w, gy + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        e = glGetError();
        if (e != GL_NO_ERROR) {
            fprintf(stderr, "[MENU] post pass: the frame blit was refused (0x%04X); copying instead\n", e);
            fbo_ok = false;
        }
    }
    if (!fbo_ok) {
        glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, x, gy, w, h, 0);
        e = glGetError();
        /* The texture is no longer the FBO's RGBA8 one: sized again
         * (and the FBO tried again) only if the picture's size changes. */
    }
    if (e != GL_NO_ERROR) {
        fprintf(stderr, "[MENU] post pass: the frame copy failed too (0x%04X); post pass off for this session\n", e);
        state = -1;
        glBindTexture(GL_TEXTURE_2D, (GLuint)o_tex);
        glActiveTexture((GLenum)o_active);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)o_read);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)o_draw);
        return;
    }

    const float x0 = (float)x, y0 = (float)y, x1 = x0 + (float)w, y1 = y0 + (float)h;
    const float px[4] = { x0, x1, x0, x1 }, py[4] = { y0, y0, y1, y1 };
    const float pu[4] = { 0.0f, 1.0f, 0.0f, 1.0f }, pv[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
    float v[24];
    for (int i = 0; i < 4; i++) {
        v[i * 6 + 0] = px[i] * 2.0f / (float)fw - 1.0f;
        v[i * 6 + 1] = 1.0f - py[i] * 2.0f / (float)fh;
        v[i * 6 + 2] = pu[i];
        v[i * 6 + 3] = pv[i];
        v[i * 6 + 4] = px[i];
        v[i * 6 + 5] = py[i];
    }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof v, v);
    glUseProgram(prog);
    glUniform1i(u_img, 0);
    glUniform4f(u_dst, x0, y0, (float)w, (float)h);
    glUniform4f(u_crt, 2.0f * (float)fh / 720.0f, k_crt[crt][0], k_crt[crt][1], k_crt[crt][2]);
    glUniform4f(u_vig, k_vig[vig], kVigExp, kVigRad, 0.0f);
    glUniform4f(u_grade, k_grade[crt][0], k_grade[crt][1], 0.0f, 0.0f);
    glUniform4f(u_fx, 1.0f / (float)w, 1.0f / (float)h, aa ? 1.0f : 0.0f, k_sharp[sharp]);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glViewport(0, 0, fw, fh);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glUseProgram((GLuint)o_prog);
    glBindTexture(GL_TEXTURE_2D, (GLuint)o_tex);
    glActiveTexture((GLenum)o_active);
    glBindVertexArray((GLuint)o_vao);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)o_buf);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)o_read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)o_draw);
    glViewport(o_vp[0], o_vp[1], o_vp[2], o_vp[3]);
    glScissor(o_sc[0], o_sc[1], o_sc[2], o_sc[3]);
    glColorMask(o_mask[0], o_mask[1], o_mask[2], o_mask[3]);
    if (o_blend) glEnable(GL_BLEND);
    if (o_scissor) glEnable(GL_SCISSOR_TEST);
    if (o_depth) glEnable(GL_DEPTH_TEST);
    if (o_cull) glEnable(GL_CULL_FACE);
    if (o_stencil) glEnable(GL_STENCIL_TEST);
}

}  // namespace post

/* ── The frame counter ─────────────────────────────────────────────────
 * nv2a_gl hands over "N fps" twice a second (xbox_MenuCorner) when the
 * counter is on; the Switch's two extras are added here: the longest
 * frame since the last line (FRAME TIME), and the game's draws per frame
 * (DRAWS). The ImGui overlay draws the line in the picture's corner. */
namespace corner {
std::mutex mu;
char line[96];
Uint64 last_ns, worst_ns;    // the frame gaps, measured at each present
unsigned last_frames, last_draws;
}

static void corner_tick(void)
{
    Uint64 now = SDL_GetPerformanceCounter();
    if (corner::last_ns) {
        Uint64 gap = now - corner::last_ns;
        if (gap > corner::worst_ns) corner::worst_ns = gap;
    }
    corner::last_ns = now;
}

/* ── menu_sdl.h's entry points, for nv2a_gl.c ──────────────────────── */

int xbox_MenuInit(SDL_Window *window, void *, const char *gpu, const char *gl)
{
    g_win = window;
    fprintf(stderr, "[MENU] Encore menu on GL ES (%s, %s)\n", gpu ? gpu : "?", gl ? gl : "?");
    return 1;
}

int xbox_MenuEvent(const SDL_Event *ev)
{
    /* The phone's Back: opens the menu in game, shuts it when open. */
    if ((ev->type == SDL_KEYDOWN || ev->type == SDL_KEYUP)
        && (ev->key.keysym.scancode == SDL_SCANCODE_AC_BACK || ev->key.keysym.sym == SDLK_AC_BACK)) {
        /* Handed to the thread that draws the menu (it owns the
         * menu's state), where it opens a closed menu and otherwise
         * steps back: a choice list first, then a dialog, then the
         * menu itself, as Phantom Tracks' back() does. */
        if (ev->type == SDL_KEYDOWN && !ev->key.repeat)
            g_want_back.store(1, std::memory_order_release);
        return 1;
    }
    /* While it is open, the keyboard is the menu's. */
    if (xbox_MenuIsOpen() > 0 && (ev->type == SDL_KEYDOWN || ev->type == SDL_KEYUP))
        return 1;
    return 0;
}

void xbox_MenuFrame(void) {}

/* Opening or closing from the activity's thread (the on-screen gear):
 * applied here, on the thread that draws the menu and owns its state,
 * since opening scans the custom tracks and seeds the pages. */
static std::atomic<int> g_want_open{-1};
void encore_menu_request_open(int on) { g_want_open.store(on ? 1 : 0, std::memory_order_release); }
/* The pad's menu button (xinput_device.c's menu_button_tick, polled on
 * the game's thread): a toggle, applied here like the gear's. */
static std::atomic<int> g_want_toggle{0};
void encore_menu_request_toggle(void) { g_want_toggle.store(1, std::memory_order_release); }

void xbox_MenuDraw(void)
{
    int want = g_want_open.exchange(-1, std::memory_order_acq_rel);
    if (want >= 0 && want != xbox_MenuIsOpen()) xbox_MenuSetOpen(want);
    if (g_want_toggle.exchange(0, std::memory_order_acq_rel)) xbox_MenuSetOpen(!xbox_MenuIsOpen());
    if (g_want_back.exchange(0, std::memory_order_acq_rel)) {
        if (!xbox_MenuIsOpen()) xbox_MenuSetOpen(1);
        else dk_imgui_menu_back();
    }
    /* Whether a controller is in, for the footer; looked at twice a
     * second, not every frame. */
    if ((g_frames.load() & 31u) == 0) {
        int pad = 0;
        for (int i = 0, n = SDL_NumJoysticks(); i < n && !pad; i++)
            pad = SDL_IsGameController(i) ? 1 : 0;
        g_pad_seen.store(pad, std::memory_order_relaxed);
    }
    int w = 0, h = 0;
    if (g_win) SDL_GL_GetDrawableSize(g_win, &w, &h);
    if (w <= 0 || h <= 0) return;
    g_fb_w.store(w);
    g_fb_h.store(h);
    g_frames.fetch_add(1);
    corner_tick();
    post::present(w, h);
    nv2a_dk_menu_draw();
}

void xbox_MenuBusy(const char *, int, int) {}
void xbox_MenuCorner(const char *text)
{
    char buf[96];
    buf[0] = 0;
    if (text && *text) {
        size_t n = (size_t)snprintf(buf, sizeof buf, "%s", text);
        if (dk_ui_fps_ms_state() && n < sizeof buf) {
            double ms = (double)corner::worst_ns * 1000.0 / (double)SDL_GetPerformanceFrequency();
            n += (size_t)snprintf(buf + n, sizeof buf - n, "  %.1f MS", ms);
        }
        if (dk_ui_fps_drw_state() && n < sizeof buf) {
            unsigned f = g_frames.load(), d = nv2a_gl_draws ? nv2a_gl_draws() : 0;
            unsigned df = f - corner::last_frames, dd = d - corner::last_draws;
            snprintf(buf + n, sizeof buf - n, "  %u DRAWS", df ? dd / df : 0u);
            corner::last_frames = f;
            corner::last_draws = d;
        }
    }
    corner::worst_ns = 0;
    std::lock_guard<std::mutex> lk(corner::mu);
    memcpy(corner::line, buf, sizeof buf);
}

/* For the overlay (nv2a_dk_menu_imgui.cpp): the counter's line, empty
 * when the counter is off. */
int dk_ui_corner_text(char *out, size_t cap)
{
    if (!out || !cap) return 0;
    std::lock_guard<std::mutex> lk(corner::mu);
    snprintf(out, cap, "%s", corner::line);
    return out[0] != 0;
}

}  // extern "C"
