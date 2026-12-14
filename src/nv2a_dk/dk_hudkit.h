/* The Remade HUD's drawing kit: every piece built from flat triangles in
 * code, so it is sharp at any render size and costs one draw call (all of
 * it untextured, it batches into a single ImGui draw list command).
 *
 * The look is a remake of the original's spirit (slanted plates, thick
 * black keylines, cel-shaded paint colours), drawn from scratch: no shape,
 * glyph or texture comes from the game or from another project.
 *
 * Plain C with no deko3d or ImGui dependency, so the same code draws the
 * HUD in game (nv2a_dk_menu_imgui.cpp) and the host mockup
 * (tools/switch/hud_mockup.c). */
#ifndef DK_HUDKIT_H
#define DK_HUDKIT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Colour is ImGui's packing (R in the low byte, A in the high byte), so a
 * vertex can go straight into an ImDrawList. */
typedef struct { float x, y; uint32_t col; } HkVert;

/* Triangles, three vertices each, written into caller-owned memory. A full
 * HUD stays well under HK_MAX_VERTS; past it, pieces are dropped, never
 * written out of bounds. */
#define HK_MAX_VERTS 12288
typedef struct { HkVert *v; int n, cap; } HkBuf;

/* What to draw. Each show_ flag means "the game would show its own piece
 * now"; a piece with its flag off is not drawn at all. */
typedef struct {
    int   show_health;
    float health;           /* 0..1 of this character's maximum */
    int   show_cans;
    int   cans, cans_cap;   /* cap 0: not known, the boost marks show full boosts only */
    int   show_speed;
    float speed;            /* 0..1 */
    int   boosting;
    int   show_score;
    uint32_t score;
    int   show_combo;
    uint32_t combo_points, combo_mult, tricks;
    int   show_tags;
    int   tags_done, tags_total;
    int   show_timer;
    float timer_s;
    int   show_soul;
    int   soul_no;
    char  group;            /* thousands separator: ',' '.' or ' ' */
} HkState;

/* Lay the HUD out for a w x h frame and append it to b. Pieces sit at the
 * frame's own edges, so a widescreen frame puts them in its corners rather
 * than in the middle 4:3. Returns the vertices written. */
int hk_draw(HkBuf *b, const HkState *s, float w, float h);

#ifdef __cplusplus
}
#endif
#endif
