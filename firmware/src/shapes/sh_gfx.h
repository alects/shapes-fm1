/* SPDX-License-Identifier: MIT */
/* An 8-bit indexed framebuffer: each byte is (hue slot << 4) | intensity, intensity 0..15, 0 being the ground whatever
 * the slot. Drawing keeps the brighter of what is there and what is drawn, and the whole buffer fades a step at a time,
 * so anything that moves or ends leaves a short afterglow. 240 x 240 is 56 KB: small enough for the FM-1's pool.
 * Coordinates are Q8 (1/256 px); pixel centres sit at n * 256 + 128. */
#ifndef SH_GFX_H
#define SH_GFX_H
#include <stdint.h>

#define SH_W 240
#define SH_H 240
#define SH_NEUTRAL 12u                                /* the hue slot of lines that belong to no one note */

typedef struct {
    uint8_t px[SH_W * SH_H];
    uint32_t rowsum[SH_H];                            /* each row as last pushed, to find the rows a frame changed */
    uint8_t dirty[SH_H];
    uint8_t force;                                    /* every row dirty next time (a new theme) */
} sh_fb_t;

static inline void sh_plot(sh_fb_t *fb, int x, int y, uint32_t slot, uint32_t inten)
{
    if ((unsigned)x >= SH_W || (unsigned)y >= SH_H || inten == 0u)
        return;
    uint8_t *p = &fb->px[y * SH_W + x];
    if ((*p & 15u) < inten)
        *p = (uint8_t)((slot << 4) | (inten > 15u ? 15u : inten));
}

void sh_fb_clear(sh_fb_t *fb);
void sh_fb_decay(sh_fb_t *fb, uint32_t steps);
int  sh_fb_changed_rows(sh_fb_t *fb);             /* marks dirty[] and returns how many rows this frame changed */
void sh_line(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten);
void sh_line_over(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t inten);   /* covers */
void sh_disc(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, uint32_t slot, uint32_t inten);
void sh_circle(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, uint32_t slot, uint32_t inten);
void sh_annulus(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t r, int32_t hw, uint32_t slot, uint32_t inten);   /* hw: half-width, Q8 */
void sh_fill_convex(sh_fb_t *fb, const int32_t *x, const int32_t *y, int n, uint32_t slot, uint32_t inten);
/* a filled ellipse, anti-aliased. over 0: brighter wins, as everywhere else. over 1: it covers what is under it,
 * dark or light (the friend's body hides the lines behind it; its eyes are darker than its body) */
void sh_ellipse(sh_fb_t *fb, int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint32_t slot, uint32_t inten, int over);
void sh_palette_rgb(uint32_t idx, uint8_t rgb[3]);
uint16_t sh_palette_565(uint32_t idx);

#endif
