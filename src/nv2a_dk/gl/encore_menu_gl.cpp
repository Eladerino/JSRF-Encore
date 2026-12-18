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
 *     is handed to the front-end once a frame (dk_ui_pointer).
 *   - Renderer settings the GL renderer has no counterpart for (the
 *     Switch's post pass, its resolution scale and its GPU diagnostics)
 *     answer "off" and ignore requests; dk_ui_has() lets the core hide
 *     their rows.
 */
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL.h>

#include "imgui.h"
#include "imgui_impl_opengl3.h"

#include "encore_menu_gl.h"
extern "C" {
#include "nv2a_dk_ui.h"
}

extern "C" {
void nv2a_dk_menu_draw(void);
void xbox_music_mix_select(int mix) __attribute__((weak));
int  nv_window_pref_show_fps(void) __attribute__((weak));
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
std::atomic<float> g_tx{0.0f}, g_ty{0.0f};
std::atomic<int> g_tdown{0}, g_tseen{0};

}  // namespace

/* ── The front-end's backend (nv2a_dk_imgui_dk.h on the Switch) ─────── */

bool dk_imgui_backend_init(void)
{
    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        fprintf(stderr, "[MENU] Encore menu: the OpenGL ES backend did not start\n");
        return false;
    }
    ImGui::GetIO().BackendPlatformName = "jsrf_android";
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_IsTouchScreen;
    return true;
}

void dk_imgui_render(ImDrawData *d, int, int)
{
    ImGui_ImplOpenGL3_RenderDrawData(d);
}

/* ── Host hooks for the front-end (weak there) ─────────────────────── */

extern "C" void dk_ui_menu_panel(int fb_w, int fb_h, float *x, float *y, float *w, float *h)
{
    /* The right side of a landscape screen: about 56% of the width,
     * the full height less a margin, the game visible on the left.
     * A portrait screen (or a very narrow one) keeps the centred panel. */
    if (fb_w <= fb_h) return;
    const float m = fb_h * 0.04f;
    *w = fb_w * 0.56f;
    if (*w < fb_h * 0.95f) *w = fb_h * 0.95f;
    if (*w > fb_w - 2.0f * m) *w = fb_w - 2.0f * m;
    *h = fb_h - 2.0f * m;
    *x = fb_w - *w - m;
    *y = m;
}

extern "C" int dk_ui_pointer(float *x, float *y, int *down)
{
    if (!g_tseen.load(std::memory_order_acquire)) return 0;
    *x = g_tx.load(std::memory_order_relaxed) * float(g_fb_w.load());
    *y = g_ty.load(std::memory_order_relaxed) * float(g_fb_h.load());
    *down = g_tdown.load(std::memory_order_acquire);
    return 1;
}

extern "C" void encore_menu_touch(float fx, float fy, int down)
{
    g_tx.store(fx, std::memory_order_relaxed);
    g_ty.store(fy, std::memory_order_relaxed);
    g_tdown.store(down ? 1 : 0, std::memory_order_release);
    g_tseen.store(1, std::memory_order_release);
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

/* Features this host has: the core hides the rows of the rest. */
int dk_ui_has(const char *what)
{
    static const char *const k_no[] = {
        "scale", "post", "aniso", "gpu_diag", "clock_floor", nullptr
    };
    for (int i = 0; k_no[i]; i++)
        if (!strcmp(what, k_no[i])) return 0;
    return 1;
}

int         dk_ui_scale_choice(void) { return 0; }
float       dk_ui_scale_fixed(void) { return -1.0f; }
const char *dk_ui_scale_name(void) { return "AUTO"; }
int         dk_ui_fps_state(void)
{
    int v = g_fps_on.load();
    if (v < 0) v = nv_window_pref_show_fps ? nv_window_pref_show_fps() : 0;
    return v;
}
int         dk_ui_fps_ms_state(void) { return 0; }
int         dk_ui_fps_drw_state(void) { return 0; }
int         dk_ui_aniso_index(void) { return 0; }
int         dk_ui_post_crt(void) { return 0; }
void        dk_ui_set_post_crt(int) {}
int         dk_ui_post_vig(void) { return 0; }
void        dk_ui_set_post_vig(int) {}
int         dk_ui_post_aa(void) { return 0; }
void        dk_ui_set_post_aa(int) {}
int         dk_ui_post_sharp(void) { return 0; }
void        dk_ui_set_post_sharp(int) {}
unsigned    dk_ui_frames(void) { return g_frames.load(); }
unsigned    dk_ui_draws(void) { return 0; }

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
void dk_ui_request_fps(int on) { g_fps_on.store(on ? 1 : 0); }
void dk_ui_request_fps_ms(int) {}
void dk_ui_request_fps_drw(int) {}
void dk_ui_request_music(int mix)
{
    if (mix >= 0 && mix <= 18 && xbox_music_mix_select) xbox_music_mix_select(mix);
}
void dk_ui_request_fps_cap(int) {}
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
        if (ev->type == SDL_KEYDOWN && !ev->key.repeat)
            xbox_MenuSetOpen(!xbox_MenuIsOpen());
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

void xbox_MenuDraw(void)
{
    int want = g_want_open.exchange(-1, std::memory_order_acq_rel);
    if (want >= 0 && want != xbox_MenuIsOpen()) xbox_MenuSetOpen(want);
    int w = 0, h = 0;
    if (g_win) SDL_GL_GetDrawableSize(g_win, &w, &h);
    if (w <= 0 || h <= 0) return;
    g_fb_w.store(w);
    g_fb_h.store(h);
    g_frames.fetch_add(1);
    nv2a_dk_menu_draw();
}

void xbox_MenuBusy(const char *, int, int) {}
void xbox_MenuCorner(const char *) {}

}  // extern "C"
