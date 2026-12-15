/* The Remade HUD's drawing kit (dk_hudkit.h). */
#include "dk_hudkit.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- colour ------------------------------------------------------------- */

#define RGBA(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)

/* Colour has a job, so each one answers a single question at a glance:
 * yellow is the player's own (health, paint, a boost ready), cyan is
 * movement and progress (speed, tags, laps), red only danger (health under
 * a quarter), pink only while a boost runs. Black carries everything else,
 * as the frame does on the game's own screens. */
#define C_INK      RGBA(12, 12, 18, 255)
#define C_SHADOW   RGBA(0, 0, 0, 110)
#define C_STRIP    RGBA(10, 10, 14, 228)
#define C_EMPTY    RGBA(58, 60, 70, 235)
#define C_DIM      RGBA(96, 98, 108, 255)
#define C_WHITE    RGBA(248, 248, 242, 255)
#define C_YEL_T    RGBA(255, 230, 70, 255)
#define C_YEL_B    RGBA(246, 172, 0, 255)
#define C_OCHRE    RGBA(160, 118, 26, 255)
#define C_RED_T    RGBA(255, 108, 90, 255)
#define C_RED_B    RGBA(214, 30, 38, 255)
#define C_CYAN_T   RGBA(124, 238, 255, 255)
#define C_CYAN_B   RGBA(16, 172, 226, 255)
#define C_PINK_T   RGBA(255, 138, 206, 255)
#define C_PINK_B   RGBA(238, 40, 146, 255)

/* ---- primitives ---------------------------------------------------------- */

static void tri(HkBuf *b, float x0, float y0, uint32_t c0, float x1, float y1, uint32_t c1,
                float x2, float y2, uint32_t c2)
{
    if (b->n + 3 > b->cap) {
        b->dropped++;
        return;
    }
    b->v[b->n++] = (HkVert){ x0, y0, c0 };
    b->v[b->n++] = (HkVert){ x1, y1, c1 };
    b->v[b->n++] = (HkVert){ x2, y2, c2 };
}

/* Corners clockwise from top left; the top pair takes ct, the bottom cb,
 * which is the whole cel shade: a lit top running to a shaded bottom. */
static void quad(HkBuf *b, const float p[8], uint32_t ct, uint32_t cb)
{
    tri(b, p[0], p[1], ct, p[2], p[3], ct, p[4], p[5], cb);
    tri(b, p[0], p[1], ct, p[4], p[5], cb, p[6], p[7], cb);
}

/* A shape leaning right by `lean` (its top shifted right of its bottom):
 * the slant every piece shares, so the HUD reads as moving forward. */
static void para(float out[8], float x, float y, float w, float h, float lean)
{
    out[0] = x + lean; out[1] = y;
    out[2] = x + w + lean; out[3] = y;
    out[4] = x + w; out[5] = y + h;
    out[6] = x; out[7] = y + h;
}

/* Grown by k on every side for a keyline. The slanted sides move out
 * along their own normal, not sideways, so the line is k thick all round. */
static void para_grow(float out[8], const float p[8], float k, float lean_per_h)
{
    float side = k * sqrtf(1.0f + lean_per_h * lean_per_h), dx = k * lean_per_h;
    out[0] = p[0] - side + dx; out[1] = p[1] - k;
    out[2] = p[2] + side + dx; out[3] = p[3] - k;
    out[4] = p[4] + side - dx; out[5] = p[5] + k;
    out[6] = p[6] - side - dx; out[7] = p[7] + k;
}

static void offset(float out[8], const float p[8], float dx, float dy)
{
    int i;
    for (i = 0; i < 8; i += 2) {
        out[i] = p[i] + dx;
        out[i + 1] = p[i + 1] + dy;
    }
}

/* Shadow, keyline, then the paint: the order the eye reads a sticker. */
static void plate(HkBuf *b, float x, float y, float w, float h, float lean, float k,
                  uint32_t ct, uint32_t cb)
{
    float p[8], g[8], s[8];
    para(p, x, y, w, h, lean);
    para_grow(g, p, k, lean / h);
    offset(s, g, k * 1.4f, k * 1.4f);
    quad(b, s, C_SHADOW, C_SHADOW);
    quad(b, g, C_INK, C_INK);
    quad(b, p, ct, cb);
}

/* The black strip every label sits on, with three white bar marks at its
 * head: the game's own way of framing a line of text, drawn as a shape. */
static void strip(HkBuf *b, float x, float y, float w, float h, float u)
{
    float p[8], s[8];
    int i;
    para(p, x, y, w, h, h * 0.30f);
    offset(s, p, 1.6f * u, 1.6f * u);
    quad(b, s, C_SHADOW, C_SHADOW);
    quad(b, p, C_STRIP, C_STRIP);
    for (i = 0; i < 3; i++) {
        float m[8];
        para(m, x + 5 * u + i * 3.6f * u, y + h * 0.22f, 1.7f * u, h * 0.56f, h * 0.30f);
        quad(b, m, C_WHITE, C_WHITE);
    }
}

static void disc(HkBuf *b, float cx, float cy, float rx, float ry, uint32_t ct, uint32_t cb)
{
    enum { N = 24 };
    int i;
    for (i = 0; i < N; i++) {
        float a0 = 6.2831853f * i / N, a1 = 6.2831853f * (i + 1) / N;
        float y0 = cy + ry * sinf(a0), y1 = cy + ry * sinf(a1);
        uint32_t c0 = y0 < cy ? ct : cb, c1 = y1 < cy ? ct : cb;
        tri(b, cx, cy, ct, cx + rx * cosf(a0), y0, c0, cx + rx * cosf(a1), y1, c1);
    }
}

/* One stroke of the lettering: a band of width t along the segment. The
 * ends are left square and every point gets an octagon of the same
 * width (joint), whose flat sides lie along both the straight and the 45
 * degree strokes, so corners and cut corners join with no spike or notch. */
static void stroke(HkBuf *b, float x0, float y0, float x1, float y1, float t, uint32_t c)
{
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy), p[8];
    float nx, ny;
    if (l < 1e-4f)
        return;
    nx = -dy / l * t * 0.5f; ny = dx / l * t * 0.5f;
    p[0] = x0 + nx; p[1] = y0 + ny; p[2] = x1 + nx; p[3] = y1 + ny;
    p[4] = x1 - nx; p[5] = y1 - ny; p[6] = x0 - nx; p[7] = y0 - ny;
    quad(b, p, c, c);
}

static void joint(HkBuf *b, float x, float y, float t, uint32_t c)
{
    const float r = t * 0.5f / 0.9238795f;     /* flats at t/2: r cos 22.5 */
    float px[8], py[8];
    int i;
    for (i = 0; i < 8; i++) {
        float a = 0.3926991f + 0.7853982f * i;
        px[i] = x + r * cosf(a);
        py[i] = y + r * sinf(a);
    }
    for (i = 1; i < 7; i++)     /* a fan from one corner: six triangles */
        tri(b, px[0], py[0], c, px[i], py[i], c, px[i + 1], py[i + 1], c);
}

/* ---- lettering ----------------------------------------------------------- */

/* Block capitals on a 4 x 6 grid: each glyph is strokes of grid points, a
 * stroke ending at -1 and the glyph at -2. The digits have their top right
 * and bottom left corners cut, the same diagonal as the HUD's slant, which
 * is what makes them read as one set with the plates; a plain square zero
 * reads as a letter O at a glance. */
static const signed char g_digits[10][36] = {
    { 0,0, 3,0, 4,1, 4,6, 1,6, 0,5, 0,0, -1, -2 },
    { 0,1, 1,0, 1,6, -1, -2 },
    { 0,0, 3,0, 4,1, 4,3, 0,3, 0,6, 4,6, -1, -2 },
    { 0,0, 3,0, 4,1, 4,6, 1,6, 0,5, -1, 1,3, 4,3, -1, -2 },
    { 0,0, 0,3, 4,3, -1, 3,1, 3,6, -1, -2 },
    { 4,0, 0,0, 0,3, 3,3, 4,4, 4,6, 1,6, 0,5, -1, -2 },
    { 4,0, 0,0, 0,5, 1,6, 4,6, 4,3, 0,3, -1, -2 },
    { 0,0, 3,0, 4,1, 2,6, -1, -2 },
    { 0,0, 3,0, 4,1, 4,6, 1,6, 0,5, 0,0, -1, 0,3, 4,3, -1, -2 },
    { 4,3, 0,3, 0,0, 3,0, 4,1, 4,6, 1,6, 0,5, -1, -2 },
};
static const signed char g_upper[26][32] = {
    { 0,6, 0,1, 1,0, 4,0, 4,6, -1, 0,3, 4,3, -1, -2 },                  /* A */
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
    { 0,6, 0,0, 3,0, 4,1, 4,3, 0,3, -1, -2 },                           /* P */
    { 0,0, 4,0, 4,6, 0,6, 0,0, -1, 2,4, 4,6, -1, -2 },                  /* Q */
    { 0,6, 0,0, 3,0, 4,1, 4,3, 0,3, -1, 2,3, 4,6, -1, -2 },             /* R */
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
    static const signed char slash[] = { 3,0, 1,6, -1, -2 };
    static const signed char dash[]  = { 0,3, 4,3, -1, -2 };
    static const signed char dot[]   = { 1,6, 1,6, -1, -2 };
    static const signed char comma[] = { 1,5, 0,7, -1, -2 };
    static const signed char colon[] = { 1,2, 1,2, -1, 1,5, 1,5, -1, -2 };
    static const signed char bang[]  = { 1,0, 1,4, -1, 1,6, 1,6, -1, -2 };
    *adv = 6.0f;
    if (c == '1') *adv = 3.8f;     /* a narrow one keeps numbers from gapping */
    if (c >= '0' && c <= '9') return g_digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return g_upper[c - 'A'];
    switch (c) {
    case 'o': *adv = 5.0f; return lo_o;
    case 'x': *adv = 5.0f; return times;
    case '/': *adv = 5.0f; return slash;
    case '-': return dash;
    case '.': *adv = 3.2f; return dot;
    case ',': *adv = 3.2f; return comma;
    case ':': *adv = 3.2f; return colon;
    case '!': *adv = 3.2f; return bang;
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

#define LEAN 0.20f

static void text_pass(HkBuf *b, const char *s, float x, float y, float size, float t, uint32_t c)
{
    const float u = size / 6.0f;
    float a;
    for (; *s; s++) {
        const signed char *g = glyph(*s, &a);
        while (g && *g != -2) {
            float px = x + g[0] * u + (6 - g[1]) * u * LEAN, py = y + g[1] * u;
            joint(b, px, py, t, c);
            while (*g >= 0 && g[2] >= 0) {
                float qx = x + g[2] * u + (6 - g[3]) * u * LEAN, qy = y + g[3] * u;
                stroke(b, px, py, qx, qy, t, c);
                joint(b, qx, qy, t, c);
                px = qx; py = qy;
                g += 2;
            }
            g += 3;     /* the stroke's last point and its -1 */
        }
        x += a * u;
    }
}

/* Lettering at (x, y) top left, `size` tall: a drop shadow, a wide pass in
 * ink for the keyline, then the colour over it. Returns its width. */
static float text(HkBuf *b, const char *s, float x, float y, float size, uint32_t c)
{
    const float t = size * 0.23f, k = size * 0.09f;
    text_pass(b, s, x + k * 1.2f, y + k * 1.4f, size, t + 2 * k, C_SHADOW);
    text_pass(b, s, x, y, size, t + 2 * k, C_INK);
    text_pass(b, s, x, y, size, t, c);
    return text_width(s, size);
}

/* Flat lettering with no keyline, for text on a plate or a strip that
 * already gives the contrast. */
static float label(HkBuf *b, const char *s, float x, float y, float size, uint32_t c)
{
    text_pass(b, s, x, y, size, size * 0.21f, c);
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

/* ---- icons --------------------------------------------------------------- */

/* A square tile with its top right and bottom left corners cut, the same
 * cut as the digits: the frame for every pictogram. */
static void tile(HkBuf *b, float x, float y, float s, float u, uint32_t ct, uint32_t cb)
{
    const float c = s * 0.22f, k = 2.0f * u, lean = s * 0.12f;
    float p[12], g[12], sh[12];
    int i;
    /* Six corners, clockwise from top left; drawn as a fan from the first. */
    p[0] = x + lean;          p[1] = y;
    p[2] = x + s + lean - c;  p[3] = y;
    p[4] = x + s + lean;      p[5] = y + c;
    p[6] = x + s;             p[7] = y + s;
    p[8] = x + c;             p[9] = y + s;
    p[10] = x;                p[11] = y + s - c;
    for (i = 0; i < 12; i += 2) {
        float cx = x + s / 2 + lean / 2, cy = y + s / 2;
        float dx = p[i] - cx, dy = p[i + 1] - cy, l = sqrtf(dx * dx + dy * dy);
        g[i] = p[i] + dx / l * k * 1.3f;
        g[i + 1] = p[i + 1] + dy / l * k * 1.3f;
        sh[i] = g[i] + k * 1.4f;
        sh[i + 1] = g[i + 1] + k * 1.4f;
    }
    for (i = 2; i < 10; i += 2) {
        tri(b, sh[0], sh[1], C_SHADOW, sh[i], sh[i + 1], C_SHADOW, sh[i + 2], sh[i + 3], C_SHADOW);
        tri(b, g[0], g[1], C_INK, g[i], g[i + 1], C_INK, g[i + 2], g[i + 3], C_INK);
    }
    for (i = 2; i < 10; i += 2) {
        uint32_t c0 = p[1] < y + s / 2 ? ct : cb;
        uint32_t c1 = p[i + 1] < y + s / 2 ? ct : cb, c2 = p[i + 3] < y + s / 2 ? ct : cb;
        tri(b, p[0], p[1], c0, p[i], p[i + 1], c1, p[i + 2], p[i + 3], c2);
    }
}

/* A spray can in ink on the tile: body, shoulder, cap and nozzle, with
 * three dots of spray. Plain shapes, nothing traced. */
static void can_glyph(HkBuf *b, float x, float y, float s, uint32_t paint)
{
    const float cx = x + s * 0.47f, bw = s * 0.38f, top = y + s * 0.36f, bot = y + s * 0.86f;
    float p[8];
    para(p, cx - bw / 2, top, bw, bot - top, s * 0.06f);
    quad(b, p, C_INK, C_INK);
    disc(b, cx - bw / 2 + bw / 2 + s * 0.04f, top, bw / 2, s * 0.08f, C_INK, C_INK);
    para(p, cx - s * 0.06f, top - s * 0.17f, s * 0.13f, s * 0.12f, s * 0.02f);
    quad(b, p, C_INK, C_INK);
    /* A band of the tile's own paint across the body: the label. */
    para(p, cx - bw / 2 + s * 0.035f, top + s * 0.20f, bw - s * 0.07f, s * 0.09f, s * 0.012f);
    quad(b, p, paint, paint);
    disc(b, cx + s * 0.17f, top - s * 0.18f, s * 0.035f, s * 0.035f, C_INK, C_INK);
    disc(b, cx + s * 0.27f, top - s * 0.23f, s * 0.03f, s * 0.03f, C_INK, C_INK);
    disc(b, cx + s * 0.26f, top - s * 0.11f, s * 0.025f, s * 0.025f, C_INK, C_INK);
}

/* "A tag to spray here": a downward arrow over a ring on the ground, the
 * idea of the game's own 3D tag marker drawn as a flat sign. */
static void tag_glyph(HkBuf *b, float x, float y, float s, uint32_t bg)
{
    const float cx = x + s * 0.53f, k = s * 0.06f;
    float p[8];
    /* The ring, keyline first, then white, then the tile's colour inside. */
    disc(b, cx - s * 0.03f, y + s * 0.74f, s * 0.32f + k, s * 0.12f + k, C_INK, C_INK);
    disc(b, cx - s * 0.03f, y + s * 0.74f, s * 0.32f, s * 0.12f, C_WHITE, C_WHITE);
    disc(b, cx - s * 0.03f, y + s * 0.74f, s * 0.19f, s * 0.05f, bg, bg);
    /* The arrow: a stem and a head, ink-grown then white. */
    para(p, cx - s * 0.08f - k, y + s * 0.12f - k, s * 0.16f + 2 * k, s * 0.26f + k, s * 0.04f);
    quad(b, p, C_INK, C_INK);
    tri(b, cx - s * 0.26f - k * 1.6f, y + s * 0.34f - k * 0.6f, C_INK,
        cx + s * 0.26f + k * 1.6f, y + s * 0.34f - k * 0.6f, C_INK,
        cx - s * 0.02f, y + s * 0.64f + k * 1.4f, C_INK);
    para(p, cx - s * 0.08f, y + s * 0.12f, s * 0.16f, s * 0.26f, s * 0.04f);
    quad(b, p, C_WHITE, C_WHITE);
    tri(b, cx - s * 0.26f, y + s * 0.34f, C_WHITE, cx + s * 0.26f, y + s * 0.34f, C_WHITE,
        cx - s * 0.02f, y + s * 0.64f, C_WHITE);
}

/* One arrow of the boost row (a boost costs 10 cans). */
static void chevron(HkBuf *b, float x, float y, float h, float u, uint32_t ct, uint32_t cb)
{
    const float wd = h * 0.55f, th = h * 0.34f, k = 1.8f * u;
    float p[8];
    p[0] = x - k; p[1] = y - k; p[2] = x + th + k; p[3] = y - k;
    p[4] = x + wd + th + k * 1.4f; p[5] = y + h / 2; p[6] = x + wd - k; p[7] = y + h / 2;
    quad(b, p, C_INK, C_INK);
    p[0] = x + wd - k; p[1] = y + h / 2; p[2] = x + wd + th + k * 1.4f; p[3] = y + h / 2;
    p[4] = x + th + k; p[5] = y + h + k; p[6] = x - k; p[7] = y + h + k;
    quad(b, p, C_INK, C_INK);
    p[0] = x; p[1] = y; p[2] = x + th; p[3] = y;
    p[4] = x + wd + th; p[5] = y + h / 2; p[6] = x + wd; p[7] = y + h / 2;
    quad(b, p, ct, cb);
    p[0] = x + wd; p[1] = y + h / 2; p[2] = x + wd + th; p[3] = y + h / 2;
    p[4] = x + th; p[5] = y + h; p[6] = x; p[7] = y + h;
    quad(b, p, cb, cb);
}

/* ---- the pieces ---------------------------------------------------------- */

/* Positions are in u, 1/480 of the frame's height: the original's own
 * scale, so a piece takes the same share of the screen at every
 * resolution. x is measured from the frame's left or right edge. */
#define EDGE 22.0f

/* Health: one slanted bar of segments, keylined, top right. A hit leaves
 * the lost part white for a moment (health_trail) before it drains. */
static void health_bar(HkBuf *b, const HkState *s, float w, float u)
{
    enum { SEGS = 20 };
    const float bw = 150 * u, bh = 11 * u, lean = 7 * u, k = 2.2f * u;
    const float x = w - EDGE * u - bw - lean, y = 16 * u, sw = bw / SEGS;
    float hp = s->health < 0 ? 0 : s->health > 1 ? 1 : s->health;
    float tr = s->health_trail > hp ? (s->health_trail > 1 ? 1 : s->health_trail) : hp;
    int lit = (int)ceilf(hp * SEGS - 0.001f), white = (int)ceilf(tr * SEGS - 0.001f), i;
    int low = hp < 0.25f;
    float p[8], g[8], sh[8];
    para(p, x, y, bw, bh, lean);
    para_grow(g, p, k, lean / bh);
    offset(sh, g, k * 1.4f, k * 1.4f);
    quad(b, sh, C_SHADOW, C_SHADOW);
    quad(b, g, C_INK, C_INK);
    for (i = 0; i < SEGS; i++) {
        float q[8];
        para(q, x + i * sw + 0.7f * u, y + 0.2f * u, sw - 1.4f * u, bh - 0.4f * u, lean);
        if (i < lit)
            quad(b, q, low ? C_RED_T : C_YEL_T, low ? C_RED_B : C_YEL_B);
        else if (i < white)
            quad(b, q, C_WHITE, C_WHITE);
        else
            quad(b, q, C_EMPTY, C_EMPTY);
    }
}

/* Paint: the can tile, the count over this character's cap and one arrow
 * per boost, right-aligned under the health bar. BOOST READY is a small
 * plate under the arrows, there only once a boost can be used. */
static void paint_row(HkBuf *b, const HkState *s, float w, float u)
{
    char num[16], cap[16];
    const float y = 37 * u, ah = 15 * u, apitch = 11 * u, ts = 19 * u;
    int cans = s->cans < 0 ? 0 : s->cans;
    int boosts = s->cans_cap > 0 ? (s->cans_cap + 9) / 10 : (cans + 9) / 10, i;
    float right = w - EDGE * u - 2 * u, x, nw, cw = 0;
    if (boosts > 4) boosts = 4;
    if (boosts < 1) boosts = 1;
    snprintf(num, sizeof num, "%d", cans);
    cap[0] = 0;
    if (s->cans_cap > 0)
        snprintf(cap, sizeof cap, "/%d", s->cans_cap);
    x = right - boosts * apitch - 4 * u;
    for (i = 0; i < boosts; i++) {
        int filled = cans >= (i + 1) * 10, filling = cans > i * 10;
        chevron(b, x + i * apitch, y + 2 * u, ah, u,
                filled ? C_YEL_T : filling ? C_OCHRE : C_DIM,
                filled ? C_YEL_B : filling ? C_OCHRE : C_DIM);
    }
    if (cans >= 10) {
        const float lh = 6.5f * u, pw = text_width("BOOST READY", lh) + 9 * u;
        plate(b, right - pw - 1 * u, y + ah + 6 * u, pw, lh + 4 * u, 2.4f * u, 1.4f * u,
              C_YEL_T, C_YEL_B);
        label(b, "BOOST READY", right - pw + 3.6f * u, y + ah + 8 * u, lh, C_INK);
    }
    x -= 7 * u;
    if (cap[0]) {
        cw = text_width(cap, 8.5f * u);
        x -= cw;
        text(b, cap, x, y + 8.5f * u, 8.5f * u, C_WHITE);
        x -= 3 * u;
    }
    nw = text_width(num, 17 * u);
    x -= nw;
    text(b, num, x, y, 17 * u, C_WHITE);
    x -= ts + 9 * u;
    tile(b, x, y - 1 * u, ts, u, cans ? C_YEL_T : C_RED_T, cans ? C_YEL_B : C_RED_B);
    can_glyph(b, x, y - 1 * u, ts, cans ? C_YEL_B : C_RED_B);
}

/* Speed: a staircase of slanted bars rising to the right, bottom right,
 * cyan as it fills and pink while a boost runs. */
static void speed_meter(HkBuf *b, const HkState *s, float w, float h, float u)
{
    enum { BARS = 12 };
    const float bw = 7.5f * u, gap = 2.6f * u, minh = 5 * u, maxh = 26 * u, lean = 5 * u;
    const float x0 = w - EDGE * u - BARS * (bw + gap) - lean, base = h - 18 * u;
    float sp = s->speed < 0 ? 0 : s->speed > 1 ? 1 : s->speed;
    int lit = (int)(sp * BARS + 0.5f), i;
    for (i = 0; i < BARS; i++) {
        float bh = minh + (maxh - minh) * i / (BARS - 1), p[8], g[8], sh[8];
        para(p, x0 + i * (bw + gap), base - bh, bw, bh, lean * bh / maxh);
        para_grow(g, p, 1.6f * u, lean / maxh);
        offset(sh, g, 1.6f * u, 1.6f * u);
        quad(b, sh, C_SHADOW, C_SHADOW);
        quad(b, g, C_INK, C_INK);
        if (i < lit)
            quad(b, p, s->boosting ? C_PINK_T : C_CYAN_T, s->boosting ? C_PINK_B : C_CYAN_B);
        else
            quad(b, p, C_EMPTY, C_EMPTY);
    }
}

/* Score: big keylined digits with a small yellow PTS tag, and under them,
 * while a combo runs, a black strip with its points and multiplier and the
 * trick count. */
static void score_block(HkBuf *b, const HkState *s, float u)
{
    char num[24], line[48];
    const float x = EDGE * u, y = 14 * u, sz = 21 * u;
    float tw;
    grouped(num, sizeof num, s->score, s->group);
    tw = text(b, num, x, y, sz, C_WHITE);
    {
        const float lh = 7 * u, pw = text_width("PTS", lh) + 6 * u;
        plate(b, x + tw + 6 * u, y + sz - lh - 5 * u, pw, lh + 4 * u, 2 * u, 1.4f * u,
              C_YEL_T, C_YEL_B);
        label(b, "PTS", x + tw + 9 * u, y + sz - lh - 3 * u, lh, C_INK);
    }
    if (s->show_combo) {
        char pts[24];
        const float sy = y + sz + 9 * u, lh = 10 * u;
        float pw, mw;
        grouped(pts, sizeof pts, s->combo_points, s->group);
        snprintf(line, sizeof line, "x%u", s->combo_mult);
        pw = text_width(pts, lh);
        mw = text_width(line, lh);
        strip(b, x - 4 * u, sy, pw + mw + 43 * u, lh + 8 * u, u);
        label(b, pts, x + 19 * u, sy + 4 * u, lh, C_WHITE);
        label(b, line, x + 19 * u + pw + 7 * u, sy + 4 * u, lh, C_YEL_T);
        snprintf(line, sizeof line, "%u TRICKS", s->tricks);
        text(b, line, x + 2 * u, sy + lh + 14 * u, 8 * u, C_WHITE);
    }
}

/* Race: the position large in yellow with its ending small, then a LAP
 * strip with one cyan pip per lap reached. */
static void race_block(HkBuf *b, const HkState *s, float u)
{
    static const char *end[4] = { "TH", "ST", "ND", "RD" };
    char num[16], lap[24];
    const float x = EDGE * u, y = 12 * u, sz = 26 * u;
    int pos = s->race_pos < 1 ? 1 : s->race_pos, laps = s->laps < 1 ? 1 : s->laps, i;
    int e = (pos % 100 >= 11 && pos % 100 <= 13) || pos % 10 > 3 ? 0 : pos % 10;
    float tw, sy, lh = 9 * u, lw;
    snprintf(num, sizeof num, "%d", pos);
    tw = text(b, num, x, y, sz, C_YEL_T);
    text(b, end[e], x + tw + 7 * u, y + sz - 12 * u, 12 * u, C_WHITE);
    sy = y + sz + 8 * u;
    snprintf(lap, sizeof lap, "LAP %d/%d", s->lap, laps);
    lw = text_width(lap, lh);
    strip(b, x - 4 * u, sy, lw + 39 * u, lh + 8 * u, u);
    label(b, lap, x + 19 * u, sy + 4 * u, lh, C_WHITE);
    for (i = 0; i < laps && i < 9; i++) {
        float p[8];
        para(p, x + 2 * u + i * 16 * u, sy + lh + 13 * u, 13 * u, 4 * u, 2 * u);
        quad(b, p, i < s->lap ? C_CYAN_T : C_EMPTY, i < s->lap ? C_CYAN_B : C_EMPTY);
    }
}

/* Area and tags, bottom left: the area's name on a strip, and under it the
 * tag tile with done over total. All done turns the count cyan. */
static void area_block(HkBuf *b, const HkState *s, float h, float u)
{
    const float lh = 9 * u, y = h - (s->show_tags ? 62 : 36) * u;
    float lw = text_width(s->area, lh);
    strip(b, EDGE * u - 6 * u, y, lw + 39 * u, lh + 8 * u, u);
    label(b, s->area, EDGE * u + 17 * u, y + 4 * u, lh, C_WHITE);
}

static void tags_block(HkBuf *b, const HkState *s, float h, float u)
{
    char done[12], tot[12];
    const float x = EDGE * u, y = h - 38 * u, ts = 20 * u;
    int all = s->tags_total > 0 && s->tags_done >= s->tags_total;
    float dw;
    tile(b, x, y, ts, u, C_CYAN_T, C_CYAN_B);
    tag_glyph(b, x, y, ts, C_CYAN_B);
    snprintf(done, sizeof done, "%d", s->tags_done);
    snprintf(tot, sizeof tot, "/%d", s->tags_total);
    dw = text(b, done, x + ts + 10 * u, y + 2 * u, 16 * u, all ? C_CYAN_T : C_WHITE);
    text(b, tot, x + ts + 13 * u + dw, y + 9.5f * u, 8.5f * u, all ? C_CYAN_T : C_WHITE);
}

/* Digits in fixed cells, each centred in the width of a zero, so a
 * ticking number never shifts; ':' keeps its own narrow cell. */
static float mono(HkBuf *b, const char *s, float x, float y, float size, uint32_t c)
{
    const float cell = text_width("0", size) + size / 3.0f;
    float x0 = x;
    char one[2] = { 0, 0 };
    for (; *s; s++) {
        float gw, adv;
        one[0] = *s;
        gw = text_width(one, size);
        glyph(*s, &adv);
        if (*s >= '0' && *s <= '9') {
            label(b, one, x + (cell - size / 3.0f - gw) / 2, y, size, c);
            x += cell;
        } else {
            label(b, one, x, y, size, c);
            x += adv * size / 6.0f;
        }
    }
    return x - x0;
}

/* Race timer, top centre: a black strip with fixed-width digits in cyan,
 * hundredths small and raised. */
static void timer_block(HkBuf *b, const HkState *s, float w, float u)
{
    char big[16], small[8];
    float t = s->timer_s < 0 ? 0 : s->timer_s, bw, sw, x;
    const float y = 14 * u, lh = 14 * u, sh = 7 * u;
    unsigned cs = (unsigned)(t * 100.0f + 0.5f);
    snprintf(big, sizeof big, "%02u:%02u", cs / 6000u % 100u, (cs / 100u) % 60u);
    snprintf(small, sizeof small, ":%02u", cs % 100u);
    bw = 4 * (text_width("0", lh) + lh / 3.0f) + 3.2f * lh / 6.0f;
    sw = 2 * (text_width("0", sh) + sh / 3.0f) + 3.2f * sh / 6.0f;
    x = w / 2 - (bw + sw + 30 * u) / 2;
    strip(b, x, y, bw + sw + 40 * u, lh + 8 * u, u);
    mono(b, big, x + 24 * u, y + 4 * u, lh, C_CYAN_T);
    mono(b, small, x + 25 * u + bw, y + 4 * u, sh, C_CYAN_T);
}

/* A graffiti soul found: GET No. N on a yellow plate in the middle. */
static void soul_block(HkBuf *b, const HkState *s, float w, float h, float u)
{
    char t[24];
    const float sz = 20 * u;
    float tw;
    snprintf(t, sizeof t, "GET No.%d", s->soul_no);
    tw = text_width(t, sz);
    plate(b, w / 2 - tw / 2 - 18 * u, h * 0.30f - 9 * u, tw + 36 * u, sz + 18 * u, 7 * u, 2.6f * u,
          C_YEL_T, C_YEL_B);
    label(b, t, w / 2 - tw / 2 - 2 * u, h * 0.30f, sz, C_INK);
}

int hk_draw(HkBuf *b, const HkState *s, float w, float h)
{
    const float u = h / 480.0f;
    int n0 = b->n;
    if (s->show_race)        race_block(b, s, u);
    else if (s->show_score)  score_block(b, s, u);
    if (s->show_timer)  timer_block(b, s, w, u);
    if (s->show_health) health_bar(b, s, w, u);
    if (s->show_cans)   paint_row(b, s, w, u);
    if (s->show_area && s->area[0]) area_block(b, s, h, u);
    if (s->show_tags)   tags_block(b, s, h, u);
    if (s->show_speed)  speed_meter(b, s, w, h, u);
    if (s->show_soul)   soul_block(b, s, w, h, u);
    return b->n - n0;
}

int hk_draw_specimen(HkBuf *b, float w, float h)
{
    const float u = h / 480.0f;
    int n0 = b->n;
    (void)w;
    text(b, "0123456789", 30 * u, 30 * u, 48 * u, C_WHITE);
    text(b, "ABCDEFGHIJKLM", 30 * u, 104 * u, 28 * u, C_WHITE);
    text(b, "NOPQRSTUVWXYZ", 30 * u, 148 * u, 28 * u, C_WHITE);
    text(b, "1,250 x4 /30 GET No.34 !", 30 * u, 194 * u, 28 * u, C_YEL_T);
    /* Icons at about four times their HUD size, then at HUD size beside. */
    tile(b, 40 * u, 250 * u, 80 * u, u * 3, C_YEL_T, C_YEL_B);
    can_glyph(b, 40 * u, 250 * u, 80 * u, C_YEL_B);
    tile(b, 150 * u, 250 * u, 80 * u, u * 3, C_RED_T, C_RED_B);
    can_glyph(b, 150 * u, 250 * u, 80 * u, C_RED_B);
    tile(b, 260 * u, 250 * u, 80 * u, u * 3, C_CYAN_T, C_CYAN_B);
    tag_glyph(b, 260 * u, 250 * u, 80 * u, C_CYAN_B);
    chevron(b, 370 * u, 254 * u, 64 * u, u * 3, C_YEL_T, C_YEL_B);
    chevron(b, 420 * u, 254 * u, 64 * u, u * 3, C_OCHRE, C_OCHRE);
    chevron(b, 470 * u, 254 * u, 64 * u, u * 3, C_DIM, C_DIM);
    tile(b, 40 * u, 360 * u, 19 * u, u, C_YEL_T, C_YEL_B);
    can_glyph(b, 40 * u, 360 * u, 19 * u, C_YEL_B);
    tile(b, 70 * u, 360 * u, 20 * u, u, C_CYAN_T, C_CYAN_B);
    tag_glyph(b, 70 * u, 360 * u, 20 * u, C_CYAN_B);
    chevron(b, 104 * u, 362 * u, 15 * u, u, C_YEL_T, C_YEL_B);
    chevron(b, 115 * u, 362 * u, 15 * u, u, C_OCHRE, C_OCHRE);
    chevron(b, 126 * u, 362 * u, 15 * u, u, C_DIM, C_DIM);
    return b->n - n0;
}
