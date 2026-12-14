/* The Remade HUD's drawing kit (dk_hudkit.h). */
#include "dk_hudkit.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- colour ------------------------------------------------------------- */

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

/* Yellow is the player's own (health, paint), cyan is movement and
 * progress, pink only while boosting, red only when health is low: each
 * colour answers one question at a glance. */
#define C_INK      RGBA(14, 14, 20, 255)
#define C_SHADOW   RGBA(0, 0, 0, 96)
#define C_PLATE_T  RGBA(40, 40, 52, 235)
#define C_PLATE_B  RGBA(22, 22, 30, 235)
#define C_EMPTY    RGBA(52, 52, 64, 220)
#define C_WHITE    RGBA(246, 246, 240, 255)
#define C_YEL_T    RGBA(255, 232, 92, 255)
#define C_YEL_B    RGBA(244, 172, 0, 255)
#define C_OCHRE    RGBA(150, 112, 30, 255)
#define C_RED_T    RGBA(255, 104, 88, 255)
#define C_RED_B    RGBA(210, 30, 36, 255)
#define C_CYAN_T   RGBA(120, 236, 255, 255)
#define C_CYAN_B   RGBA(20, 170, 230, 255)
#define C_PINK_T   RGBA(255, 130, 200, 255)
#define C_PINK_B   RGBA(236, 40, 140, 255)
#define C_GOLD     RGBA(255, 200, 40, 255)

/* ---- primitives ---------------------------------------------------------- */

static void tri(HkBuf *b, float x0, float y0, uint32_t c0, float x1, float y1, uint32_t c1,
                float x2, float y2, uint32_t c2)
{
    if (b->n + 3 > b->cap)
        return;
    b->v[b->n++] = (HkVert){ x0, y0, c0 };
    b->v[b->n++] = (HkVert){ x1, y1, c1 };
    b->v[b->n++] = (HkVert){ x2, y2, c2 };
}

/* Corners clockwise from top left; the top pair takes ct, the bottom cb,
 * which is the whole cel shade: a lit top fading to a shaded bottom. */
static void quad(HkBuf *b, const float p[8], uint32_t ct, uint32_t cb)
{
    tri(b, p[0], p[1], ct, p[2], p[3], ct, p[4], p[5], cb);
    tri(b, p[0], p[1], ct, p[4], p[5], cb, p[6], p[7], cb);
}

/* A plate leaning right by `lean` (its top shifted right of its bottom),
 * the slant every piece shares so the HUD reads as moving forward. */
static void para(float out[8], float x, float y, float w, float h, float lean)
{
    out[0] = x + lean; out[1] = y;
    out[2] = x + w + lean; out[3] = y;
    out[4] = x + w; out[5] = y + h;
    out[6] = x; out[7] = y + h;
}

/* Grown by k on every side for the keyline; the lean is kept by moving the
 * two horizontal edges along the slant rather than straight up and down. */
static void para_grow(float out[8], const float p[8], float k, float lean_per_h)
{
    float dx = k * lean_per_h;
    out[0] = p[0] - k + dx; out[1] = p[1] - k;
    out[2] = p[2] + k + dx; out[3] = p[3] - k;
    out[4] = p[4] + k - dx; out[5] = p[5] + k;
    out[6] = p[6] - k - dx; out[7] = p[7] + k;
}

/* Shadow, keyline, then the paint: the order the eye reads a sticker. */
static void plate(HkBuf *b, float x, float y, float w, float h, float lean, float k,
                  uint32_t ct, uint32_t cb)
{
    float p[8], g[8], s[8];
    int i;
    para(p, x, y, w, h, lean);
    para_grow(g, p, k, lean / h);
    for (i = 0; i < 8; i++)
        s[i] = g[i] + k * 1.6f;
    quad(b, s, C_SHADOW, C_SHADOW);
    quad(b, g, C_INK, C_INK);
    quad(b, p, ct, cb);
}

static void disc(HkBuf *b, float cx, float cy, float rx, float ry, uint32_t ct, uint32_t cb)
{
    enum { N = 20 };
    int i;
    for (i = 0; i < N; i++) {
        float a0 = 6.2831853f * i / N, a1 = 6.2831853f * (i + 1) / N;
        float y0 = cy + ry * sinf(a0), y1 = cy + ry * sinf(a1);
        float t0 = (y0 - (cy - ry)) / (2 * ry), t1 = (y1 - (cy - ry)) / (2 * ry);
        uint32_t c0 = t0 < 0.5f ? ct : cb, c1 = t1 < 0.5f ? ct : cb;
        tri(b, cx, cy, ct, cx + rx * cosf(a0), y0, c0, cx + rx * cosf(a1), y1, c1);
    }
}

/* One stroke of the lettering: a band of width t around the segment, its
 * ends pushed out by half of t so that joined strokes meet with no notch. */
static void stroke(HkBuf *b, float x0, float y0, float x1, float y1, float t, uint32_t c)
{
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy), p[8];
    float ux, uy, nx, ny;
    if (l < 1e-4f) { ux = 1; uy = 0; } else { ux = dx / l; uy = dy / l; }
    nx = -uy * t * 0.5f; ny = ux * t * 0.5f;
    x0 -= ux * t * 0.5f; y0 -= uy * t * 0.5f;
    x1 += ux * t * 0.5f; y1 += uy * t * 0.5f;
    p[0] = x0 + nx; p[1] = y0 + ny; p[2] = x1 + nx; p[3] = y1 + ny;
    p[4] = x1 - nx; p[5] = y1 - ny; p[6] = x0 - nx; p[7] = y0 - ny;
    quad(b, p, c, c);
}

/* ---- lettering ----------------------------------------------------------- */

/* Block capitals on a 4 x 6 grid: each glyph is strokes of grid points,
 * a stroke ending at -1 and the glyph at -2. Square and heavy so they stay
 * readable small and in motion; the slant comes from the drawing, not the
 * glyph, so every letter leans by the same amount. */
static const signed char g_digits[10][32] = {
    { 0,0, 4,0, 4,6, 0,6, 0,0, -1, -2 },
    { 1,1, 2,0, 2,6, -1, 1,6, 3,6, -1, -2 },
    { 0,0, 4,0, 4,3, 0,3, 0,6, 4,6, -1, -2 },
    { 0,0, 4,0, 4,6, 0,6, -1, 1,3, 4,3, -1, -2 },
    { 0,0, 0,3, 4,3, -1, 3,0, 3,6, -1, -2 },
    { 4,0, 0,0, 0,3, 4,3, 4,6, 0,6, -1, -2 },
    { 4,0, 0,0, 0,6, 4,6, 4,3, 0,3, -1, -2 },
    { 0,0, 4,0, 4,1, 1,6, -1, -2 },
    { 0,0, 4,0, 4,6, 0,6, 0,0, -1, 0,3, 4,3, -1, -2 },
    { 4,3, 0,3, 0,0, 4,0, 4,6, 0,6, -1, -2 },
};
static const signed char g_upper[26][32] = {
    { 0,6, 0,0, 4,0, 4,6, -1, 0,3, 4,3, -1, -2 },                       /* A */
    { 0,0, 3,0, 4,1, 4,2, 3,3, 4,4, 4,6, 0,6, 0,0, -1, 0,3, 3,3, -1, -2 }, /* B */
    { 4,0, 0,0, 0,6, 4,6, -1, -2 },                                     /* C */
    { 0,0, 3,0, 4,1, 4,5, 3,6, 0,6, 0,0, -1, -2 },                      /* D */
    { 4,0, 0,0, 0,6, 4,6, -1, 0,3, 3,3, -1, -2 },                       /* E */
    { 4,0, 0,0, 0,6, -1, 0,3, 3,3, -1, -2 },                            /* F */
    { 4,0, 0,0, 0,6, 4,6, 4,3, 2,3, -1, -2 },                           /* G */
    { 0,0, 0,6, -1, 4,0, 4,6, -1, 0,3, 4,3, -1, -2 },                   /* H */
    { 0,0, 4,0, -1, 2,0, 2,6, -1, 0,6, 4,6, -1, -2 },                   /* I */
    { 4,0, 4,6, 0,6, 0,4, -1, -2 },                                     /* J */
    { 0,0, 0,6, -1, 4,0, 1,3, 4,6, -1, 0,3, 1,3, -1, -2 },              /* K */
    { 0,0, 0,6, 4,6, -1, -2 },                                          /* L */
    { 0,6, 0,0, 2,3, 4,0, 4,6, -1, -2 },                                /* M */
    { 0,6, 0,0, 4,6, 4,0, -1, -2 },                                     /* N */
    { 0,0, 4,0, 4,6, 0,6, 0,0, -1, -2 },                                /* O */
    { 0,6, 0,0, 4,0, 4,3, 0,3, -1, -2 },                                /* P */
    { 0,0, 4,0, 4,6, 0,6, 0,0, -1, 2,4, 4,6, -1, -2 },                  /* Q */
    { 0,6, 0,0, 4,0, 4,3, 0,3, -1, 2,3, 4,6, -1, -2 },                  /* R */
    { 4,0, 0,0, 0,3, 4,3, 4,6, 0,6, -1, -2 },                           /* S */
    { 0,0, 4,0, -1, 2,0, 2,6, -1, -2 },                                 /* T */
    { 0,0, 0,6, 4,6, 4,0, -1, -2 },                                     /* U */
    { 0,0, 2,6, 4,0, -1, -2 },                                          /* V */
    { 0,0, 0,6, 2,3, 4,6, 4,0, -1, -2 },                                /* W */
    { 0,0, 4,6, -1, 4,0, 0,6, -1, -2 },                                 /* X */
    { 0,0, 2,3, 4,0, -1, 2,3, 2,6, -1, -2 },                            /* Y */
    { 0,0, 4,0, 0,6, 4,6, -1, -2 },                                     /* Z */
};

static const signed char *glyph(char c, float *adv)
{
    static const signed char lo_o[] = { 0,3, 3,3, 3,6, 0,6, 0,3, -1, -2 };
    static const signed char times[] = { 0,3, 3,6, -1, 3,3, 0,6, -1, -2 };
    static const signed char slash[] = { 4,0, 0,6, -1, -2 };
    static const signed char dash[]  = { 0,3, 4,3, -1, -2 };
    static const signed char dot[]   = { 1,6, 1,6, -1, -2 };
    static const signed char comma[] = { 1,5, 0,7, -1, -2 };
    static const signed char colon[] = { 1,2, 1,2, -1, 1,5, 1,5, -1, -2 };
    *adv = 6.0f;
    if (c >= '0' && c <= '9') return g_digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return g_upper[c - 'A'];
    switch (c) {
    case 'o': *adv = 5.0f; return lo_o;
    case 'x': *adv = 5.0f; return times;
    case '/': return slash;
    case '-': return dash;
    case '.': *adv = 3.2f; return dot;
    case ',': *adv = 3.2f; return comma;
    case ':': *adv = 3.2f; return colon;
    default:  *adv = 4.0f; return NULL;     /* space and anything unknown */
    }
}

static float text_width(const char *s, float size)
{
    float u = size / 6.0f, w = 0, a;
    for (; *s; s++) {
        glyph(*s, &a);
        w += a * u;
    }
    return w > 0 ? w - 2.0f * u : 0;     /* no gap after the last glyph */
}

/* Lettering at (x, y) top left, `size` tall: once wide in ink for the
 * keyline, once in colour over it. Leans with the plates. */
static void text_pass(HkBuf *b, const char *s, float x, float y, float size, float t, uint32_t c)
{
    const float u = size / 6.0f, lean = 0.22f;
    float a;
    for (; *s; s++) {
        const signed char *g = glyph(*s, &a);
        while (g && *g != -2) {
            while (*g >= 0 && g[2] >= 0) {
                float x0 = x + g[0] * u + (6 - g[1]) * u * lean, y0 = y + g[1] * u;
                float x1 = x + g[2] * u + (6 - g[3]) * u * lean, y1 = y + g[3] * u;
                stroke(b, x0, y0, x1, y1, t, c);
                g += 2;
            }
            g += 3;     /* the stroke's last point and its -1 */
        }
        x += a * u;
    }
}

static float text(HkBuf *b, const char *s, float x, float y, float size, uint32_t c)
{
    const float t = size * 0.19f, k = size * 0.10f;
    text_pass(b, s, x + k * 0.9f, y + k * 1.1f, size, t + 2 * k, C_SHADOW);
    text_pass(b, s, x, y, size, t + 2 * k, C_INK);
    text_pass(b, s, x, y, size, t, c);
    return text_width(s, size);
}

static void grouped(char *out, size_t n, uint32_t v, char sep)
{
    char raw[16];
    int len = snprintf(raw, sizeof raw, "%u", v), i, o = 0;
    for (i = 0; i < len && o + 2 < (int)n; i++) {
        if (i && (len - i) % 3 == 0 && sep)
            out[o++] = sep;
        out[o++] = raw[i];
    }
    out[o] = 0;
}

/* ---- the pieces ---------------------------------------------------------- */

/* Positions are in u, 1/480 of the frame's height: the original's own
 * scale, so a piece takes the same share of the screen at every
 * resolution. x is measured from the frame's left or right edge. */

static void health_bar(HkBuf *b, const HkState *s, float w, float u)
{
    enum { SEGS = 16 };
    const float bw = 176 * u, bh = 15 * u, lean = 5 * u, k = 2.2f * u;
    const float x = w - 24 * u - bw - lean, y = 20 * u;
    float hp = s->health < 0 ? 0 : s->health > 1 ? 1 : s->health;
    int lit = (int)ceilf(hp * SEGS - 0.001f), i;
    int low = hp < 0.25f;
    plate(b, x - 4 * u, y - 4 * u, bw + 8 * u, bh + 8 * u, lean + 1.3f * u, k, C_PLATE_T, C_PLATE_B);
    for (i = 0; i < SEGS; i++) {
        float sw = bw / SEGS, p[8];
        para(p, x + i * sw + 0.9f * u, y, sw - 1.8f * u, bh, lean);
        if (i < lit)
            quad(b, p, low ? C_RED_T : C_YEL_T, low ? C_RED_B : C_YEL_B);
        else
            quad(b, p, C_EMPTY, C_EMPTY);
    }
}

/* A spray can, drawn from primitives: body, shoulder, nozzle and a band.
 * Red when empty, yellow with paint, as a quick "can I spray?" read. */
static void can_icon(HkBuf *b, float x, float y, float u, int has)
{
    const float cw = 14 * u, ch = 24 * u, k = 2 * u;
    uint32_t t = has ? C_YEL_T : C_RED_T, bo = has ? C_YEL_B : C_RED_B;
    float p[8];
    para(p, x - k, y + 6 * u - k, cw + 2 * k, ch - 6 * u + 2 * k, 0);
    quad(b, p, C_INK, C_INK);
    disc(b, x + cw / 2, y + 6 * u, cw / 2 + k, 4 * u + k, C_INK, C_INK);
    para(p, x + cw * 0.35f - k, y - k, cw * 0.3f + 2 * k, 4 * u + 2 * k, 0);
    quad(b, p, C_INK, C_INK);
    para(p, x, y + 6 * u, cw, ch - 6 * u, 0);
    quad(b, p, t, bo);
    disc(b, x + cw / 2, y + 6 * u, cw / 2, 4 * u, C_WHITE, t);
    para(p, x + cw * 0.35f, y, cw * 0.3f, 4 * u, 0);
    quad(b, p, C_WHITE, C_WHITE);
    para(p, x, y + 14 * u, cw, 3.5f * u, 0);
    quad(b, p, C_INK, C_INK);
}

/* One chevron per boost (10 cans): bright when a boost's worth is in,
 * dull while it fills, dark when empty. */
static void chevron(HkBuf *b, float x, float y, float u, uint32_t ct, uint32_t cb)
{
    const float h = 16 * u, wd = 10 * u, th = 5 * u, k = 1.8f * u;
    float p[8];
    p[0] = x - k; p[1] = y - k; p[2] = x + th + k; p[3] = y - k;
    p[4] = x + wd + th + k; p[5] = y + h / 2; p[6] = x + wd - k; p[7] = y + h / 2;
    quad(b, p, C_INK, C_INK);
    p[0] = x + wd - k; p[1] = y + h / 2; p[2] = x + wd + th + k; p[3] = y + h / 2;
    p[4] = x + th + k; p[5] = y + h + k; p[6] = x - k; p[7] = y + h + k;
    quad(b, p, C_INK, C_INK);
    p[0] = x; p[1] = y; p[2] = x + th; p[3] = y;
    p[4] = x + wd + th; p[5] = y + h / 2; p[6] = x + wd; p[7] = y + h / 2;
    quad(b, p, ct, cb);
    p[0] = x + wd; p[1] = y + h / 2; p[2] = x + wd + th; p[3] = y + h / 2;
    p[4] = x + th; p[5] = y + h; p[6] = x; p[7] = y + h;
    quad(b, p, cb, cb);
}

static void cans_row(HkBuf *b, const HkState *s, float w, float u)
{
    char num[16], cap[16];
    float x, y = 48 * u, nw, cw = 0;
    int boosts = s->cans_cap > 0 ? (s->cans_cap + 9) / 10 : s->cans / 10, i;
    if (boosts > 4) boosts = 4;
    snprintf(num, sizeof num, "%d", s->cans < 0 ? 0 : s->cans);
    cap[0] = 0;
    if (s->cans_cap > 0)
        snprintf(cap, sizeof cap, "/%d", s->cans_cap);
    nw = text_width(num, 20 * u);
    if (cap[0])
        cw = text_width(cap, 11 * u) + 3 * u;
    /* Laid out from the right edge inward, so the row stays flush with
     * the health bar whatever the count's width. */
    x = w - 26 * u - boosts * 17 * u;
    for (i = 0; i < boosts; i++) {
        int filled = s->cans >= (i + 1) * 10, filling = s->cans > i * 10;
        chevron(b, x + i * 17 * u, y + 4 * u, u,
                filled ? C_YEL_T : filling ? C_OCHRE : C_EMPTY,
                filled ? C_YEL_B : filling ? C_OCHRE : C_EMPTY);
    }
    x -= (cap[0] ? 8 : 14) * u + cw;
    if (cap[0])
        text(b, cap, x + 3 * u, y + 11 * u, 11 * u, C_WHITE);
    x -= nw;
    text(b, num, x, y + 2 * u, 20 * u, C_WHITE);
    can_icon(b, x - 24 * u, y - 1 * u, u, s->cans > 0);
}

/* Ten rising bars: speed reads as height, the way a level meter does. */
static void speed_meter(HkBuf *b, const HkState *s, float w, float h, float u)
{
    enum { BARS = 10 };
    const float bw = 11 * u, gap = 3.5f * u, maxh = 36 * u, lean = 4 * u;
    const float x0 = w - 26 * u - BARS * (bw + gap), base = h - 22 * u;
    float sp = s->speed < 0 ? 0 : s->speed > 1 ? 1 : s->speed;
    int lit = (int)(sp * BARS + 0.5f), i;
    plate(b, x0 - 6 * u, base + 2 * u, BARS * (bw + gap) + 8 * u, 6 * u, 3 * u, 2 * u,
          C_PLATE_T, C_PLATE_B);
    for (i = 0; i < BARS; i++) {
        float bh = maxh * (0.30f + 0.70f * (i + 1) / BARS), p[8], g[8];
        para(p, x0 + i * (bw + gap), base - bh, bw, bh, lean);
        para_grow(g, p, 1.8f * u, lean / bh);
        quad(b, g, C_INK, C_INK);
        if (i < lit)
            quad(b, p, s->boosting ? C_PINK_T : C_CYAN_T, s->boosting ? C_PINK_B : C_CYAN_B);
        else
            quad(b, p, C_EMPTY, C_EMPTY);
    }
}

static void score_block(HkBuf *b, const HkState *s, float u)
{
    char num[24], line[48];
    const float x = 24 * u, y = 18 * u, sz = 22 * u;
    float tw;
    grouped(num, sizeof num, s->score, s->group);
    tw = text_width(num, sz);
    plate(b, x - 6 * u, y - 5 * u, tw + 22 * u, sz + 10 * u, 6 * u, 2.2f * u, C_PLATE_T, C_PLATE_B);
    text(b, num, x + 4 * u, y, sz, C_WHITE);
    if (s->show_combo) {
        char pts[24];
        float yy = y + sz + 14 * u, pw;
        grouped(pts, sizeof pts, s->combo_points, s->group);
        pw = text(b, pts, x + 6 * u, yy, 15 * u, C_GOLD);
        snprintf(line, sizeof line, "x%u", s->combo_mult);
        text(b, line, x + 6 * u + pw + 6 * u, yy, 15 * u, C_PINK_T);
        snprintf(line, sizeof line, "%u TRICKS", s->tricks);
        text(b, line, x + 10 * u, yy + 22 * u, 10 * u, C_WHITE);
    }
}

/* A drop of paint on a cyan tile: "a tag to spray", drawn as an idea, not
 * as any marker the game shows. */
static void tag_icon(HkBuf *b, float x, float y, float u)
{
    float p[8];
    plate(b, x, y, 22 * u, 22 * u, 3 * u, 2 * u, C_CYAN_T, C_CYAN_B);
    disc(b, x + 12.5f * u, y + 9 * u, 6 * u, 6 * u, C_INK, C_INK);
    p[0] = x + 10 * u; p[1] = y + 12 * u; p[2] = x + 15 * u; p[3] = y + 12 * u;
    p[4] = x + 13 * u; p[5] = y + 19 * u; p[6] = x + 12 * u; p[7] = y + 19 * u;
    quad(b, p, C_INK, C_INK);
    disc(b, x + 12.5f * u, y + 9 * u, 3.4f * u, 3.4f * u, C_WHITE, C_WHITE);
}

static void tags_block(HkBuf *b, const HkState *s, float h, float u)
{
    char t[24];
    const float x = 26 * u, y = h - 46 * u;
    int all = s->tags_total > 0 && s->tags_done >= s->tags_total;
    tag_icon(b, x, y, u);
    snprintf(t, sizeof t, "%d/%d", s->tags_done, s->tags_total);
    text(b, t, x + 32 * u, y + 3 * u, 16 * u, all ? C_CYAN_T : C_WHITE);
}

static void timer_block(HkBuf *b, const HkState *s, float w, float u)
{
    char big[16], small[8];
    float t = s->timer_s < 0 ? 0 : s->timer_s, bw, sw;
    unsigned cs = (unsigned)(t * 100.0f + 0.5f);
    snprintf(big, sizeof big, "%u:%02u", cs / 6000u, (cs / 100u) % 60u);
    snprintf(small, sizeof small, ".%02u", cs % 100u);
    bw = text_width("0:00", 22 * u);       /* a fixed width, so ticking never shifts it */
    sw = text_width(".00", 12 * u);
    {
        float x = w / 2 - (bw + sw + 6 * u) / 2, y = 16 * u;
        plate(b, x - 12 * u, y - 5 * u, bw + sw + 30 * u, 32 * u, 6 * u, 2.2f * u,
              C_PLATE_T, C_PLATE_B);
        text(b, big, x, y, 22 * u, C_CYAN_T);
        text(b, small, x + bw + 6 * u, y, 12 * u, C_CYAN_T);
    }
}

static void soul_block(HkBuf *b, const HkState *s, float w, float h, float u)
{
    char t[24];
    float tw;
    snprintf(t, sizeof t, "GET No.%d", s->soul_no);
    tw = text_width(t, 24 * u);
    plate(b, w / 2 - tw / 2 - 18 * u, h * 0.36f - 8 * u, tw + 36 * u, 40 * u, 8 * u, 2.6f * u,
          C_YEL_T, C_YEL_B);
    text_pass(b, t, w / 2 - tw / 2 + 4 * u, h * 0.36f + 1 * u, 24 * u, 24 * u * 0.19f, C_INK);
}

int hk_draw(HkBuf *b, const HkState *s, float w, float h)
{
    const float u = h / 480.0f;
    int n0 = b->n;
    if (s->show_score)  score_block(b, s, u);
    if (s->show_timer)  timer_block(b, s, w, u);
    if (s->show_health) health_bar(b, s, w, u);
    if (s->show_cans)   cans_row(b, s, w, u);
    if (s->show_tags)   tags_block(b, s, h, u);
    if (s->show_speed)  speed_meter(b, s, w, h, u);
    if (s->show_soul)   soul_block(b, s, w, h, u);
    return b->n - n0;
}
