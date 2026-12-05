/* SPDX-License-Identifier: MIT */
/* The friend's body (see shapes.h): a hop with squash and stretch, trips out to its notes and home, eyes that blink
 * and look, cheeks that catch a note's colour, a mouth when it sings, and a doze in a long quiet. */
#include "sh_echo.h"
#include "sh_fix.h"
#include "sh_pcs.h"

#define FULL 32767
#define PX 256
#define BODY (12 * PX)                                /* its radius at rest */
#define GRAV 900                                      /* px per s per s: a soft, floaty hop */
#define TOP (SH_KEY_LO + SH_KEYS - 1)

static uint32_t rnd(sh_friend_t *f)
{
    f->seed ^= f->seed << 13;
    f->seed ^= f->seed >> 17;
    f->seed ^= f->seed << 5;
    return f->seed;
}

static void ring_pt(uint32_t pc, int32_t r, int32_t *x, int32_t *y)
{
    uint16_t a = (uint16_t)((pc * 65536u) / 12u);
    *x = SH_CX + ((r * sh_sin(a)) >> 15);
    *y = SH_CY - ((r * sh_cos(a)) >> 15);
}

static void look_at(sh_friend_t *f, int32_t x, int32_t y, int32_t reach)   /* eyes toward a point, reach Q8 px */
{
    int32_t dx = x - f->x, dy = y - f->y;
    int32_t len = (int32_t)sh_isqrt((uint32_t)((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4))) << 4;
    f->wantx = len ? (int32_t)((int64_t)dx * reach / len) : 0;
    f->wanty = len ? (int32_t)((int64_t)dy * reach / len) : 0;
}

static void trip(sh_friend_t *f, int32_t x, int32_t y, uint32_t ms)
{
    f->fx = f->x;
    f->fy = f->y;
    f->tx = x;
    f->ty = y;
    f->trip_t = 0;
    f->trip_len = ms;
    f->vy = 0;
}

void sh_friend_init(sh_t *s)
{
    sh_friend_t *f = &s->friend;
    f->x = SH_CX;
    f->y = SH_CY;
    f->seed = 0x9E3779B9u;
    f->blink_in = 2600;
    f->wander_in = 3500;
}

void sh_friend_note(sh_t *s, int note, int sung, int on)
{
    sh_friend_t *f = &s->friend;
    uint32_t pc = sh_pc(note);
    if (!on) {
        if (sung && f->mouth)
            f->mouth--;
        return;
    }
    f->cheek = FULL;
    f->cheek_slot = (uint8_t)sh_hue(pc);
    if (sung) {                                       /* it has hopped out to this note (sh_friend_go): sing it */
        f->mouth++;
        f->crouch = 0;
        f->wantx = (SH_CX - f->x) / 40;               /* looking in, at her */
        f->wanty = (SH_CY - f->y) / 40;
        return;
    }
    int32_t x, y;                                     /* her note: look at it, and hop */
    ring_pt(pc, SH_R, &x, &y);
    look_at(f, x, y, 2 * PX + PX / 4);
    if (f->trip_len)
        return;
    int32_t lo = sh_clamp(TOP - note, 0, SH_KEYS - 1);
    int32_t h = 5 + lo * 9 / (SH_KEYS - 1);           /* px: 5 at the top key, 14 at the bottom */
    int32_t v0 = (int32_t)sh_isqrt((uint32_t)(2 * GRAV * h)) * PX;
    if (f->vy > -v0)
        f->vy = -v0;
}

void sh_friend_go(sh_t *s, int note, uint32_t ms)
{
    sh_friend_t *f = &s->friend;
    int32_t x, y;
    ring_pt(sh_pc(note), SH_R2, &x, &y);
    f->crouch = 0;
    if (x != f->tx || y != f->ty || !f->trip_len) {
        if (x == f->x && y == f->y)
            return;                                   /* (already there: the same note again) */
        trip(f, x, y, ms < 60u ? 60u : ms);
    }
}

static int32_t hop_speed(int32_t px) { return (int32_t)sh_isqrt((uint32_t)(2 * GRAV * px)) * PX; }

void sh_friend_cheer(sh_t *s)
{
    sh_friend_t *f = &s->friend;
    f->happy = 1500;
    f->happy_hops = 2;
    if (!f->trip_len && f->hop == 0 && f->vy == 0) { /* (if it is mid-air or travelling, the hops wait for the landing) */
        f->vy = -hop_speed(8);
        f->happy_hops = 1;
    }
}

void sh_friend_cheer_big(sh_t *s)
{
    sh_friend_t *f = &s->friend;
    f->happy = 2600;
    f->happy_hops = 3;
    if (!f->trip_len) {
        f->vy = -hop_speed(14);
        f->happy_hops = 2;
    }
}

/* keys & feelings: the friend acts the feeling out. On the beat: glad hops (sunny, happy), a hop on every beat
 * (playful), a nod on 2 and 4 (cool); still otherwise */
void sh_friend_beat(sh_t *s, int beat)                /* beat: 0..3 in the bar */
{
    sh_friend_t *f = &s->friend;
    int m = f->mood ? f->mood - 1 : -1;
    if (f->trip_len || f->hop < 0 || m < 0)
        return;
    if ((m == SH_MOOD_SUNNY || m == SH_MOOD_HAPPY) && beat == 0) {
        f->vy = -hop_speed(5);
        f->happy = 500;
    } else if (m == SH_MOOD_PLAYFUL) {
        f->vy = -hop_speed(beat == 0 ? 5 : 3);
    } else if (m == SH_MOOD_COOL && (beat == 1 || beat == 3)) {
        f->vy = -hop_speed(2);
    }
}

void sh_friend_yawn(sh_t *s) { s->friend.yawn = 1700; }

void sh_friend_frame(sh_t *s, uint32_t dt)
{
    sh_friend_t *f = &s->friend;
    const sh_echo_t *e = &s->echo;

    if (e->state != f->prev_echo) {                   /* the echo's turns, as the body shows them */
        int was_turn = f->prev_echo == SH_ECHO_WAIT || f->prev_echo == SH_ECHO_PLAY;
        if (e->state == SH_ECHO_WAIT)
            f->crouch = 1;                            /* the breath in */
        if (was_turn && (e->state == SH_ECHO_IDLE || e->state == SH_ECHO_LISTEN)) {
            f->crouch = 0;
            f->mouth = 0;
            trip(f, SH_CX, SH_CY, e->state == SH_ECHO_LISTEN ? 200u : 380u);   /* her turn: home, quick */
        }
        f->prev_echo = e->state;
    }

    if (f->trip_len) {                                /* a trip: eased along, arcing up by a third of its length */
        f->trip_t += dt;
        int32_t p = (int32_t)(((uint64_t)(f->trip_t > f->trip_len ? f->trip_len : f->trip_t) << 15) / f->trip_len);
        int32_t ease = (int32_t)(((int64_t)p * p >> 15) * (3 * FULL - 2 * p) >> 15) ;   /* smoothstep */
        f->x = f->fx + (int32_t)((int64_t)(f->tx - f->fx) * ease >> 15);
        f->y = f->fy + (int32_t)((int64_t)(f->ty - f->fy) * ease >> 15);
        int32_t dx = (f->tx - f->fx) >> 4, dy = (f->ty - f->fy) >> 4;
        int32_t dist = (int32_t)sh_isqrt((uint32_t)(dx * dx + dy * dy)) << 4;
        f->hop = -(int32_t)((int64_t)(dist / 3) * 4 * p / FULL * (FULL - p) / FULL);
        if (f->trip_t >= f->trip_len) {
            f->x = f->tx;                             /* (exactly there: the ease falls a hair short) */
            f->y = f->ty;
            f->trip_len = 0;
            f->hop = 0;
            f->squash = FULL * 18 / 100;              /* landing */
        }
    } else {                                          /* a hop: up, and gravity */
        f->vy += GRAV * PX * (int32_t)dt / 1000;
        f->hop += (int32_t)((int64_t)f->vy * dt / 1000);
        if (f->hop >= 0) {
            int landed = f->vy > 0;
            if (landed) {
                int32_t sq = (int32_t)((int64_t)f->vy * FULL / (int64_t)(160 * PX) / 5);   /* harder landings squash more */
                f->squash = sq > f->squash ? (sq > FULL / 4 ? FULL / 4 : sq) : f->squash;
            }
            f->hop = 0;
            f->vy = 0;
            if (f->happy && f->happy_hops) {          /* glad: another little hop */
                f->vy = -hop_speed(landed ? 6 : 8);
                f->happy_hops--;
            }
        }
    }

    f->asleep = s->calm < FULL / 3;
    f->yawn = f->yawn > dt ? f->yawn - dt : 0;
    int32_t want = f->crouch ? FULL * 14 / 100 : f->yawn ? -FULL * 10 / 100 : f->asleep ? FULL * 6 / 100 : 0;
    f->squash += (int32_t)((int64_t)(want - f->squash) * (dt > 50u ? 50 : (int32_t)dt) / 110);
    f->cheek = sh_clamp(f->cheek - (int32_t)(dt * FULL / 1600u), 0, FULL);
    f->happy = f->happy > dt ? f->happy - dt : 0;
    if (!f->happy)
        f->happy_hops = 0;

    if (f->blink_t) {                                 /* blinks: every 2.5 to 6.5 s, sometimes twice */
        f->blink_t = f->blink_t > dt ? f->blink_t - dt : 0;
    } else if (f->blink_in > dt) {
        f->blink_in -= dt;
    } else {
        f->blink_t = 140;
        f->blink_in = rnd(f) % 5u == 0u ? 260u : 2500u + rnd(f) % 4000u;
    }
    if (f->wander_in > dt) {                          /* now and then it looks somewhere else, or back at you */
        f->wander_in -= dt;
    } else {
        f->wander_in = 3000u + rnd(f) % 4000u;
        if (!f->mouth && !f->trip_len) {
            uint32_t r = rnd(f);
            f->wantx = r & 1u ? 0 : (int32_t)(r >> 8) % (2 * PX) - PX;
            f->wanty = r & 1u ? 0 : (int32_t)(r >> 20) % PX - PX / 2;
        }
    }
    if (f->mood && !f->mouth && !f->trip_len) {       /* the feeling, in where it looks */
        int m = f->mood - 1;
        uint32_t ph = (uint32_t)(s->now * 65536u / 6400u) & 0xFFFFu;
        if (m == SH_MOOD_TENDER) {
            f->wantx = 0;
            f->wanty = PX * 6 / 10;                   /* down, softly */
        } else if (m == SH_MOOD_DREAMY) {
            f->wantx = sh_sin((uint16_t)ph) * (PX * 7 / 10) / FULL;   /* a slow sway, looking up */
            f->wanty = -PX * 4 / 10;
        } else if (m == SH_MOOD_COOL) {
            f->wantx = PX * 8 / 10;                   /* off to the side */
            f->wanty = 0;
        } else if (m == SH_MOOD_MYSTERIOUS) {
            f->wantx = sh_sin((uint16_t)ph) * (PX * 8 / 10) / FULL;   /* slowly round */
            f->wanty = sh_sin((uint16_t)(ph + 16384u)) * (PX * 6 / 10) / FULL;
        }
    }
    int32_t k = dt > 60u ? 60 : (int32_t)dt;
    f->lookx += (f->wantx - f->lookx) * k / 90;
    f->looky += (f->wanty - f->looky) * k / 90;
}

void sh_friend_undraw(sh_t *s)
{
    sh_friend_t *f = &s->friend;
    for (int y = 0; y < f->uh; y++)
        for (int x = 0; x < f->uw; x++)
            s->fb.px[(f->uy + y) * SH_W + f->ux + x] = f->under[y * SH_FRIEND_BOX + x];
    f->uw = f->uh = 0;
}

static void save_under(sh_t *s, int32_t cx, int32_t cy)
{
    sh_friend_t *f = &s->friend;
    int32_t x0 = sh_clamp((cx >> 8) - SH_FRIEND_BOX / 2, 0, SH_W), y0 = sh_clamp((cy >> 8) - SH_FRIEND_BOX / 2, 0, SH_H);
    int32_t x1 = sh_clamp((cx >> 8) + SH_FRIEND_BOX / 2, 0, SH_W), y1 = sh_clamp((cy >> 8) + SH_FRIEND_BOX / 2, 0, SH_H);
    f->ux = (int16_t)x0;
    f->uy = (int16_t)y0;
    f->uw = (int16_t)(x1 - x0);
    f->uh = (int16_t)(y1 - y0);
    for (int y = 0; y < f->uh; y++)
        for (int x = 0; x < f->uw; x++)
            f->under[y * SH_FRIEND_BOX + x] = s->fb.px[(y0 + y) * SH_W + x0 + x];
}

void sh_friend_draw(sh_t *s)
{
    sh_friend_t *f = &s->friend;
    int32_t up = -f->vy > 0 ? -f->vy : f->vy;
    int32_t stretch = f->hop < 0 && !f->trip_len ? (int32_t)sh_clamp((int32_t)((int64_t)up * (FULL * 12 / 100) / (160 * PX)), 0, FULL * 12 / 100) : 0;   /* fast: up to 12 % taller */
    int32_t breathe = (sh_sin(s->breath) * (f->asleep ? 3 : 2)) / 100;   /* Q15: 2 %, 3 % asleep */
    int32_t sy = FULL - f->squash + stretch + breathe, sx = FULL + f->squash / 2 - stretch / 2 - breathe / 2;
    int32_t rx = (int32_t)((int64_t)BODY * sx >> 15), ry = (int32_t)((int64_t)BODY * sy >> 15);
    int32_t cx = f->x, cy = f->y + f->hop + (BODY - ry);   /* its feet stay where they were */

    save_under(s, cx, cy);
    if (f->mouth && f->cheek > FULL / 20)             /* singing: a ring in its note's colour */
        sh_annulus(&s->fb, cx, cy, BODY + 3 * PX, 140, f->cheek_slot, 3u + (uint32_t)(f->cheek * 8 / FULL));
    sh_ellipse(&s->fb, cx, cy, rx, ry, SH_NEUTRAL, f->asleep ? 7u : 9u, 1);
    if (f->cheek > FULL / 20) {
        uint32_t in = 10u + (uint32_t)(f->cheek * 5 / FULL);
        int32_t ox = rx * 52 / 100, oy = ry * 18 / 100;
        sh_ellipse(&s->fb, cx - ox, cy + oy, 2 * PX, 2 * PX - PX / 4, f->cheek_slot, in, 0);
        sh_ellipse(&s->fb, cx + ox, cy + oy, 2 * PX, 2 * PX - PX / 4, f->cheek_slot, in, 0);
    }
    int32_t ex = rx * 36 / 100, ey = cy - ry * 22 / 100;
    int shut = f->asleep || f->blink_t || f->yawn > 250u;
    for (int side = -1; side <= 1; side += 2) {
        int32_t x = cx + side * ex + f->lookx, y = ey + f->looky;
        if (f->happy && !f->asleep) {                 /* glad: ^ ^ */
            for (int32_t t = 0; t <= PX / 2; t += PX / 2) {
                sh_line_over(&s->fb, x - 2 * PX, y + PX + t, x, y - PX + t, SH_NEUTRAL, 1u);
                sh_line_over(&s->fb, x, y - PX + t, x + 2 * PX, y + PX + t, SH_NEUTRAL, 1u);
            }
        } else if (shut)
            sh_ellipse(&s->fb, x, y + PX / 2, 2 * PX, PX / 2, SH_NEUTRAL, 2u, 1);
        else
            sh_ellipse(&s->fb, x, y, 3 * PX / 2, 2 * PX, SH_NEUTRAL, 1u, 1);
    }
    if (f->yawn)                                      /* a yawn: a big round mouth */
        sh_ellipse(&s->fb, cx, cy + ry * 32 / 100, 5 * PX / 2, 9 * PX / 4, SH_NEUTRAL, 1u, 1);
    else if (f->mouth)
        sh_ellipse(&s->fb, cx + f->lookx / 2, cy + ry * 30 / 100 + f->looky / 2, 3 * PX / 2, 5 * PX / 4, SH_NEUTRAL, 1u, 1);
}
