/* A still of the Remade HUD, drawn by the same kit the game uses
 * (src/nv2a_dk/dk_hudkit.c), so the style can be judged without a console.
 * The backdrop is a plain gradient with block shapes standing in for a
 * city, not a game capture.
 *
 *   cc -O2 -Isrc/nv2a_dk -o hud_mockup tools/switch/hud_mockup.c \
 *      src/nv2a_dk/dk_hudkit.c -lm
 *   ./hud_mockup out.ppm [width height] [wired]
 *
 * With "wired", only the pieces the game feeds today (health, cans,
 * speed); without it, every piece the kit can draw.
 * Writes a binary PPM; any image tool turns it into a PNG. */
#include "dk_hudkit.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SS 3    /* 3x3 samples a pixel: enough to judge the edges' look */

static int W, H;
static uint8_t *img;    /* W*SS x H*SS, RGB */

static void put(int x, int y, uint32_t c)
{
    uint8_t *p = img + ((size_t)y * W * SS + x) * 3;
    unsigned a = c >> 24, r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
    p[0] = (uint8_t)((r * a + p[0] * (255 - a)) / 255);
    p[1] = (uint8_t)((g * a + p[1] * (255 - a)) / 255);
    p[2] = (uint8_t)((b * a + p[2] * (255 - a)) / 255);
}

static float edge(float ax, float ay, float bx, float by, float px, float py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

/* Colour is interpolated by the barycentric weights, as the GPU does. */
static void raster(const HkVert *v)
{
    float x0 = v[0].x * SS, y0 = v[0].y * SS, x1 = v[1].x * SS, y1 = v[1].y * SS;
    float x2 = v[2].x * SS, y2 = v[2].y * SS;
    float area = edge(x0, y0, x1, y1, x2, y2);
    int minx, maxx, miny, maxy, x, y, ch;
    if (fabsf(area) < 1e-6f)
        return;
    minx = (int)floorf(fminf(x0, fminf(x1, x2))); maxx = (int)ceilf(fmaxf(x0, fmaxf(x1, x2)));
    miny = (int)floorf(fminf(y0, fminf(y1, y2))); maxy = (int)ceilf(fmaxf(y0, fmaxf(y1, y2)));
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > W * SS - 1) maxx = W * SS - 1;
    if (maxy > H * SS - 1) maxy = H * SS - 1;
    for (y = miny; y <= maxy; y++)
        for (x = minx; x <= maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = edge(x1, y1, x2, y2, px, py) / area;
            float w1 = edge(x2, y2, x0, y0, px, py) / area;
            float w2 = edge(x0, y0, x1, y1, px, py) / area;
            uint32_t c = 0;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            for (ch = 0; ch < 4; ch++) {
                float f = w0 * ((v[0].col >> (8 * ch)) & 255) + w1 * ((v[1].col >> (8 * ch)) & 255)
                        + w2 * ((v[2].col >> (8 * ch)) & 255);
                c |= (uint32_t)(f + 0.5f) << (8 * ch);
            }
            put(x, y, c);
        }
}

static void backdrop(void)
{
    int x, y, i;
    srand(7);
    for (y = 0; y < H * SS; y++) {
        float t = (float)y / (H * SS);
        uint8_t r = (uint8_t)(255 * (0.98f - 0.45f * t)), g = (uint8_t)(255 * (0.62f - 0.2f * t));
        uint8_t b = (uint8_t)(255 * (0.40f + 0.25f * t));
        for (x = 0; x < W * SS; x++) {
            uint8_t *p = img + ((size_t)y * W * SS + x) * 3;
            p[0] = r; p[1] = g; p[2] = b;
        }
    }
    /* Blocks of "skyline" in two depths, then a road. */
    for (i = 0; i < 46; i++) {
        int far = i < 26, bw = (rand() % 140 + 60) * SS * W / 1920;
        int bx = rand() % (W * SS), bh = (rand() % (far ? 380 : 300) + 120) * SS * H / 1080;
        int top = (int)(H * SS * (far ? 0.62f : 0.72f)) - bh;
        uint32_t c = far ? 0xC0603850u : 0xE0302418u;
        for (y = top < 0 ? 0 : top; y < H * SS; y++)
            for (x = bx; x < bx + bw && x < W * SS; x++)
                put(x, y, c);
    }
    for (y = (int)(H * SS * 0.78f); y < H * SS; y++)
        for (x = 0; x < W * SS; x++)
            put(x, y, 0xF0403A38u);
}

int main(int argc, char **argv)
{
    static HkVert verts[HK_MAX_VERTS];
    HkBuf b = { verts, 0, HK_MAX_VERTS };
    HkState s;
    FILE *f;
    int i, x, y;
    if (argc < 2) {
        fprintf(stderr, "usage: %s out.ppm [width height]\n", argv[0]);
        return 2;
    }
    int wired = argc > 4 && !strcmp(argv[4], "wired");
    W = argc > 3 ? atoi(argv[2]) : 1920;
    H = argc > 3 ? atoi(argv[3]) : 1080;
    img = (uint8_t *)malloc((size_t)W * SS * H * SS * 3);
    if (!img)
        return 1;
    backdrop();

    /* Every piece on at once, with numbers that exercise the layout. */
    memset(&s, 0, sizeof s);
    s.show_health = 1; s.health = 0.69f;
    s.show_cans = 1;   s.cans = 23; s.cans_cap = 30;
    s.show_speed = 1;  s.speed = 0.7f;
    s.show_score = 1;  s.score = 118520;
    s.show_combo = 1;  s.combo_points = 1250; s.combo_mult = 4; s.tricks = 7;
    s.show_tags = 1;   s.tags_done = 5; s.tags_total = 16;
    s.show_timer = 1;  s.timer_s = 83.45f;
    s.show_soul = 1;   s.soul_no = 34;
    s.group = ',';
    if (wired) {
        s.show_score = s.show_combo = s.show_tags = s.show_timer = s.show_soul = 0;
        s.cans_cap = 0;     /* the cap's US address is not known yet */
    }
    hk_draw(&b, &s, (float)W, (float)H);
    for (i = 0; i + 2 < b.n; i += 3)
        raster(&b.v[i]);
    fprintf(stderr, "%d triangles\n", b.n / 3);

    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            unsigned acc[3] = { 0, 0, 0 };
            int sx, sy, c;
            for (sy = 0; sy < SS; sy++)
                for (sx = 0; sx < SS; sx++)
                    for (c = 0; c < 3; c++)
                        acc[c] += img[((size_t)(y * SS + sy) * W * SS + x * SS + sx) * 3 + c];
            for (c = 0; c < 3; c++)
                fputc((int)(acc[c] / (SS * SS)), f);
        }
    fclose(f);
    free(img);
    return 0;
}
