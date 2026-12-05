/* SPDX-License-Identifier: MIT */
#include "sh_gfx.h"
#include "sh_fix.h"

#if defined(__GNUC__) || defined(__clang__)
#define SH_NOINLINE __attribute__((noinline))
#else
#define SH_NOINLINE
#endif
SH_NOINLINE int64_t sh_m64(int64_t a, int64_t b) { return a * b; }      /* (sh_fix.h: why out of line) */
SH_NOINLINE uint64_t sh_mu64(uint64_t a, uint64_t b) { return a * b; }

void sh_fb_clear(sh_fb_t *fb)
{
    for (int i = 0; i < SH_W * SH_H; i++)
        fb->px[i] = 0;
}

void sh_fb_decay(sh_fb_t *fb, uint32_t steps)
{
    static const uint8_t NEXT[16] = { 0, 0, 1, 2, 3, 3, 4, 5, 6, 6, 7, 8, 9, 9, 10, 11 };   /* about x 3/4 a step */
    if (steps == 0u)
        return;
    if (steps > 8u)
        steps = 8u;                                   /* (8 steps take 15 to the ground) */
    for (int i = 0; i < SH_W * SH_H; i++) {
        uint32_t v = fb->px[i], in = v & 15u;
        if (!in)
            continue;
        for (uint32_t k = 0; k < steps; k++)
            in = NEXT[in];
        fb->px[i] = in ? (uint8_t)((v & 0xF0u) | in) : 0u;
    }
}

int sh_fb_changed_rows(sh_fb_t *fb)
{
    int n = 0;
    for (int y = 0; y < SH_H; y++) {
        const uint8_t *r = &fb->px[y * SH_W];
        uint32_t h = 2166136261u;                     /* FNV-1a over the row */
        for (int x = 0; x < SH_W; x++)
            h = (h ^ r[x]) * 16777619u;
        fb->dirty[y] = h != fb->rowsum[y] || fb->force;
        fb->rowsum[y] = h;
        n += fb->dirty[y];
    }
    fb->force = 0;
    return n;
}

static void plot_cov(sh_fb_t *fb, int x, int y, uint32_t slot, uint32_t inten, uint32_t cov)   /* cov 0..256 */
{
    sh_plot(fb, x, y, slot, (inten * cov + 128u) >> 8);
}

static void plot_cover(sh_fb_t *fb, int x, int y, uint32_t slot, uint32_t inten, uint32_t cov)   /* toward, by cov */
{
    if ((unsigned)x >= SH_W || (unsigned)y >= SH_H || !cov)
        return;
    uint8_t *p = &fb->px[y * SH_W + x];
    int32_t was = *p & 15, d = ((int32_t)inten - was) * (int32_t)cov;   /* rounded both ways: darker covers fully too */
    int32_t now = was + (d >= 0 ? (d + 128) >> 8 : -((-d + 128) >> 8));
    uint32_t sl = (cov >= 128u || !was) ? slot : (uint32_t)(*p >> 4);
    *p = now <= 0 ? 0u : (uint8_t)((sl << 4) | (uint32_t)(now > 15 ? 15 : now));
}

static void line(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten,
                 void (*plot)(sh_fb_t *, int, int, uint32_t, uint32_t, uint32_t));

void sh_line(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten)
{
    line(fb, x0, y0, x1, y1, slot, inten, plot_cov);
}

void sh_line_over(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten)
{
    line(fb, x0, y0, x1, y1, slot, inten, plot_cover);
}

static void line(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten,
                 void (*plot)(sh_fb_t *, int, int, uint32_t, uint32_t, uint32_t))
{
    int32_t dx = x1 - x0, dy = y1 - y0;               /* Wu's line, Q8 */
    int steep = (dy < 0 ? -dy : dy) > (dx < 0 ? -dx : dx);
    if (steep) {
        int32_t t;
        t = x0; x0 = y0; y0 = t;
        t = x1; x1 = y1; y1 = t;
        t = dx; dx = dy; dy = t;
    }
    if (x0 > x1) {
        int32_t t;
        t = x0; x0 = x1; x1 = t;
        t = y0; y0 = y1; y1 = t;
        dx = -dx; dy = -dy;
    }
    int32_t grad = dx == 0 ? 0 : (int32_t)(sh_m64(dy, 65536) / dx);   /* dy/dx, Q16 */
    int32_t xa = (x0 + 128) >> 8, xb = (x1 + 128) >> 8;
    for (int32_t xi = xa; xi <= xb; xi++) {
        int32_t xc = xi * 256 + 128 - x0;
        int32_t y = y0 + (int32_t)(sh_m64(grad, xc) >> 16) - 128;   /* the line's y, against pixel centres */
        int32_t yi = y >> 8;
        uint32_t f = (uint32_t)(y & 255);
        if (steep) {
            plot(fb, yi, xi, slot, inten, 256u - f);
            plot(fb, yi + 1, xi, slot, inten, f);
        } else {
            plot(fb, xi, yi, slot, inten, 256u - f);
            plot(fb, xi, yi + 1, slot, inten, f);
        }
    }
}

void sh_disc(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, uint32_t slot, uint32_t inten)
{
    int32_t x0 = (cx - r - 256) >> 8, x1 = (cx + r + 256) >> 8, y0 = (cy - r - 256) >> 8, y1 = (cy + r + 256) >> 8;
    for (int32_t y = y0; y <= y1; y++)
        for (int32_t x = x0; x <= x1; x++) {
            int32_t ddx = x * 256 + 128 - cx, ddy = y * 256 + 128 - cy;
            uint32_t d = sh_isqrt((uint32_t)(ddx * ddx + ddy * ddy));   /* Q8 */
            int32_t cov = sh_clamp(r + 128 - (int32_t)d, 0, 256);
            if (cov)
                plot_cov(fb, x, y, slot, inten, (uint32_t)cov);
        }
}

void sh_circle(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, uint32_t slot, uint32_t inten)
{
    int n = sh_clamp((r >> 8) * 3 / 2, 12, 160);      /* about 4 px a segment */
    int32_t px = cx + r, py = cy;
    for (int k = 1; k <= n; k++) {
        uint16_t a = (uint16_t)((65536u * (uint32_t)k) / (uint32_t)n);
        int32_t qx = cx + ((r * sh_cos(a)) >> 15), qy = cy + ((r * sh_sin(a)) >> 15);
        sh_line(fb, px, py, qx, qy, slot, inten);
        px = qx; py = qy;
    }
}

static void annulus_span(sh_fb_t *fb, int32_t xa, int32_t xb, int32_t y, int32_t cx, int32_t dy, int32_t r, int32_t hw,
                         uint32_t slot, uint32_t inten)
{
    for (int32_t x = sh_clamp(xa >> 8, 0, SH_W - 1); x <= sh_clamp(xb >> 8, 0, SH_W - 1); x++) {
        int32_t dx = x * 256 + 128 - cx;
        int32_t d = (int32_t)sh_isqrt((uint32_t)(dx * dx) + (uint32_t)(dy * dy));
        int32_t off = d > r ? d - r : r - d;
        int32_t cov = sh_clamp(256 - (off - hw), 0, 256);
        if (cov)
            plot_cov(fb, x, y, slot, inten, (uint32_t)cov);
    }
}

void sh_annulus(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, int32_t hw, uint32_t slot, uint32_t inten)
{
    int32_t ro = r + hw + 256, ri = r - hw - 256;     /* the band where coverage can be above 0 */
    for (int32_t y = sh_clamp((cy - ro) >> 8, 0, SH_H - 1); y <= sh_clamp((cy + ro) >> 8, 0, SH_H - 1); y++) {
        int32_t dy = y * 256 + 128 - cy;
        int64_t o2 = sh_m64(ro, ro) - sh_m64(dy, dy), i2 = ri > 0 ? sh_m64(ri, ri) - sh_m64(dy, dy) : -1;
        if (o2 < 0)
            continue;
        int32_t xo = (int32_t)sh_isqrt((uint32_t)o2);
        if (i2 <= 0) {
            annulus_span(fb, cx - xo, cx + xo, y, cx, dy, r, hw, slot, inten);
        } else {
            int32_t xi = (int32_t)sh_isqrt((uint32_t)i2);
            annulus_span(fb, cx - xo, cx - xi, y, cx, dy, r, hw, slot, inten);
            annulus_span(fb, cx + xi, cx + xo, y, cx, dy, r, hw, slot, inten);
        }
    }
}

void sh_fill_convex(sh_fb_t *fb, const int32_t *x, const int32_t *y, int n, uint32_t slot, uint32_t inten)
{
    if (n < 3)
        return;
    int32_t ymin = y[0], ymax = y[0];
    for (int i = 1; i < n; i++) {
        ymin = y[i] < ymin ? y[i] : ymin;
        ymax = y[i] > ymax ? y[i] : ymax;
    }
    for (int32_t row = sh_clamp(ymin >> 8, 0, SH_H - 1); row <= sh_clamp(ymax >> 8, 0, SH_H - 1); row++) {
        int32_t yc = row * 256 + 128, lo = 1 << 30, hi = -(1 << 30);
        for (int i = 0; i < n; i++) {
            int32_t ax = x[i], ay = y[i], bx = x[(i + 1) % n], by = y[(i + 1) % n];
            if ((ay <= yc && by > yc) || (by <= yc && ay > yc)) {
                int32_t xi = ax + (int32_t)(sh_m64(bx - ax, yc - ay) / (by - ay));
                lo = xi < lo ? xi : lo;
                hi = xi > hi ? xi : hi;
            }
        }
        for (int32_t px = (lo + 128) >> 8; lo <= hi && px <= ((hi - 128) >> 8); px++)
            sh_plot(fb, px, row, slot, inten);
    }
}

static uint64_t isqrt64(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v)
        bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

void sh_ellipse(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t slot, uint32_t inten, int over)
{
    if (rx < 32 || ry < 32)
        return;
    int32_t rmin = rx < ry ? rx : ry;
    for (int32_t y = sh_clamp((cy - ry - 256) >> 8, 0, SH_H - 1); y <= sh_clamp((cy + ry + 256) >> 8, 0, SH_H - 1); y++)
        for (int32_t x = sh_clamp((cx - rx - 256) >> 8, 0, SH_W - 1); x <= sh_clamp((cx + rx + 256) >> 8, 0, SH_W - 1); x++) {
            int64_t u = sh_m64(x * 256 + 128 - cx, 65536) / rx, v = sh_m64(y * 256 + 128 - cy, 65536) / ry;
            int64_t n = (int64_t)isqrt64((uint64_t)(sh_m64(u, u) + sh_m64(v, v)));   /* 65536 on the edge */
            int32_t cov = sh_clamp((int32_t)(((65536 - n) * rmin) >> 16) + 128, 0, 256);   /* px inside the edge */
            if (!cov)
                continue;
            if (!over) {
                plot_cov(fb, x, y, slot, inten, (uint32_t)cov);
                continue;
            }
            plot_cover(fb, x, y, slot, inten, (uint32_t)cov);   /* cover: move toward this colour by the coverage */
        }
}

void sh_palette_rgb(uint32_t idx, uint8_t rgb[3])
{
    uint32_t slot = (idx >> 4) & 15u, in = idx & 15u;
    for (int c = 0; c < 3; c++) {
        int32_t bg = SH_BG[c];
        if (in == 0u || slot > SH_NEUTRAL) {
            rgb[c] = (uint8_t)bg;
            continue;
        }
        int32_t v = bg + (((int32_t)SH_BASE[slot][c] - bg) * (int32_t)SH_GAMMA_Q8[in] >> 8);
        rgb[c] = (uint8_t)sh_clamp(v, 0, 255);
    }
}

uint16_t sh_palette_565(uint32_t idx)
{
    uint8_t c[3];
    sh_palette_rgb(idx, c);
    return (uint16_t)(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3));
}
