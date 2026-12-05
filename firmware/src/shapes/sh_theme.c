/* SPDX-License-Identifier: MIT */
/* Themes: the indexed screen ((hue slot << 4) | intensity) turned into colour. A theme has a ground and 13 inks (12 notes
 * by fifths, then the neutral) from tools/gen_tables.py; intensity mixes from the ground to the ink with the same soft
 * gamma for every theme, so afterglow, max-blend and the sleeping ring work unchanged, on light grounds too.
 * Three themes paint their ground from (x, y) instead of an image: integer hashes and value noise, a few dozen
 * operations a pixel, nothing stored. Stardust's sparkles change with time; the core pushes their rows again now and
 * then (sh_theme_sparkle_rows). Everything here is integer and allocation-free, for the FM-1's panel. */
#include "shapes.h"
#include "sh_fix.h"
#include "sh_tables.h"

typedef char sh_theme_count_ok[(SH_THEMES == SH_THEME_COUNT) ? 1 : -1];

static const uint8_t LIME[3] = {212, 255, 58};               /* Minimal: lime means now */
/* Stardust */
static const uint8_t VOID_[3] = {6, 8, 24}, NAVY[3] = {18, 24, 66}, NEBULA[3] = {84, 104, 255}, VIOLET[3] = {169, 139, 255};
static const uint8_t STARL[3] = {233, 238, 255}, GOLD[3] = {246, 201, 105};
/* Impressionist */
static const uint8_t POND[3] = {47, 74, 90}, POND_DEEP[3] = {31, 52, 66}, CERUL[3] = {110, 156, 201};
static const uint8_t SAGE[3] = {157, 184, 154}, LILAC[3] = {185, 167, 214}, CREAM[3] = {251, 246, 236}, ROSE[3] = {232, 166, 180};
/* Vaporwave */
static const uint8_t MIDN[3] = {20, 8, 41}, FLOOR[3] = {12, 4, 27}, UV[3] = {58, 17, 112}, HOTM[3] = {255, 46, 159};
static const uint8_t SUNO[3] = {255, 158, 94}, SUNY[3] = {255, 230, 109}, TEAL[3] = {45, 226, 230};

#define VAPOR_HORIZON 170
#define VAPOR_SUN_R 54

static const uint8_t SPARKLE[8][2] = {{14, 58}, {226, 92}, {38, 228}, {198, 12}, {10, 168}, {230, 204}, {96, 8}, {152, 232}};

static uint32_t hash2(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 374761393u + y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void mix(uint8_t o[3], const uint8_t a[3], const uint8_t b[3], int32_t t)   /* a .. b, t 0..256 */
{
    if (t < 0)
        t = 0;
    if (t > 256)
        t = 256;
    for (int c = 0; c < 3; c++)
        o[c] = (uint8_t)((int32_t)a[c] + ((((int32_t)b[c] - (int32_t)a[c]) * t) >> 8));
}

static uint32_t vnoise(int x, int y, uint32_t shift, uint32_t seed)   /* smooth value noise, 0..255, cells of 2^shift */
{
    uint32_t gx = (uint32_t)x >> shift, gy = (uint32_t)y >> shift, m = (1u << shift) - 1u;
    int32_t fx = (int32_t)((((uint32_t)x & m) << 8) >> shift), fy = (int32_t)((((uint32_t)y & m) << 8) >> shift);
    int32_t sx = fx * fx * (768 - 2 * fx) >> 16, sy = fy * fy * (768 - 2 * fy) >> 16;   /* smoothstep, Q8 */
    int32_t a = (int32_t)(hash2(gx, gy, seed) & 255u), b = (int32_t)(hash2(gx + 1u, gy, seed) & 255u);
    int32_t c = (int32_t)(hash2(gx, gy + 1u, seed) & 255u), d = (int32_t)(hash2(gx + 1u, gy + 1u, seed) & 255u);
    int32_t ab = a + ((b - a) * sx >> 8), cd = c + ((d - c) * sx >> 8);
    return (uint32_t)(ab + ((cd - ab) * sy >> 8));
}

/* a night sky: void at the top to navy below, two faint nebulas, single-pixel stars, eight sparkles that twinkle */
static void bg_stardust(int x, int y, uint32_t t, uint8_t o[3])
{
    mix(o, VOID_, NAVY, y * 200 / (SH_H - 1));
    int32_t n1 = (int32_t)vnoise(x, y, 6, 1), n2 = (int32_t)vnoise(x + 23, y + 9, 5, 2);
    if (n1 > 110)
        mix(o, o, VIOLET, (n1 - 110) * 46 / 145);
    if (n2 > 130)
        mix(o, o, NEBULA, (n2 - 130) * 40 / 125);
    uint32_t h = hash2((uint32_t)x, (uint32_t)y, 7);
    if ((h & 1023u) < 3u)
        mix(o, o, ((h >> 20) & 7u) == 0u ? GOLD : STARL, 60 + (int32_t)((h >> 10) & 127u));
    for (int i = 0; i < 8; i++) {
        int dx = x - SPARKLE[i][0], dy = y - SPARKLE[i][1];
        if (dy > 2 || dy < -2 || dx > 2 || dx < -2 || (dx != 0 && dy != 0))
            continue;
        int32_t s = sh_sin((uint16_t)(t * 25u + (uint32_t)i * 9000u));   /* a twinkle every ~2.6 s */
        int32_t lv = s > 0 ? s : 0;                                      /* dark half the time */
        int32_t arm = dx == 0 && dy == 0 ? 240 : (dx * dx + dy * dy == 1 ? 150 : 70);
        mix(o, o, STARL, (lv * arm) >> 15);
    }
}

/* a painted pond: pond ink under broad, soft fields of cerulean, sage and lilac (the light on the water), lighter where
 * the sky is reflected, a few longer horizontal strokes, a little canvas grain */
static void bg_pond(int x, int y, uint8_t o[3])
{
    if (y < 96)
        mix(o, POND, CERUL, (96 - y) * 48 / 96);
    else if (y > 150)
        mix(o, POND, POND_DEEP, (y - 150) * 150 / 89);
    else {
        o[0] = POND[0];
        o[1] = POND[1];
        o[2] = POND[2];
    }
    int32_t f1 = (int32_t)vnoise(x, y, 6, 21), f2 = (int32_t)vnoise(x + 40, y, 5, 22), f3 = (int32_t)vnoise(x, y + 30, 6, 23);
    if (f1 > 120)
        mix(o, o, CERUL, (f1 - 120) * 70 / 135);
    if (f2 > 150)
        mix(o, o, SAGE, (f2 - 150) * 50 / 105);
    if (f3 > 160)
        mix(o, o, LILAC, (f3 - 160) * 44 / 95);
    uint32_t j = (uint32_t)y / 7u, off = hash2(j, 0, 11) % 26u;
    uint32_t i = ((uint32_t)x + off) / 26u, h = hash2(i, j, 12);
    if (h % 3u == 0u) {                                                   /* a stroke in one cell of three */
        int32_t dx = (int32_t)(((uint32_t)x + off) % 26u) * 2 - 25, dy = (int32_t)((uint32_t)y % 7u) * 2 - 6;
        int32_t e = dx * dx * 256 / 625 + dy * dy * 256 / 49;             /* Q8 ellipse, 256 at the edge */
        if (e < 256) {
            uint32_t k = (h >> 4) & 7u;
            const uint8_t *col = k < 3u ? CERUL : k < 5u ? SAGE : k < 6u ? LILAC : k < 7u ? CREAM : ROSE;
            mix(o, o, col, (16 + (int32_t)((h >> 8) & 15u)) * (256 - e) >> 8);
        }
    }
    int32_t g = (int32_t)(hash2((uint32_t)x, (uint32_t)y, 14) & 3u) - 1;
    for (int c = 0; c < 3; c++)
        o[c] = (uint8_t)sh_clamp((int32_t)o[c] + g, 0, 255);
}

/* a vaporwave sky: violet down to a magenta horizon, a striped sun sinking behind it, a teal grid on the floor; kept
 * dim, so the notes stay brightest */
static void bg_vapor(int x, int y, uint8_t o[3])
{
    const int H = VAPOR_HORIZON;
    if (y < H) {
        int32_t t = y * 256 / H;
        if (t < 154)
            mix(o, MIDN, UV, t * 256 / 154);
        else {
            uint8_t glow[3];
            mix(glow, UV, HOTM, 70);
            mix(o, UV, glow, (t - 154) * 256 / 102);
        }
        int32_t dx = x - 120, dy = H - y, d2 = dx * dx + dy * dy, r = VAPOR_SUN_R;
        if (d2 < r * r) {
            int32_t s = dy * 256 / r;
            uint8_t sun[3];
            if (s > 128)
                mix(sun, SUNO, SUNY, (s - 128) * 2);
            else
                mix(sun, HOTM, SUNO, s * 2);
            int32_t band = dy / 6;
            if (!(dy < 30 && dy % 6 < 5 - band))                          /* the stripes, wider near the horizon */
                mix(o, o, sun, 96);
        } else if (d2 < (r + 14) * (r + 14)) {
            int32_t d = 0;                                                 /* a soft glow round it */
            while ((r + d) * (r + d) < d2)
                d++;
            mix(o, o, HOTM, (14 - d) * 3);
        }
    } else {
        int32_t yy = y - H, depth = SH_H - H;
        mix(o, FLOOR, MIDN, 128);
        int32_t fade = yy * 130 / depth;                                   /* lines fade into the distance */
        if (yy == 0) {
            mix(o, o, HOTM, 110);
            return;
        }
        int32_t u = (x - 120) * depth / (yy + 1), m = ((u % 30) + 30) % 30, d = m < 15 ? m : 30 - m;
        int32_t dq = d * (yy + 1) * 256 / depth;                           /* the ray's distance in pixels, Q8 */
        if (dq < 256)
            mix(o, o, TEAL, (256 - dq) * fade >> 8);
        if (yy > 4 && (1200 / (yy + 4)) / 10 != (1200 / (yy + 3)) / 10)
            mix(o, o, TEAL, fade);
    }
}

const char *sh_theme_name(int theme)
{
    return theme >= 0 && theme < SH_THEMES ? SH_THEME_NAME[theme] : "";
}

void sh_theme_ink(int theme, uint32_t slot, uint8_t rgb[3])
{
    if (theme < 0 || theme >= SH_THEMES)
        theme = SH_THEME_SLATE;
    const uint8_t *c = theme == SH_THEME_MINIMAL && slot < SH_NEUTRAL ? LIME : SH_THEME_INK[theme][slot > SH_NEUTRAL ? SH_NEUTRAL : slot];
    rgb[0] = c[0];
    rgb[1] = c[1];
    rgb[2] = c[2];
}

void sh_theme_bg(int theme, int x, int y, uint32_t t_ms, uint8_t rgb[3])
{
    switch (theme) {
    case SH_THEME_STARDUST: bg_stardust(x, y, t_ms, rgb); return;
    case SH_THEME_IMPRESSIONIST: bg_pond(x, y, rgb); return;
    case SH_THEME_VAPORWAVE: bg_vapor(x, y, rgb); return;
    default:
        if (theme < 0 || theme >= SH_THEMES)
            theme = SH_THEME_SLATE;
        rgb[0] = SH_THEME_BG[theme][0];
        rgb[1] = SH_THEME_BG[theme][1];
        rgb[2] = SH_THEME_BG[theme][2];
    }
}

void sh_theme_mix(int theme, uint32_t idx, const uint8_t bg[3], uint8_t rgb[3])
{
    uint32_t slot = (idx >> 4) & 15u, in = idx & 15u;
    if (in == 0u || slot > SH_NEUTRAL) {
        rgb[0] = bg[0];
        rgb[1] = bg[1];
        rgb[2] = bg[2];
        return;
    }
    if (theme < 0 || theme >= SH_THEMES)
        theme = SH_THEME_SLATE;
    const uint8_t *ink = SH_THEME_INK[theme][slot];
    if (theme == SH_THEME_MINIMAL && slot < SH_NEUTRAL && in >= 13u)   /* a note at its brightest: sounding now */
        ink = LIME;
    mix(rgb, bg, ink, SH_GAMMA_Q8[in]);
}

void sh_theme_rgb(int theme, uint32_t idx, int x, int y, uint32_t t_ms, uint8_t rgb[3])
{
    uint8_t bg[3];
    sh_theme_bg(theme, x, y, t_ms, bg);
    sh_theme_mix(theme, idx, bg, rgb);
}

void sh_theme_row565(const sh_t *s, int y, uint16_t *out)
{
    const uint8_t *r = &s->fb.px[y * SH_W];
    int th = s->theme, flat = th != SH_THEME_STARDUST && th != SH_THEME_IMPRESSIONIST && th != SH_THEME_VAPORWAVE;
    uint8_t bg[3], c[3];
    if (flat)
        sh_theme_bg(th, 0, y, 0, bg);
    for (int x = 0; x < SH_W; x++) {
        if (!flat)
            sh_theme_bg(th, x, y, s->now, bg);
        sh_theme_mix(th, r[x], bg, c);
        out[x] = (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3));
    }
}

void sh_set_theme(sh_t *s, int theme)
{
    s->theme = (uint8_t)(theme >= 0 && theme < SH_THEMES ? theme : SH_THEME_SLATE);
    s->fb.force = 1;                                                       /* the whole screen again */
}

/* Stardust's sparkles: their rows want pushing again every 100 ms even when nothing was drawn there */
int sh_theme_sparkle_rows(sh_t *s, uint32_t dt)
{
    static const uint32_t EVERY = 100u;
    if (s->theme != SH_THEME_STARDUST)
        return 0;
    uint32_t before = (s->now - dt) / EVERY, after = s->now / EVERY;
    if (before == after)
        return 0;
    int n = 0;
    for (int i = 0; i < 8; i++)
        for (int y = SPARKLE[i][1] - 2; y <= SPARKLE[i][1] + 2; y++)
            if (y >= 0 && y < SH_H && !s->fb.dirty[y]) {
                s->fb.dirty[y] = 1;
                n++;
            }
    return n;
}
