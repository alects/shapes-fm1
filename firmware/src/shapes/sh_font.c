/* SPDX-License-Identifier: MIT */
/* A single-stroke vector font for note letters and chord symbols, drawn with the anti-aliased line so it scales and
 * stays as fine as the ring's hairlines. Glyphs live on a grid 12 units tall (0 at the cap line, 12 on the baseline;
 * lower-case letters sit from 6 to 12). Each glyph is x, y pairs; PU lifts the pen, END ends it. */
#include "sh_font.h"

#define PU -1
#define END -2

typedef struct {
    char c;
    int8_t adv;                                       /* width in units, before spacing */
    const int8_t *d;
} glyph_t;

static const int8_t G_A[] = { 0, 12, 4, 0, 8, 12, PU, 1, 8, 7, 8, END };
static const int8_t G_B[] = { 0, 12, 0, 0, 5, 0, 7, 2, 7, 4, 5, 6, 0, 6, PU, 5, 6, 8, 8, 8, 10, 6, 12, 0, 12, END };
static const int8_t G_C[] = { 8, 2, 6, 0, 2, 0, 0, 2, 0, 10, 2, 12, 6, 12, 8, 10, END };
static const int8_t G_D[] = { 0, 0, 0, 12, 5, 12, 8, 9, 8, 3, 5, 0, 0, 0, END };
static const int8_t G_E[] = { 8, 0, 0, 0, 0, 12, 8, 12, PU, 0, 6, 6, 6, END };
static const int8_t G_F[] = { 8, 0, 0, 0, 0, 12, PU, 0, 6, 6, 6, END };
static const int8_t G_G[] = { 8, 2, 6, 0, 2, 0, 0, 2, 0, 10, 2, 12, 6, 12, 8, 10, 8, 7, 5, 7, END };
static const int8_t G_SHARP[] = { 2, 2, 1, 11, PU, 5, 1, 4, 10, PU, 0, 4, 6, 4, PU, 0, 8, 6, 8, END };
static const int8_t G_FLAT[] = { 0, 0, 0, 12, 3, 12, 5, 10, 5, 8, 3, 6, 0, 7, END };
static const int8_t G_m[] = { 0, 12, 0, 6, PU, 0, 8, 1, 6, 3, 6, 4, 8, 4, 12, PU, 4, 8, 5, 6, 7, 6, 8, 8, 8, 12, END };
static const int8_t G_a[] = { 6, 6, 6, 12, PU, 6, 8, 5, 6, 2, 6, 0, 8, 0, 10, 2, 12, 5, 12, 6, 10, END };
static const int8_t G_j[] = { 3, 6, 3, 13, 2, 14, 0, 14, PU, 3, 3, 3, 4, END };
static const int8_t G_s[] = { 6, 7, 5, 6, 1, 6, 0, 7, 0, 8, 1, 9, 5, 9, 6, 10, 6, 11, 5, 12, 1, 12, 0, 11, END };
static const int8_t G_u[] = { 0, 6, 0, 10, 2, 12, 4, 12, 6, 10, PU, 6, 6, 6, 12, END };
static const int8_t G_2[] = { 0, 2, 2, 0, 6, 0, 8, 2, 8, 4, 0, 12, 8, 12, END };
static const int8_t G_4[] = { 6, 12, 6, 0, 0, 8, 8, 8, END };
static const int8_t G_7[] = { 0, 0, 8, 0, 3, 12, END };
static const int8_t G_PLUS[] = { 3, 1, 3, 7, PU, 0, 4, 6, 4, END };
static const int8_t G_DEG[] = { 3, 0, 5, 1, 5, 3, 3, 4, 1, 3, 1, 1, 3, 0, END };
static const int8_t G_HALF[] = { 3, 0, 5, 1, 5, 3, 3, 4, 1, 3, 1, 1, 3, 0, PU, 0, 5, 6, 0, END };   /* ø: ° with a slash */

static const int8_t G_R[] = { 0, 12, 0, 0, 5, 0, 7, 2, 7, 4, 5, 6, 0, 6, PU, 4, 6, 8, 12, END };
static const int8_t G_M[] = { 0, 12, 0, 0, 4, 7, 8, 0, 8, 12, END };
static const int8_t G_S[] = { 8, 2, 6, 0, 2, 0, 0, 2, 0, 4, 2, 6, 6, 6, 8, 8, 8, 10, 6, 12, 2, 12, 0, 10, END };
static const int8_t G_L[] = { 0, 0, 0, 12, 7, 12, END };
static const int8_t G_T[] = { 0, 0, 8, 0, PU, 4, 0, 4, 12, END };
static const int8_t G_I[] = { 0, 0, 4, 0, PU, 2, 0, 2, 12, PU, 0, 12, 4, 12, END };
static const int8_t G_V[] = { 0, 0, 4, 12, 8, 0, END };
static const int8_t G_o[] = { 3, 6, 5, 7, 6, 9, 5, 11, 3, 12, 1, 11, 0, 9, 1, 7, 3, 6, END };
static const int8_t G_e[] = { 0, 9, 6, 9, 5, 7, 3, 6, 1, 7, 0, 9, 1, 11, 3, 12, 5, 12, 6, 11, END };
static const int8_t G_i[] = { 1, 6, 1, 12, PU, 1, 3, 1, 4, END };
static const int8_t G_l[] = { 1, 0, 1, 12, END };
static const int8_t G_v[] = { 0, 6, 3, 12, 6, 6, END };

static const int8_t G_0[] = { 4, 0, 7, 1, 8, 4, 8, 8, 7, 11, 4, 12, 1, 11, 0, 8, 0, 4, 1, 1, 4, 0, END };
static const int8_t G_1[] = { 0, 3, 3, 0, 3, 12, END };
static const int8_t G_3[] = { 0, 1, 2, 0, 6, 0, 8, 2, 8, 4, 6, 6, 3, 6, PU, 6, 6, 8, 8, 8, 10, 6, 12, 2, 12, 0, 11, END };
static const int8_t G_5[] = { 8, 0, 1, 0, 0, 6, 2, 5, 6, 5, 8, 7, 8, 10, 6, 12, 2, 12, 0, 11, END };
static const int8_t G_6[] = { 7, 1, 5, 0, 3, 0, 1, 2, 0, 6, 0, 10, 2, 12, 6, 12, 8, 10, 8, 8, 6, 6, 2, 6, 0, 8, END };
static const int8_t G_8[] = { 4, 6, 1, 5, 0, 3, 1, 1, 4, 0, 7, 1, 8, 3, 7, 5, 4, 6, 1, 7, 0, 9, 1, 11, 4, 12, 7, 11, 8, 9, 7, 7, 4, 6, END };
static const int8_t G_9[] = { 8, 4, 6, 6, 2, 6, 0, 4, 0, 2, 2, 0, 6, 0, 8, 2, 8, 6, 7, 10, 5, 12, 3, 12, 1, 11, END };
static const int8_t G_EQ[] = { 0, 4, 7, 4, PU, 0, 8, 7, 8, END };

static const glyph_t FONT[] = {
    { '0', 8, G_0 }, { '1', 4, G_1 }, { '3', 8, G_3 }, { '5', 8, G_5 }, { '6', 8, G_6 }, { '8', 8, G_8 }, { '9', 8, G_9 },
    { '=', 7, G_EQ },
    { 'R', 8, G_R }, { 'M', 8, G_M }, { 'S', 8, G_S }, { 'L', 7, G_L }, { 'T', 8, G_T }, { 'I', 4, G_I }, { 'V', 8, G_V },
    { 'o', 6, G_o }, { 'e', 6, G_e }, { 'i', 2, G_i }, { 'l', 2, G_l }, { 'v', 6, G_v },
    { 'A', 8, G_A }, { 'B', 8, G_B }, { 'C', 8, G_C }, { 'D', 8, G_D }, { 'E', 8, G_E }, { 'F', 8, G_F }, { 'G', 8, G_G },
    { '#', 6, G_SHARP }, { 'b', 5, G_FLAT }, { 'm', 8, G_m }, { 'a', 6, G_a }, { 'j', 3, G_j }, { 's', 6, G_s },
    { 'u', 6, G_u }, { '2', 8, G_2 }, { '4', 8, G_4 }, { '7', 8, G_7 }, { '+', 6, G_PLUS }, { '^', 6, G_DEG },
    { '%', 6, G_HALF },
};

static const glyph_t *find(char c)
{
    for (unsigned i = 0; i < sizeof FONT / sizeof FONT[0]; i++)
        if (FONT[i].c == c)
            return &FONT[i];
    return 0;
}

int sh_font_has(char c) { return find(c) != 0; }

int32_t sh_text_width(const char *t, int32_t cap)
{
    int32_t u = 0;
    for (; *t; t++) {
        const glyph_t *g = find(*t);
        u += (g ? g->adv : 6) + 2;
    }
    if (u)
        u -= 2;
    return u * cap / 12;
}

void sh_text(sh_fb_t *fb, const char *t, int32_t cx, int32_t cy, int32_t cap, uint32_t slot, uint32_t inten)
{
    int32_t x = cx - sh_text_width(t, cap) / 2, y = cy - cap / 2;   /* centred on (cx, cy), caps */
    for (; *t; t++) {
        const glyph_t *g = find(*t);
        if (g) {
            const int8_t *d = g->d;
            int pen = 0;
            int32_t px = 0, py = 0;
            for (; *d != END; d++) {
                if (*d == PU) {
                    pen = 0;
                    continue;
                }
                int32_t qx = x + d[0] * cap / 12, qy = y + d[1] * cap / 12;
                d++;
                if (pen)
                    sh_line(fb, px, py, qx, qy, slot, inten);
                px = qx;
                py = qy;
                pen = 1;
            }
        }
        x += ((g ? g->adv : 6) + 2) * cap / 12;
    }
}
