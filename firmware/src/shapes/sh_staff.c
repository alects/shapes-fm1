/* SPDX-License-Identifier: MIT */
/* The staff view: her playing written down as it happens, in the ring's colours. What she played is kept as times
 * (sh_staff_ev_t); the notes, rests, bars and ties are worked out from those times every frame, at the tempo of the
 * moment, so a new tempo or clef rewrites the page. Integer only, like the rest. */
#include "sh_staff.h"
#include "sh_fix.h"
#include "sh_pcs.h"
#include "sh_font.h"
#include "sh_play.h"

#define FULL 32767
#define SP 2560                                       /* a staff space: 10 px, Q8 */
#define HS (SP / 2)                                   /* a step: line to space */
#define BAR_PAD (6 * 256)
#define VIEW_W (188 * 256)                            /* the music's width on screen: about two bars */
#define X0 (48 * 256)                                 /* where the music starts: after the clef and the time */
#define XR (237 * 256)
#define ITEMS 160

/* how each pitch class is written: on which letter, with which sign (the same spelling as the ring's names) */
static const int8_t LETTER[12] = { 0, 0, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
static const int8_t ACC[12] = { 0, 1, 0, -1, 0, 0, 1, 0, -1, 0, -1, 0 };
static int step_of(int note) { return (note / 12 - 1) * 7 + LETTER[note % 12]; }   /* C4 = 28, E4 = 30 */

/* ---- the clefs: which lines, where they sit ---- */

typedef struct {
    int lo, hi;                                       /* the lowest and highest lines, as steps */
    int32_t ylo;                                      /* y of the lowest line, Q8 (on a pixel centre) */
    int rest_mid;                                     /* the middle line rests sit by */
    int32_t names_y;                                  /* where note names go, when shown */
} geo_t;

static geo_t geo(int clef)
{
    geo_t g;
    if (clef == SH_CLEF_BASS) {
        g.lo = 18, g.hi = 26, g.ylo = 178 * 256 + 128, g.rest_mid = 22, g.names_y = 196 * 256;
    } else if (clef == SH_CLEF_GRAND) {               /* the great staff: bass and treble, middle C's line left out */
        g.lo = 18, g.hi = 38, g.ylo = 168 * 256 + 128, g.rest_mid = 34, g.names_y = 187 * 256;
    } else {
        g.lo = 30, g.hi = 38, g.ylo = 126 * 256 + 128, g.rest_mid = 34, g.names_y = 172 * 256;
    }
    return g;
}
static int32_t ystep(const geo_t *g, int step) { return g->ylo - (step - g->lo) * HS; }
static int is_line(const geo_t *g, int step, int grand)
{
    return step >= g->lo && step <= g->hi && !((step - g->lo) & 1) && !(grand && step == 28);
}

/* ---- what the times say: notes, rests, bars ---- */

static int beats_of(uint32_t ms, uint32_t beat) { return (int)((ms + beat / 2u) / beat); }

static int put(sh_staff_item_t *it, int k, int max, int32_t at, int rest, int len, int tie, int ev)
{
    if (k < max) {
        it[k].at = at;
        it[k].rest = (uint8_t)rest;
        it[k].len = (uint8_t)len;
        it[k].tie = (uint8_t)tie;
        it[k].ev = (uint16_t)ev;
    }
    return k + 1;
}

/* a note of len eighths from at: split at bar lines, and into lengths that can be written (no 5 or 7), tied */
static int put_note(sh_staff_item_t *it, int k, int max, int32_t at, int len, int ev)
{
    for (int first = 1; len > 0; first = 0) {
        int room = 8 - (int)(at & 7), piece = len < room ? len : room;
        piece = piece == 5 || piece == 7 ? piece - 1 : piece;
        k = put(it, k, max, at, 0, piece, !first, ev);
        at += piece;
        len -= piece;
    }
    return k;
}

int sh_staff_layout(const sh_t *s, sh_staff_item_t *it, int max)
{
    int k = 0, n;
    const sh_sn_t *song = sh_play_song(s, &n);
    if (song) {                                       /* a song: its own notes, as written */
        int32_t at = 0;
        for (int i = 0; i < n; i++) {
            k = put_note(it, k, max, at, song[i].len, i);
            at += song[i].len;
        }
        return k < max ? k : max;
    }
    const sh_staff_t *st = &s->staff;
    uint32_t beat = 60000u / (s->bpm ? s->bpm : 80u);
    int32_t pos = st->base;                           /* (eighths; her notes are counted in quarters) */
    for (int i = 0; i < st->n; i++) {
        const sh_staff_ev_t *e = &st->ev[i], *nx = i + 1 < st->n ? &st->ev[i + 1] : 0;
        uint32_t end = e->keys ? s->now : e->off;     /* held: it grows */
        if (nx && (e->keys || end > nx->on))
            end = nx->on;                             /* (held into the next note: it ends there) */
        int v = 2 * sh_clamp(beats_of(end - e->on, beat), 1, 4);
        k = put_note(it, k, max, pos, v, i);
        pos += v;
        if (nx && !e->keys && e->off < nx->on) {      /* a pause before the next: a rest */
            int r = 2 * beats_of(nx->on - e->off, beat);
            if (r >= 8)                               /* a long one: rest to the end of the bar, start the next */
                r = (pos & 7) ? 8 - (int)(pos & 7) : 8;
            while (r > 0) {
                int b = (int)(pos & 7), w = b == 0 && r >= 8 ? 8 : !(b & 3) && r >= 4 ? 4 : 2;
                k = put(it, k, max, pos, 1, w, 0, i);
                pos += w;
                r -= w;
            }
        }
    }
    return k < max ? k : max;
}

static void drop_oldest(sh_t *s)
{
    sh_staff_t *st = &s->staff;
    sh_staff_item_t it[ITEMS];
    int k = sh_staff_layout(s, it, ITEMS);
    for (int i = 0; i < k; i++)
        if (it[i].ev == 1u && !it[i].rest) {
            st->base = it[i].at;
            break;
        }
    for (int i = 1; i < st->n; i++)
        st->ev[i - 1] = st->ev[i];
    st->n--;
}

void sh_staff_key(sh_t *s, int key, int note, int down)
{
    sh_staff_t *st = &s->staff;
    uint32_t bit = 1u << key;
    if (down) {
        sh_staff_ev_t *last = st->n ? &st->ev[st->n - 1] : 0;
        if (last && last->keys && s->now - last->on <= SH_CHORD_WAIT_MS && last->n < 6u) {   /* pressed together */
            int j = last->n++;
            for (; j > 0 && last->note[j - 1] > note; j--)
                last->note[j] = last->note[j - 1];
            last->note[j] = (uint8_t)note;
            last->keys |= bit;
            return;
        }
        if (last && !last->keys && s->now - last->off > SH_STAFF_FRESH_MS) {   /* a long quiet: a fresh page */
            st->n = 0;
            st->base = 0;
            st->scroll = 0;
        }
        if (st->n == SH_STAFF_MAX)
            drop_oldest(s);
        if (st->n == 0) {                             /* a new page: the beat starts with her, and clicks at once */
            s->beat_t0 = s->now;
            s->beat_n = 0;
            if (s->click && s->view == SH_VIEW_STAFF && s->play.game == SH_GAME_FREE)
                s->click_out = 2;
        }
        sh_staff_ev_t *e = &st->ev[st->n++];
        e->on = s->now;
        e->off = 0;
        e->keys = bit;
        e->note[0] = (uint8_t)note;
        e->n = 1;
        e->chord_kind = -1;
        e->chord_root = 0;
    } else {
        for (int i = st->n - 1; i >= 0; i--)
            if (st->ev[i].keys & bit) {
                st->ev[i].keys &= ~bit;
                if (!st->ev[i].keys)
                    st->ev[i].off = s->now;
                return;
            }
    }
}

static uint32_t beat_ms(const sh_t *s) { return 60000u / (s->bpm ? s->bpm : 80u); }

/* the click: one per beat, counted from her first note, while the page is alive (she's playing, or paused less than
 * SH_STAFF_FRESH_MS). Every fourth is the bar's first, for the host to accent */
static void click_frame(sh_t *s)
{
    uint32_t b = beat_ms(s), n = (s->now - s->beat_t0) / b;
    if (n == s->beat_n)
        return;
    s->beat_n = n;
    const sh_staff_t *st = &s->staff;
    const sh_staff_ev_t *last = st->n ? &st->ev[st->n - 1] : 0;
    int alive = last && (last->keys || s->now - last->off < SH_STAFF_FRESH_MS);
    if (s->click && s->view == SH_VIEW_STAFF && alive && s->play.game == SH_GAME_FREE)
        s->click_out = (n & 3u) ? 1u : 2u;
}

void sh_set_click(sh_t *s, int on)
{
    s->click = on ? 1u : 0u;
    if (!on)
        s->click_out = 0;
}

int sh_click(sh_t *s)
{
    int c = s->click_out;
    s->click_out = 0;
    return c;
}

void sh_staff_tempo(sh_t *s, int bpm)                 /* a new tempo keeps the count: the same beat, the same place in it */
{
    uint32_t was = beat_ms(s);
    uint64_t q8 = sh_mu64(s->now - s->beat_t0, 256u) / was;
    s->bpm = (uint16_t)bpm;
    s->beat_t0 = s->now - (uint32_t)(q8 * beat_ms(s) / 256u);
}

void sh_staff_chord(sh_t *s, int root, int kind)
{
    sh_staff_t *st = &s->staff;
    if (st->n) {
        st->ev[st->n - 1].chord_kind = (int8_t)kind;
        st->ev[st->n - 1].chord_root = (uint8_t)root;
    }
}

/* ---- drawing ---- */

/* a pen line through points (x, y, radius in hundredths of a staff space, y up), smooth (Catmull-Rom) or straight */
typedef struct { int16_t x, y, r; } pt_t;

static void pen(sh_fb_t *fb, const pt_t *p, int n, int32_t ox, int32_t oy, int smooth, uint32_t slot, uint32_t in)
{
    for (int i = 0; i + 1 < n; i++) {
        const pt_t *a = &p[i > 0 ? i - 1 : 0], *b = &p[i], *c = &p[i + 1], *d = &p[i + 2 < n ? i + 2 : n - 1];
        for (int k = 0; k < 12; k++) {
            int64_t t = k * 256 / 12, t2 = sh_m64(t, t), t3 = sh_m64(t2, t);   /* Q8, Q16, Q24 */
            int64_t x, y;
            if (smooth) {
                x = (sh_m64(2 * b->x, 16777216) + sh_m64(sh_m64(-a->x + c->x, t), 65536) +
                     sh_m64(sh_m64(2 * a->x - 5 * b->x + 4 * c->x - d->x, t2), 256) + sh_m64(-a->x + 3 * b->x - 3 * c->x + d->x, t3)) / 2;
                y = (sh_m64(2 * b->y, 16777216) + sh_m64(sh_m64(-a->y + c->y, t), 65536) +
                     sh_m64(sh_m64(2 * a->y - 5 * b->y + 4 * c->y - d->y, t2), 256) + sh_m64(-a->y + 3 * b->y - 3 * c->y + d->y, t3)) / 2;
            } else {
                x = sh_m64(b->x, 16777216) + sh_m64(sh_m64(c->x - b->x, t), 65536);
                y = sh_m64(b->y, 16777216) + sh_m64(sh_m64(c->y - b->y, t), 65536);
            }
            int32_t r = b->r + (int32_t)(sh_m64(c->r - b->r, t) / 256);
            int32_t px = ox + (int32_t)(sh_m64(x, SP) / 100 / 16777216), py = oy - (int32_t)(sh_m64(y, SP) / 100 / 16777216);
            sh_disc(fb, px, py, r * SP / 100, slot, in);
        }
    }
    sh_disc(fb, ox + p[n - 1].x * SP / 100, oy - p[n - 1].y * SP / 100, p[n - 1].r * SP / 100, slot, in);
}

/* the treble clef, from the hook at the bottom up the spine, round the top, down into the curl round G's line (y = 1) */
static const pt_t G_CLEF[] = {
    { -45, -115, 30 }, { -30, -150, 9 }, { 10, -162, 8 }, { 42, -128, 9 }, { 44, -60, 10 }, { 34, 80, 11 },
    { 26, 220, 10 }, { 30, 350, 9 }, { 46, 455, 7 }, { 50, 540, 6 }, { 24, 575, 6 }, { -12, 520, 8 },
    { -36, 440, 11 }, { -58, 330, 15 }, { -88, 225, 17 }, { -104, 125, 17 }, { -88, 30, 14 }, { -30, -22, 9 },
    { 45, -10, 8 }, { 92, 45, 12 }, { 104, 125, 14 }, { 70, 190, 10 }, { 6, 202, 7 }, { -40, 160, 8 },
    { -36, 105, 9 }, { 2, 80, 8 }, { 30, 105, 7 },
};
/* the bass clef: the head on F's line (y = 3), the curve over and down, and its two dots */
static const pt_t F_CLEF[] = {
    { 8, 300, 34 }, { 20, 352, 10 }, { 70, 392, 8 }, { 140, 380, 11 }, { 176, 320, 15 }, { 168, 230, 15 },
    { 120, 140, 12 }, { 50, 64, 9 }, { -20, 10, 6 },
};
/* the quarter rest: a zig, a zag, and a hook */
static const pt_t Q_REST[] = {
    { -28, 140, 7 }, { 30, 70, 16 }, { -22, 8, 8 }, { 32, -58, 16 }, { -18, -54, 9 }, { -26, -96, 10 }, { 2, -132, 8 },
};

/* a note head: a filled oval, tilted, or the same with a slit (half), or the round whole note with its slanted hole */
static void head(sh_fb_t *fb, int32_t cx, int32_t cy, int kind, int32_t scale, uint32_t slot, uint32_t in)
{
    int32_t rx = (kind == 2 ? 1840 : 1580) * scale >> 8, ry = (kind == 2 ? 1180 : 1130) * scale >> 8;
    int32_t c = kind == 2 ? 32767 : 30792, s = kind == 2 ? 0 : -11207;          /* -20 degrees: rising to the right */
    int32_t irx = (kind == 2 ? 880 : 1180) * scale >> 8, iry = (kind == 2 ? 640 : 420) * scale >> 8;
    int32_t ic = kind == 2 ? 18795 : 26842, is = kind == 2 ? -26842 : -18795;  /* the hole: -55 or -35 degrees */
    /* in 32 bits (no 64-bit products in this hot loop: sh_fix.h): the point turned into the oval's frame, then its
     * distance as (u / rx)^2 + (v / ry)^2 with the ratios in Q10, against 1 (1 << 20) */
    const int32_t orx = (1 << 20) / rx, ory = (1 << 20) / ry, oirx = (1 << 20) / irx, oiry = (1 << 20) / iry;
    int x0 = (cx - rx) >> 8, x1 = (cx + rx) >> 8, y0 = (cy - rx) >> 8, y1 = (cy + rx) >> 8;
    for (int py = y0; py <= y1; py++)
        for (int px = x0; px <= x1; px++) {
            int cov = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) {
                    int32_t dx = px * 256 + sx * 64 + 32 - cx, dy = py * 256 + sy * 64 + 32 - cy;
                    int32_t u = (dx * c + dy * s) >> 15, v = (dy * c - dx * s) >> 15;
                    int32_t a = (u * orx) >> 10, b = (v * ory) >> 10;
                    if (a * a + b * b > (1 << 20))
                        continue;
                    if (kind) {
                        int32_t iu = (dx * ic + dy * is) >> 15, iv = (dy * ic - dx * is) >> 15;
                        int32_t ia = (iu * oirx) >> 10, ib = (iv * oiry) >> 10;
                        if (ia * ia + ib * ib <= (1 << 20))
                            continue;
                    }
                    cov++;
                }
            if (cov)
                sh_plot(fb, px, py, slot, (in * (uint32_t)cov + 8u) / 16u);
        }
}

static void vline(sh_fb_t *fb, int32_t x, int32_t ya, int32_t yb, uint32_t slot, uint32_t in)   /* about 1.3 px */
{
    sh_line(fb, x, ya, x, yb, slot, in);
    sh_line(fb, x + 80, ya, x + 80, yb, slot, in);
}

static void sign(sh_fb_t *fb, int acc, int32_t x, int32_t y, uint32_t slot, uint32_t in)
{
    if (acc > 0) {                                    /* sharp */
        vline(fb, x - 400, y - 3300, y + 2700, slot, in);
        vline(fb, x + 400, y - 2700, y + 3300, slot, in);
        for (int k = -1; k <= 1; k += 2)
            for (int w = 0; w < 3; w++)
                sh_line(fb, x - 900, y + k * 1000 + 300 + w * 90 - 120, x + 1000, y + k * 1000 - 300 + w * 90 - 120, slot, in);
    } else if (acc < 0) {                             /* flat */
        vline(fb, x - 600, y - 4300, y + 1300, slot, in);
        static const pt_t BOWL[] = { { -24, 0, 5 }, { 0, 22, 6 }, { 26, 20, 9 }, { 24, -6, 9 }, { -24, -50, 5 } };
        pen(fb, BOWL, 5, x, y, 1, slot, in);
    } else {                                          /* natural */
        vline(fb, x - 600, y - 3300, y + 1300, slot, in);
        vline(fb, x + 500, y - 1300, y + 3300, slot, in);
        for (int k = -1; k <= 1; k += 2)
            for (int w = 0; w < 3; w++)
                sh_line(fb, x - 600, y + k * 900 + 250 + w * 90 - 120, x + 580, y + k * 900 - 250 + w * 90 - 120, slot, in);
    }
}

static void tie(sh_fb_t *fb, int32_t xa, int32_t xb, int32_t y, int below, uint32_t slot, uint32_t in)
{
    int32_t dir = below ? 1 : -1, sag = 700 + (xb - xa) / 14;
    for (int w = 0; w < 3; w++) {                     /* thicker in the middle */
        int32_t px = xa, py = y;
        for (int k = 1; k <= 12; k++) {
            int32_t t = k * 256 / 12, bend = t * (256 - t) * 4 / 256;   /* 0..256 */
            int32_t qx = xa + (xb - xa) * t / 256, qy = y + dir * (bend * (sag + w * 70) / 256);
            sh_line(fb, px, py, qx, qy, slot, in);
            px = qx;
            py = qy;
        }
    }
}

static void rect(sh_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t slot, uint32_t in)
{
    for (int y = (y0 + 128) >> 8; y <= (y1 - 128) >> 8; y++)
        for (int x = (x0 + 128) >> 8; x <= (x1 - 128) >> 8; x++)
            sh_plot(fb, x, y, slot, in);
}

static uint32_t fade_at(int32_t x)                    /* Q15: notes slide out under the clef */
{
    if (x < X0 - 6 * 256 || x > XR)
        return 0;
    return x >= X0 + 10 * 256 ? FULL : (uint32_t)((x - X0 + 6 * 256) * FULL / (16 * 256));
}

static int32_t width(int len)                         /* room for a note: longer notes more, but not in proportion */
{
    static const uint8_t W[9] = { 0, 13, 21, 26, 30, 34, 37, 41, 44 };
    return (len < 1 ? 1 : len > 8 ? 44 : W[len]) * 256;
}

/* one chord (or note) of one staff: ledger lines, heads, dots, signs, the stem. up: -1 to decide, else 0 or 1;
 * tip: where the stem ends (0 to decide). Returns the top of what it drew; *sx, *sy: the stem's end */
static int32_t group(sh_t *s, const geo_t *g, int grand, int mid, const uint8_t *notes, int n, int32_t x, int len,
                     int draw_signs, int8_t *acc_state, uint32_t in, int32_t *heads_y, int *below, int up, int32_t tip,
                     int32_t *sx, int32_t *sy)
{
    sh_fb_t *fb = &s->fb;
    int step[6] = { 0 }, flip[6] = { 0 };
    for (int i = 0; i < n; i++)
        step[i] = step_of(notes[i]);
    if (up < 0)
        up = n == 1 ? step[0] < mid : (mid - step[0]) >= (step[n - 1] - mid);   /* the note farthest from the middle */
    int whole = len == 8, hollow = len >= 4;
    if (up || whole) {                                /* seconds: the upper head on the other side of the stem */
        for (int i = 1; i < n; i++)
            flip[i] = step[i] - step[i - 1] <= 1 && !flip[i - 1];
    } else {
        for (int i = n - 2; i >= 0; i--)
            flip[i] = step[i + 1] - step[i] <= 1 && !flip[i + 1];
    }
    int32_t hw = whole ? 1840 : 1580, off = 2 * hw - 260;
    int32_t xl = x - hw, xr = x + hw;
    for (int i = 0; i < n; i++)
        if (flip[i]) {
            if (up || whole)
                xr = x + off + hw;
            else
                xl = x - off - hw;
        }
    for (int i = 0; i < n; i++) {                     /* ledger lines, out to the furthest note */
        int st = step[i];
        for (int l = st; l < g->lo; l++)
            if (!((g->lo - l) & 1))
                sh_line(fb, xl - 700, ystep(g, l), xr + 700, ystep(g, l), SH_NEUTRAL, 7u * in / 15u);
        for (int l = g->hi + 1; l <= st; l++)
            if (!((l - g->hi) & 1))
                sh_line(fb, xl - 700, ystep(g, l), xr + 700, ystep(g, l), SH_NEUTRAL, 7u * in / 15u);
        if (grand && st == 28)
            sh_line(fb, xl - 700, ystep(g, 28), xr + 700, ystep(g, 28), SH_NEUTRAL, 7u * in / 15u);
    }
    int32_t top = 1 << 30;
    for (int i = 0; i < n; i++) {                     /* heads, dots */
        int32_t hx = x + (flip[i] ? ((up || whole) ? off : -off) : 0), hy = ystep(g, step[i]);
        uint32_t pc = (uint32_t)notes[i] % 12u;
        head(fb, hx, hy, !hollow ? 0 : whole ? 2 : 1, 256, sh_hue(pc), in);
        heads_y[i] = hy;
        top = hy - 1300 < top ? hy - 1300 : top;
        if (len == 3 || len == 6)                     /* the dot, in a space: up a step from a line */
            sh_disc(fb, xr + 1100, hy - ((step[i] - g->lo) & 1 ? 0 : HS), 400, sh_hue(pc), in);
    }
    if (draw_signs) {                                 /* signs the bar needs, in columns so they don't collide */
        int col_step[6], col_of[6], placed = 0;
        for (int i = n - 1; i >= 0; i--) {
            int a = ACC[notes[i] % 12], st = step[i];
            if (acc_state[st] == a)
                continue;
            acc_state[st] = (int8_t)a;
            int c = 0;
            for (int busy = 1; busy; ) {
                busy = 0;
                for (int j = 0; j < placed; j++)
                    if (col_of[j] == c && (col_step[j] - st < 5 && st - col_step[j] < 5))
                        busy = 1;
                c += busy;
            }
            col_step[placed] = st;
            col_of[placed++] = c;
            sign(fb, a, xl - 1200 - c * 1500, ystep(g, st), sh_hue((uint32_t)notes[i] % 12u), in);
        }
    }
    *sx = x;
    *sy = 0;
    if (!whole) {                                     /* the stem: three and a half spaces, at least to the middle */
        int32_t ya = ystep(g, up ? step[0] : step[n - 1]), yb = ystep(g, up ? step[n - 1] : step[0]);
        int32_t end = up ? yb - 7 * HS : yb + 7 * HS, ym = ystep(g, mid);
        end = up ? (end > ym ? ym : end) : (end < ym ? ym : end);
        if (tip)
            end = tip;
        int32_t stx = up ? x + hw - 300 : x - hw + 140;
        vline(fb, stx, up ? ya - 200 : ya + 200, end, SH_NEUTRAL, 10u * in / 15u);
        top = up && end < top ? end : top;
        *sx = stx;
        *sy = end;
    }
    *below = up;
    return top;
}

static void flag(sh_fb_t *fb, int32_t x, int32_t y, int up, uint32_t in)   /* an eighth's flag, from the stem's end */
{
    static const int8_t F[][2] = { { 0, 0 }, { 2, 3 }, { 5, 6 }, { 6, 9 }, { 5, 12 } };
    for (int w = 0; w < 2; w++)
        for (int k = 0; k + 1 < 5; k++) {
            int32_t ya = F[k][1] * 256 * (up ? 1 : -1), yb = F[k + 1][1] * 256 * (up ? 1 : -1);
            sh_line(fb, x + 80 + F[k][0] * 256 + w * 110, y + ya, x + 80 + F[k + 1][0] * 256 + w * 110, y + yb, SH_NEUTRAL, in);
        }
}

typedef struct {                                      /* one item to draw: its notes, its look */
    uint8_t note[6], n;
    int8_t chord_kind;
    uint8_t chord_root;
    uint32_t in, sym_in;
} look_t;

static void look_of(sh_t *s, const sh_staff_item_t *t, look_t *o)
{
    int n;
    const sh_sn_t *song = sh_play_song(s, &n);
    o->chord_kind = -1;
    o->sym_in = 9;
    if (song) {                                       /* the song: played, next (breathing), still to come */
        const sh_sn_t *e = &song[t->ev];
        int mark = sh_play_mark(s);
        uint32_t pulse = sh_play_pulse(s);
        o->note[0] = e->note;
        o->n = 1;
        o->in = (int)t->ev < mark ? 11u : (int)t->ev == mark && s->play.end_t > 1500u ? 7u + 7u * pulse / 256u : 6u;
        if (e->chord) {
            o->chord_kind = (int8_t)SH_SN_KIND(e->chord);
            o->chord_root = (uint8_t)SH_SN_ROOT(e->chord);
            if ((int)t->ev == mark && s->play.part == SH_PART_CHORDS && s->play.waiting)
                o->sym_in = 9u + 6u * pulse / 256u;
        }
        return;
    }
    const sh_staff_ev_t *e = &s->staff.ev[t->ev];
    for (int i = 0; i < e->n; i++)
        o->note[i] = e->note[i];
    o->n = e->n;
    o->in = (e->keys && t->ev == s->staff.n - 1u) ? 15u : 11u;
    o->chord_kind = e->chord_kind;
    o->chord_root = e->chord_root;
}

static void draw_items(sh_t *s, const geo_t *g, uint32_t dt)
{
    sh_fb_t *fb = &s->fb;
    sh_staff_t *st = &s->staff;
    int grand = s->clef == SH_CLEF_GRAND, n_song;
    const sh_sn_t *song = sh_play_song(s, &n_song);
    static sh_staff_item_t it[ITEMS];
    static int32_t xs[ITEMS];
    int k = sh_staff_layout(s, it, ITEMS);
    int8_t acc_state[64];
    /* where everything goes, before scrolling: bars start with a little room; longer notes take more */
    int32_t x = 0, bar_x0[ITEMS / 2 + 2], focus_bar = 0, first_bar = k ? it[0].at >> 3 : 0;
    int nbars = 0, mark = song ? sh_play_mark(s) : -1;
    for (int i = 0; i < k; i++) {
        if (i == 0 || (it[i].at >> 3) != (it[i - 1].at >> 3)) {
            if (nbars < ITEMS / 2 + 1)
                bar_x0[nbars++] = x;
            x += BAR_PAD;
        }
        xs[i] = x;
        x += width(it[i].len);
        if (song ? (int)it[i].ev <= mark : 1)
            focus_bar = (it[i].at >> 3) - first_bar;
    }
    if (nbars < ITEMS / 2 + 2)
        bar_x0[nbars] = x;
    /* the page: free play keeps her newest bar and the one before; a song keeps her bar and what's next */
    int32_t want = 0;
    if (nbars) {
        int fb_ = focus_bar < nbars ? focus_bar : nbars - 1;
        want = bar_x0[fb_];
        if (!song && fb_ > 0 && bar_x0[fb_ + 1] - bar_x0[fb_ - 1] <= VIEW_W)
            want = bar_x0[fb_ - 1];
    }
    if (want - st->scroll > 120 * 256 || st->scroll - want > 120 * 256)
        st->scroll = want + (want > st->scroll ? -60 * 256 : 60 * 256);   /* a new page: jump most of the way */
    if (want != st->scroll) {
        int32_t d = (want - st->scroll) * (int32_t)(dt > 60u ? 60u : dt) / 160;
        st->scroll += d ? d : (want > st->scroll ? 1 : -1);
    }

    int32_t bar = -1, prev_x = 0, beam_tip = 0, beam_x = 0;
    int prev_below[2] = { 0, 0 }, prev_n[2] = { 0, 0 }, beam_up = 0;
    for (int i = 0; i < k; i++) {
        sh_staff_item_t *t = &it[i];
        if (t->at >> 3 != bar) {                      /* a new bar: its signs start over, and a line before it */
            bar = t->at >> 3;
            for (int j = 0; j < 64; j++)
                acc_state[j] = 0;
            if (i) {
                int32_t bx = X0 + xs[i] - BAR_PAD - st->scroll + 256;
                uint32_t bi = (6u * fade_at(bx) + FULL / 2) / FULL;
                if (bi)
                    sh_line(fb, bx, ystep(g, g->hi), bx, ystep(g, g->lo), SH_NEUTRAL, bi);
            }
        }
        int32_t hx = X0 + xs[i] - st->scroll + 8 * 256;
        uint32_t f = fade_at(hx);
        look_t o;
        look_of(s, t, &o);
        uint32_t in = (o.in * f + FULL / 2) / FULL;
        if (t->rest) {
            int32_t ym = ystep(g, g->rest_mid);
            if (!in)
                continue;
            if (t->len == 8)                          /* the whole rest hangs from the line above the middle */
                rect(fb, hx + 1400, ym - 2 * HS, hx + 3700, ym - 2 * HS + 1300, SH_NEUTRAL, 9u * in / 15u);
            else if (t->len == 4)                     /* the half rest sits on the middle line */
                rect(fb, hx - 1150, ym - 1300, hx + 1150, ym, SH_NEUTRAL, 9u * in / 15u);
            else
                pen(fb, Q_REST, (int)(sizeof Q_REST / sizeof Q_REST[0]), hx, ym, 0, SH_NEUTRAL, 9u * in / 15u);
            continue;
        }
        /* a beamed pair: two eighths in one beat share a direction and a level */
        int beam = t->len == 1 && !(t->at & 1) && i + 1 < k && it[i + 1].len == 1 && !it[i + 1].rest &&
                   it[i + 1].at == t->at + 1;
        int beamed = t->len == 1 && (t->at & 1) && i > 0 && it[i - 1].len == 1 && !it[i - 1].rest &&
                     it[i - 1].at == t->at - 1;
        if (beam) {
            look_t o2;
            look_of(s, &it[i + 1], &o2);
            int lo = 99, hi = -99, mid = s->clef == SH_CLEF_BASS ? 22 : 34;
            for (int j = 0; j < o.n; j++) {
                lo = step_of(o.note[j]) < lo ? step_of(o.note[j]) : lo;
                hi = step_of(o.note[j]) > hi ? step_of(o.note[j]) : hi;
            }
            for (int j = 0; j < o2.n; j++) {
                lo = step_of(o2.note[j]) < lo ? step_of(o2.note[j]) : lo;
                hi = step_of(o2.note[j]) > hi ? step_of(o2.note[j]) : hi;
            }
            if (grand)
                mid = lo >= 28 ? 34 : 22;
            beam_up = (mid - lo) >= (hi - mid);
            beam_tip = beam_up ? ystep(g, hi) - 7 * HS : ystep(g, lo) + 7 * HS;
        }
        /* on the great staff, notes from middle C up are the treble's, below it the bass's */
        uint8_t part[2][6];
        int pn[2] = { 0, 0 };
        for (int j = 0; j < o.n; j++) {
            int which = grand && o.note[j] < 60;
            part[which][pn[which]++] = o.note[j];
        }
        int32_t top = 1 << 30;
        for (int w = 0; w < 2; w++) {
            if (!pn[w])
                continue;
            int32_t hy[6], sx, sy;
            int below = 0;
            int mid = grand ? (w ? 22 : 34) : (s->clef == SH_CLEF_BASS ? 22 : 34);
            if (!in) {                                /* (off screen: its signs still count for the bar) */
                for (int j = 0; j < pn[w]; j++)
                    if (!t->tie)
                        acc_state[step_of(part[w][j])] = (int8_t)ACC[part[w][j] % 12];
                continue;
            }
            int32_t tp = group(s, g, grand, mid, part[w], pn[w], hx, t->len, !t->tie, acc_state, in, hy, &below,
                               beam || beamed ? beam_up : -1, beam || beamed ? beam_tip : 0, &sx, &sy);
            top = tp < top ? tp : top;
            if (beam)
                beam_x = sx;
            if (beamed && fade_at(beam_x))            /* the beam: a solid bar from the first stem to this one */
                rect(fb, beam_x - 64, beam_up ? sy - 128 : sy - 1000, sx + 192, beam_up ? sy + 1000 : sy + 128,
                     SH_NEUTRAL, 10u * in / 15u);
            if (t->len == 1 && !beam && !beamed && sy)
                flag(fb, sx, sy, below, 10u * in / 15u);
            if (t->tie && prev_n[w] == pn[w] && fade_at(prev_x))
                for (int j = 0; j < pn[w]; j++)
                    tie(fb, prev_x + 1500, hx - 1500, hy[j] + (prev_below[w] ? 1200 : -1200), prev_below[w],
                        sh_hue((uint32_t)part[w][j] % 12u), in * 3u / 4u);
            prev_n[w] = pn[w];
            prev_below[w] = below;
        }
        prev_x = hx;
        if (!in)
            continue;
        if (!t->tie && o.chord_kind >= 0) {           /* the chord's name above it, as on a lead sheet */
            char sym[12];
            int32_t y = ystep(g, g->hi) - 3200;
            y = top - 1800 < y ? top - 1800 : y;
            sh_chord_label(o.chord_root, o.chord_kind, s->names, sym, (int)sizeof sym);
            sh_text(fb, sym, hx, y, 9 * 256, SH_NEUTRAL, (o.sym_in * f + FULL / 2) / FULL);
        }
        if (!t->tie && s->map && o.n == 1u)           /* and each note's name below, when they're shown */
            sh_text(fb, sh_note_label((uint32_t)o.note[0] % 12u, s->names), hx, g->names_y, 8 * 256,
                    sh_hue((uint32_t)o.note[0] % 12u), in * 3u / 4u);
    }
    /* the last bar's closing line, once it's full */
    if (k && !((it[k - 1].at + it[k - 1].len) & 7)) {
        int32_t bx = X0 + x - st->scroll + 2 * 256;
        uint32_t bi = (6u * fade_at(bx) + FULL / 2) / FULL;
        if (bi)
            sh_line(fb, bx, ystep(g, g->hi), bx, ystep(g, g->lo), SH_NEUTRAL, bi);
    }
}

/* play along: the song's notes placed by time, sliding left to a line just after the clef. What she played there
 * stays lit; what went by dims. A bloom where each note was caught */
#define PLAY_X (74 * 256)
#define PX8 (14 * 256)                                /* an eighth's width: a beat is 28 px, about six on screen */

static int32_t along_x(const sh_t *s, int32_t eighths) { return PLAY_X + (int32_t)(sh_m64(sh_m64(eighths, 256) - s->play.pt, PX8) >> 8); }

static void draw_along(sh_t *s, const geo_t *g)
{
    sh_fb_t *fb = &s->fb;
    const sh_play_t *p = &s->play;
    int n, grand = s->clef == SH_CLEF_GRAND;
    const sh_sn_t *sn = sh_play_song(s, &n);
    if (!sn)
        return;
    uint32_t pulse = sh_play_pulse(s);
    int8_t acc_state[64];
    int32_t bar = -1;
    int beam_up = 0;
    int32_t beam_tip = 0, beam_x = 0;
    int total = sh_along_onset(s, n);
    /* the line: where notes are played. It breathes on the beat, brighter while the song is on */
    {
        int32_t ph = p->pt & 511, u = 512 - (ph < 0 ? -ph : ph);
        uint32_t li = 5u + (uint32_t)(p->started ? u * 4 / 512 : (int32_t)pulse * 3 / 256);
        if (p->end_t < 1800u)
            li += 8u * (1800u - p->end_t) / 1800u;
        sh_line(fb, PLAY_X, ystep(g, g->hi) - 2 * SP, PLAY_X, ystep(g, g->lo) + 2 * SP, SH_NEUTRAL, li);
        for (int w = 1; w <= 3; w++) {                /* a soft band either side */
            sh_line(fb, PLAY_X + w * 256, ystep(g, g->hi) - 2 * SP, PLAY_X + w * 256, ystep(g, g->lo) + 2 * SP, SH_NEUTRAL, li * (4u - (uint32_t)w) / 6u);
            sh_line(fb, PLAY_X - w * 256, ystep(g, g->hi) - 2 * SP, PLAY_X - w * 256, ystep(g, g->lo) + 2 * SP, SH_NEUTRAL, li * (4u - (uint32_t)w) / 6u);
        }
    }
    for (int32_t b = 1; b * 8 <= total; b++) {        /* bar lines */
        int32_t bx = along_x(s, b * 8) - 6 * 256;
        uint32_t bi = (5u * fade_at(bx) + FULL / 2) / FULL;
        if (bi)
            sh_line(fb, bx, ystep(g, g->hi), bx, ystep(g, g->lo), SH_NEUTRAL, bi);
    }
    for (int i = 0, at = 0; i < n; at += sn[i].len, i++) {
        if (at >> 3 != bar) {
            bar = at >> 3;
            for (int j = 0; j < 64; j++)
                acc_state[j] = 0;
        }
        int32_t hx = along_x(s, at);
        uint32_t f = fade_at(hx), state = i < SH_ALONG_MAX ? p->hit[i] : 0u, in;
        in = state == 1u || state == 2u ? 14u : state == 3u ? 3u : i == p->pos ? 10u + 5u * pulse / 256u : 10u;
        in = (in * f + FULL / 2) / FULL;
        uint8_t note[1] = { sn[i].note };
        int len = sn[i].len;
        int beam = len == 1 && !(at & 1) && i + 1 < n && sn[i + 1].len == 1;
        int beamed = len == 1 && (at & 1) && i > 0 && sn[i - 1].len == 1;
        if (!in) {
            acc_state[step_of(note[0])] = (int8_t)ACC[note[0] % 12];
            continue;
        }
        int mid = grand ? (note[0] < 60 ? 22 : 34) : (s->clef == SH_CLEF_BASS ? 22 : 34);
        if (beam) {
            int a = step_of(sn[i].note), b2 = step_of(sn[i + 1].note), lo = a < b2 ? a : b2, hi = a > b2 ? a : b2;
            beam_up = (mid - lo) >= (hi - mid);
            beam_tip = beam_up ? ystep(g, hi) - 7 * HS : ystep(g, lo) + 7 * HS;
        }
        int32_t hy[6], sx, sy;
        int below;
        int32_t top = group(s, g, grand, mid, note, 1, hx, len, 1, acc_state, in, hy, &below,
                            beam || beamed ? beam_up : -1, beam || beamed ? beam_tip : 0, &sx, &sy);
        if (beam)
            beam_x = sx;
        if (beamed && fade_at(beam_x))
            rect(fb, beam_x - 64, beam_up ? sy - 128 : sy - 1000, sx + 192, beam_up ? sy + 1000 : sy + 128, SH_NEUTRAL,
                 10u * in / 15u);
        if (len == 1 && !beam && !beamed && sy)
            flag(fb, sx, sy, below, 10u * in / 15u);
        if (sn[i].chord) {                            /* (a line of their own, clear of the counter-melody) */
            char sym[12];
            int32_t y = ystep(g, g->hi) - (p->layer >= 2 ? 30 : 13) * 256;
            y = top - 1800 < y ? top - 1800 : y;
            sh_chord_label(SH_SN_ROOT(sn[i].chord), SH_SN_KIND(sn[i].chord), s->names, sym, (int)sizeof sym);
            sh_text(fb, sym, hx, y, 9 * 256, SH_NEUTRAL, (9u * f + FULL / 2) / FULL);
        }
        if (s->map)
            sh_text(fb, sh_note_label((uint32_t)note[0] % 12u, s->names), hx, g->names_y, 8 * 256,
                    sh_hue((uint32_t)note[0] % 12u), in * 3u / 4u);
    }
    if (p->layer >= 2 && s->clef != SH_CLEF_BASS)    /* the band's counter-melody, small and hollow, above her tune */
        for (int h = 0; h * 4 < total; h++) {
            int d = sh_play_descant(s, h);
            int32_t hx = along_x(s, h * 4) + 3 * 256;
            uint32_t f = fade_at(hx), in = (6u * f + FULL / 2) / FULL;
            if (!d || !in)
                continue;
            int st = step_of(d);
            for (int l = g->hi + 2; l <= st; l += 2)
                sh_line(fb, hx - 1600, ystep(g, l), hx + 1600, ystep(g, l), SH_NEUTRAL, in * 2u / 3u);
            head(fb, hx, ystep(g, st), 1, 190, sh_hue((uint32_t)d % 12u), in);
        }
    for (int b = 0; b < 4; b++) {                     /* where she caught them: a ring opening on the line */
        uint32_t age = p->bloom[b].age;
        if (age >= 600u || !p->bloom[b].note)
            continue;
        int32_t r = 1200 + (int32_t)age * 6, y = ystep(g, step_of(p->bloom[b].note));
        sh_annulus(fb, PLAY_X, y, r, 160, sh_hue((uint32_t)p->bloom[b].note % 12u), 12u * (600u - age) / 600u);
    }
}

void sh_staff_frame(sh_t *s, uint32_t dt)
{
    click_frame(s);
    sh_fb_t *fb = &s->fb;
    geo_t g = geo(s->clef);
    int grand = s->clef == SH_CLEF_GRAND;
    uint32_t calm = (uint32_t)s->calm, lines = 3u + 2u * calm / FULL, ink = 6u + 3u * calm / FULL;

    for (int st = g.lo; st <= g.hi; st++)
        if (is_line(&g, st, grand))
            sh_line(fb, 4 * 256, ystep(&g, st), XR, ystep(&g, st), SH_NEUTRAL, lines);
    if (grand)                                        /* the system's left edge, joining the two staves */
        sh_line(fb, 4 * 256, ystep(&g, g.hi), 4 * 256, ystep(&g, g.lo), SH_NEUTRAL, lines + 1u);

    /* clef(s) and the time: 4 over 4 */
    if (s->clef != SH_CLEF_BASS)
        pen(fb, G_CLEF, (int)(sizeof G_CLEF / sizeof G_CLEF[0]), 17 * 256, ystep(&g, grand ? 30 : g.lo), 1, SH_NEUTRAL, ink);
    if (s->clef != SH_CLEF_TREBLE) {
        int32_t ox = 7 * 256, oy = ystep(&g, 18);
        pen(fb, F_CLEF, (int)(sizeof F_CLEF / sizeof F_CLEF[0]), ox, oy, 1, SH_NEUTRAL, ink);
        sh_disc(fb, ox + 222 * SP / 100, oy - 350 * SP / 100, 400, SH_NEUTRAL, ink);
        sh_disc(fb, ox + 222 * SP / 100, oy - 250 * SP / 100, 400, SH_NEUTRAL, ink);
    }
    for (int w = 0; w < (grand ? 2 : 1); w++) {
        int lo = grand ? (w ? 18 : 30) : g.lo;
        for (int d = 0; d < 2; d++)
            for (int k = 0; k < 2; k++)
                sh_text(fb, "4", 38 * 256 + k * 90, ystep(&g, lo + 2 + d * 4) + 128, 2 * SP - 400, SH_NEUTRAL, ink);
    }

    /* the tempo, top left, as a score has it, and a dot that keeps the beat */
    {
        char t[12];
        int bpm = s->bpm, n = 0;
        t[n++] = '=';
        t[n++] = ' ';
        if (bpm >= 100)
            t[n++] = (char)('0' + bpm / 100);
        t[n++] = (char)('0' + bpm / 10 % 10);
        t[n++] = (char)('0' + bpm % 10);
        t[n] = 0;
        int32_t ty = ystep(&g, g.hi) - 38 * 256, tx = 8 * 256;
        ty = ty > 56 * 256 ? 56 * 256 : ty;
        head(fb, tx, ty + 700, 0, 180, SH_NEUTRAL, ink);
        sh_line(fb, tx + 900, ty + 600, tx + 900, ty - 2000, SH_NEUTRAL, ink);
        sh_text(fb, t, tx + 1500 + sh_text_width(t, 8 * 256) / 2, ty, 8 * 256, SH_NEUTRAL, ink);
        uint32_t beat = beat_ms(s), ph = (s->now - s->beat_t0) % beat;
        int32_t u = (int32_t)(FULL - ph * FULL / beat);
        uint32_t glow = 1u + (uint32_t)(sh_m64(sh_m64(7, u), u) >> 30);
        sh_disc(fb, tx + 1500 + sh_text_width(t, 8 * 256) + 1300, ty, 520, SH_NEUTRAL, glow * (2u + 2u * calm / FULL) / 4u);
    }

    if (s->play.game == SH_GAME_ALONG)
        draw_along(s, &g);
    else
        draw_items(s, &g, dt);
}
