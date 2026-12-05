/* SPDX-License-Identifier: MIT */
/* Games: chord keys, songs, and the shapes game (see shapes.h). Everything she presses still sounds; a game only
 * decides which notes a key sounds, what the friend plays with her, and what the hints point to. */
#include "sh_play.h"
#include "sh_echo.h"
#include "sh_fix.h"
#include "sh_pcs.h"

#define FULL 32767

/* ---- chord keys: F3..E4, each a whole chord. White keys: C's own chords. Black keys: major chords (B flat, A flat,
 * E flat are the borrowed ones songs reach for; F sharp and C sharp for completeness) ---- */

static const int8_t KEY_KIND[12] = { SH_CH_MAJ, SH_CH_MAJ, SH_CH_MIN, SH_CH_MAJ, SH_CH_MIN, SH_CH_MAJ,
                                     SH_CH_MAJ, SH_CH_MAJ, SH_CH_MAJ, SH_CH_MIN, SH_CH_MAJ, SH_CH_DIM };   /* by pc */

int sh_play_chord_key(int key, uint32_t *root, int *kind)
{
    if (key < 0 || key >= SH_CHORD_KEYS)
        return 0;
    *root = sh_pc(SH_KEY_LO + key);
    *kind = KEY_KIND[*root];
    return 1;
}

static int triad(int root_note, int kind, uint8_t *n)
{
    int third = kind == SH_CH_MAJ || kind == SH_CH_7 ? 4 : 3, fifth = kind == SH_CH_DIM ? 6 : kind == SH_CH_AUG ? 8 : 7;
    n[0] = (uint8_t)root_note;
    n[1] = (uint8_t)(root_note + third);
    n[2] = (uint8_t)(root_note + fifth);
    return 3;
}

static int chord_keys_on(const sh_t *s)
{
    const sh_play_t *p = &s->play;
    if (p->game == SH_GAME_SONG)
        return p->part == SH_PART_CHORDS;
    if (p->game == SH_GAME_ALONG)
        return 0;
    return p->chord_keys;
}

/* the key that plays a chord: a chord key when there is one, else -1 */
static int key_for_chord(uint32_t root, int kind)
{
    for (int k = 0; k < SH_CHORD_KEYS; k++) {
        uint32_t r;
        int kd;
        if (sh_play_chord_key(k, &r, &kd) && r == root && kd == kind)
            return k;
    }
    return -1;
}

/* ---- songs: public-domain tunes, in C, inside the FM-1's keys. Lengths in eighths; a chord where it changes ---- */

#define C4 60
#define D4 62
#define E4 64
#define F4 65
#define G4 67
#define A4 69
#define G3 55
#define A3 57
#define CH(r, k) (uint8_t)(((r) + 1) | ((k) << 4))
#define C_ CH(0, SH_CH_MAJ)
#define F_ CH(5, SH_CH_MAJ)
#define G_ CH(7, SH_CH_MAJ)

static const sh_sn_t TWINKLE[] = {
    { C4, 2, C_ }, { C4, 2, 0 }, { G4, 2, 0 }, { G4, 2, 0 }, { A4, 2, F_ }, { A4, 2, 0 }, { G4, 4, C_ },
    { F4, 2, F_ }, { F4, 2, 0 }, { E4, 2, C_ }, { E4, 2, 0 }, { D4, 2, G_ }, { D4, 2, 0 }, { C4, 4, C_ },
    { G4, 2, C_ }, { G4, 2, 0 }, { F4, 2, F_ }, { F4, 2, 0 }, { E4, 2, C_ }, { E4, 2, 0 }, { D4, 4, G_ },
    { G4, 2, C_ }, { G4, 2, 0 }, { F4, 2, F_ }, { F4, 2, 0 }, { E4, 2, C_ }, { E4, 2, 0 }, { D4, 4, G_ },
    { C4, 2, C_ }, { C4, 2, 0 }, { G4, 2, 0 }, { G4, 2, 0 }, { A4, 2, F_ }, { A4, 2, 0 }, { G4, 4, C_ },
    { F4, 2, F_ }, { F4, 2, 0 }, { E4, 2, C_ }, { E4, 2, 0 }, { D4, 2, G_ }, { D4, 2, 0 }, { C4, 4, C_ },
};
static const sh_sn_t MARY[] = {
    { E4, 2, C_ }, { D4, 2, 0 }, { C4, 2, 0 }, { D4, 2, 0 }, { E4, 2, 0 }, { E4, 2, 0 }, { E4, 4, 0 },
    { D4, 2, G_ }, { D4, 2, 0 }, { D4, 4, 0 }, { E4, 2, C_ }, { G4, 2, 0 }, { G4, 4, 0 },
    { E4, 2, C_ }, { D4, 2, 0 }, { C4, 2, 0 }, { D4, 2, 0 }, { E4, 2, 0 }, { E4, 2, 0 }, { E4, 2, 0 }, { E4, 2, 0 },
    { D4, 2, G_ }, { D4, 2, 0 }, { E4, 2, 0 }, { D4, 2, 0 }, { C4, 8, C_ },
};
static const sh_sn_t BUNS[] = {
    { E4, 2, C_ }, { D4, 2, 0 }, { C4, 4, 0 }, { E4, 2, 0 }, { D4, 2, 0 }, { C4, 4, 0 },
    { C4, 1, 0 }, { C4, 1, 0 }, { C4, 1, 0 }, { C4, 1, 0 }, { D4, 1, G_ }, { D4, 1, 0 }, { D4, 1, 0 }, { D4, 1, 0 },
    { E4, 2, C_ }, { D4, 2, G_ }, { C4, 4, C_ },
};
static const sh_sn_t JACQUES[] = {
    { C4, 2, C_ }, { D4, 2, 0 }, { E4, 2, 0 }, { C4, 2, 0 }, { C4, 2, 0 }, { D4, 2, 0 }, { E4, 2, 0 }, { C4, 2, 0 },
    { E4, 2, 0 }, { F4, 2, 0 }, { G4, 4, 0 }, { E4, 2, 0 }, { F4, 2, 0 }, { G4, 4, 0 },
    { G4, 1, 0 }, { A4, 1, 0 }, { G4, 1, 0 }, { F4, 1, 0 }, { E4, 2, 0 }, { C4, 2, 0 },
    { G4, 1, 0 }, { A4, 1, 0 }, { G4, 1, 0 }, { F4, 1, 0 }, { E4, 2, 0 }, { C4, 2, 0 },
    { C4, 2, 0 }, { G3, 2, G_ }, { C4, 4, C_ }, { C4, 2, 0 }, { G3, 2, G_ }, { C4, 4, C_ },
};
static const sh_sn_t MACDONALD[] = {
    { C4, 2, C_ }, { C4, 2, 0 }, { C4, 2, 0 }, { G3, 2, 0 }, { A3, 2, F_ }, { A3, 2, 0 }, { G3, 4, C_ },
    { E4, 2, C_ }, { E4, 2, 0 }, { D4, 2, G_ }, { D4, 2, 0 }, { C4, 6, C_ }, { G3, 2, 0 },
    { C4, 2, C_ }, { C4, 2, 0 }, { C4, 2, 0 }, { G3, 2, 0 }, { A3, 2, F_ }, { A3, 2, 0 }, { G3, 4, C_ },
    { E4, 2, C_ }, { E4, 2, 0 }, { D4, 2, G_ }, { D4, 2, 0 }, { C4, 8, C_ },
};
static const sh_sn_t BRIDGE[] = {
    { G4, 3, C_ }, { A4, 1, 0 }, { G4, 2, 0 }, { F4, 2, 0 }, { E4, 2, 0 }, { F4, 2, 0 }, { G4, 4, 0 },
    { D4, 2, G_ }, { E4, 2, 0 }, { F4, 4, 0 }, { E4, 2, C_ }, { F4, 2, 0 }, { G4, 4, 0 },
    { G4, 3, C_ }, { A4, 1, 0 }, { G4, 2, 0 }, { F4, 2, 0 }, { E4, 2, 0 }, { F4, 2, 0 }, { G4, 4, 0 },
    { D4, 4, G_ }, { G4, 4, 0 }, { E4, 2, C_ }, { C4, 6, 0 },
};
static const sh_sn_t JOY[] = {
    { E4, 2, C_ }, { E4, 2, 0 }, { F4, 2, 0 }, { G4, 2, 0 }, { G4, 2, G_ }, { F4, 2, 0 }, { E4, 2, 0 }, { D4, 2, 0 },
    { C4, 2, C_ }, { C4, 2, 0 }, { D4, 2, 0 }, { E4, 2, 0 }, { E4, 3, 0 }, { D4, 1, G_ }, { D4, 4, 0 },
    { E4, 2, C_ }, { E4, 2, 0 }, { F4, 2, 0 }, { G4, 2, 0 }, { G4, 2, G_ }, { F4, 2, 0 }, { E4, 2, 0 }, { D4, 2, 0 },
    { C4, 2, C_ }, { C4, 2, 0 }, { D4, 2, 0 }, { E4, 2, 0 }, { D4, 3, G_ }, { C4, 1, C_ }, { C4, 4, 0 },
};

#define SONG(t, a) { t, a, (uint16_t)(sizeof a / sizeof a[0]) }
static const struct { const char *title; const sh_sn_t *n; uint16_t count; } SONGS[] = {
    SONG("Twinkle, Twinkle", TWINKLE), SONG("Mary Had a Little Lamb", MARY), SONG("Hot Cross Buns", BUNS),
    SONG("Frère Jacques", JACQUES), SONG("Old MacDonald", MACDONALD), SONG("London Bridge", BRIDGE),
    SONG("Ode to Joy", JOY),
};
#define NSONGS (int)(sizeof SONGS / sizeof SONGS[0])

int sh_song_count(void) { return NSONGS; }
const char *sh_song_title(int i) { return i >= 0 && i < NSONGS ? SONGS[i].title : ""; }

const sh_sn_t *sh_play_song(const sh_t *s, int *n)
{
    if (s->play.game != SH_GAME_SONG && s->play.game != SH_GAME_ALONG)
        return 0;
    *n = SONGS[s->play.song].count;
    return SONGS[s->play.song].n;
}

int sh_play_mark(const sh_t *s) { return s->play.pos; }

static uint32_t eighth_ms(const sh_t *s) { return 30000u / (s->bpm ? s->bpm : 80u); }

/* the friend's chord under her tune, root in the octave below middle C */
static void acc_off(sh_t *s)
{
    sh_play_t *p = &s->play;
    for (int i = 0; i < p->acc_n; i++)
        sh_echo_sing(s, p->acc[i], 0, SH_VOICE_CHORDS);
    p->acc_n = 0;
}

static void acc_on(sh_t *s, uint8_t code)
{
    sh_play_t *p = &s->play;
    acc_off(s);
    if (p->layer >= 3 && p->game != SH_GAME_SHAPES)  /* (the broken chords play it) */
        return;
    p->acc_n = (uint8_t)triad(48 + (int)SH_SN_ROOT(code), SH_SN_KIND(code), p->acc);
    for (int i = 0; i < p->acc_n; i++)
        sh_echo_sing(s, p->acc[i], 1, SH_VOICE_CHORDS);
}

static void sing_off(sh_t *s)
{
    sh_play_t *p = &s->play;
    if (p->sing_on) {
        sh_echo_sing(s, p->sing, 0, SH_VOICE_FRIEND);
        p->sing_on = 0;
    }
}

/* ---- the band ---- */

static const uint8_t BAND_AT[SH_BAND_LAYERS + 1] = { 0, 4, 8, 16 };   /* right notes in a row for each layer */

static uint8_t chord_at(const sh_t *s, int e)         /* the song's chord at eighth e */
{
    const sh_sn_t *sn = SONGS[s->play.song].n;
    uint8_t c = 0;
    for (int i = 0, at = 0; i < SONGS[s->play.song].count && at <= e; at += sn[i].len, i++)
        if (sn[i].chord)
            c = sn[i].chord;
    return c;
}

static int melody_at(const sh_t *s, int e)            /* the tune's note sounding at eighth e */
{
    const sh_sn_t *sn = SONGS[s->play.song].n;
    int m = sn[0].note;
    for (int i = 0, at = 0; i < SONGS[s->play.song].count && at <= e; at += sn[i].len, i++)
        m = sn[i].note;
    return m;
}

/* the counter-melody: a half note per half-bar, a chord tone above her tune, as near the last one as it can be,
 * leaning against the tune's direction and keeping clear of it */
static int descant(const sh_t *s, int half)
{
    int total = sh_along_onset(s, SONGS[s->play.song].count), prev = 76;
    if (half < 0 || half * 4 >= total)
        return 0;
    for (int h = 0; h <= half; h++) {
        uint8_t c = chord_at(s, h * 4);
        uint32_t r = SH_SN_ROOT(c);
        int kind = SH_SN_KIND(c), third = kind == SH_CH_MAJ ? 4 : 3, fifth = kind == SH_CH_DIM ? 6 : 7;
        int mel = melody_at(s, h * 4), nxt = melody_at(s, h * 4 + 4), dir = nxt > mel ? 1 : nxt < mel ? -1 : 0;
        int best = prev, cost = 1 << 20;
        for (int n = 69; n <= 84; n++) {
            int d = (int)(((uint32_t)n + 12u - r) % 12u);
            if (d != 0 && d != third && d != fifth)
                continue;
            int step = n - prev, c2 = (step < 0 ? -step : step) * 2;
            c2 += dir && step && (step > 0) == (dir > 0) ? 3 : 0;       /* moving with the tune: a little worse */
            c2 += n - mel < 5 ? 10 : 0;                                  /* too close above it */
            c2 += (n - mel) % 12 == 0 ? 6 : 0;                           /* doubling it */
            c2 += step == 0 ? 5 : 0;                                     /* standing still: it should sing */
            c2 += d == third ? 0 : d == fifth ? 1 : 4;                   /* thirds sound best up there */
            if (c2 < cost)
                cost = c2, best = n;
        }
        prev = best;
    }
    return prev;
}

int sh_play_descant(const sh_t *s, int half)
{
    return half >= 0 && half < SH_ALONG_MAX / 2 ? s->play.desc_line[half] : 0;
}

static void descant_line(sh_t *s)                     /* worked out once per song */
{
    for (int h = 0; h < SH_ALONG_MAX / 2; h++)
        s->play.desc_line[h] = (uint8_t)descant(s, h);
}

static void band_quiet(sh_t *s)
{
    sh_play_t *p = &s->play;
    if (p->bass)
        sh_echo_out(s, p->bass, 0, SH_VOICE_BASS);
    if (p->desc)
        sh_echo_sing(s, p->desc, 0, SH_VOICE_COUNTER);
    if (p->arp)
        sh_echo_out(s, p->arp, 0, SH_VOICE_ARP);
    p->bass = p->desc = p->arp = 0;
}

static void band_reset(sh_t *s)
{
    sh_play_t *p = &s->play;
    band_quiet(s);
    p->layer = p->streak = 0;
    p->bpos = -SH_ALONG_COUNT_IN;
    p->brate = 0;
    p->brem = 0;
    p->drop_t = 100000u;
    p->thump_t = 100000u;
}

int sh_band(const sh_t *s, int *streak)
{
    if (streak)
        *streak = s->play.streak;
    return s->play.layer;
}

static void band_good(sh_t *s)                        /* a right note: one more in a row */
{
    sh_play_t *p = &s->play;
    if (p->streak < 250)
        p->streak++;
    if (p->layer < SH_BAND_LAYERS && p->streak >= BAND_AT[p->layer + 1]) {
        p->layer++;
        if (p->layer == 3)
            acc_off(s);                               /* (the broken chords take over from here) */
    }
}

static void band_miss(sh_t *s)                        /* a miss: one layer away (at most one a beat) */
{
    sh_play_t *p = &s->play;
    if (p->drop_t < 600u) {
        p->streak = BAND_AT[p->layer];
        return;
    }
    p->drop_t = 0;
    if (p->layer == 0) {
        p->streak = 0;
        return;
    }
    p->layer--;
    p->streak = BAND_AT[p->layer];
    if (p->layer < 1 && p->bass)
        sh_echo_out(s, p->bass, 0, SH_VOICE_BASS), p->bass = 0;
    if (p->layer < 2 && p->desc)
        sh_echo_sing(s, p->desc, 0, SH_VOICE_COUNTER), p->desc = 0;
    if (p->layer < 3) {
        if (p->arp)
            sh_echo_out(s, p->arp, 0, SH_VOICE_ARP), p->arp = 0;
        if (p->layer == 2 && p->chord_now) {
            p->acc_n = 0;
            if (!(p->game == SH_GAME_SONG && p->part == SH_PART_CHORDS))
                acc_on(s, p->chord_now);              /* the held chords come back */
        }
    }
}

static void band_fire(sh_t *s, int e)                 /* what the band plays at eighth e */
{
    sh_play_t *p = &s->play;
    uint8_t c = chord_at(s, e);
    if (!c || e < 0 || e >= sh_along_onset(s, SONGS[p->song].count))
        return;
    uint32_t r = SH_SN_ROOT(c);
    int kind = SH_SN_KIND(c), third = kind == SH_CH_MAJ ? 4 : 3, fifth = kind == SH_CH_DIM ? 6 : 7;
    if (p->layer >= 1 && !(e & 3)) {                  /* bass: the root on 1, the fifth on 3 (or a new root) */
        if (p->bass)
            sh_echo_out(s, p->bass, 0, SH_VOICE_BASS);
        int changed = (e & 7) && chord_at(s, e - 1) != c;
        p->bass = (uint8_t)(36 + (int)r + ((e & 7) && !changed ? fifth : 0));
        sh_echo_out(s, p->bass, 96, SH_VOICE_BASS);
        p->thump_t = 0;
    }
    if (p->layer >= 2 && !(e & 3)) {                  /* the counter-melody */
        int d = sh_play_descant(s, e >> 2);
        if (p->desc)
            sh_echo_sing(s, p->desc, 0, SH_VOICE_COUNTER);
        p->desc = (uint8_t)d;
        if (d)
            sh_echo_sing(s, d, 1, SH_VOICE_COUNTER);
    }
    if (p->layer >= 3) {                              /* broken chords: low, high, middle, high */
        static const uint8_t PAT[4] = { 0, 2, 1, 2 };
        int iv[3] = { 0, third + 12, fifth + 12 };
        if (p->arp)
            sh_echo_out(s, p->arp, 0, SH_VOICE_ARP);
        p->arp = (uint8_t)(48 + (int)r + iv[PAT[e & 3]]);
        sh_echo_out(s, p->arp, 80, SH_VOICE_ARP);
    }
}

static void band_to(sh_t *s, int32_t to)              /* move the band to a place, playing what's on the way */
{
    sh_play_t *p = &s->play;
    if (to <= p->bpos)
        return;
    int32_t from = p->bpos >> 8, upto = to >> 8;      /* eighths passed: (from, upto] */
    if (upto - from > 2)                              /* she rushed ahead: only what's at the new place */
        from = upto - 1;
    for (int32_t e = from + 1; e <= upto; e++)
        band_fire(s, (int)e);
    p->bpos = to;
}

/* the band's clock between her notes: on at its pace, but never past where she has to play next */
static void band_frame(sh_t *s, uint32_t dt, int32_t limit, uint32_t rate)
{
    sh_play_t *p = &s->play;
    p->drop_t = p->drop_t + dt > 100000u ? 100000u : p->drop_t + dt;
    p->thump_t = p->thump_t + dt > 100000u ? 100000u : p->thump_t + dt;
    if (!rate)
        return;
    uint32_t q = dt * 256u + p->brem;
    p->brem = q % rate;
    int32_t to = p->bpos + (int32_t)(q / rate);
    band_to(s, to < limit ? to : (limit > p->bpos ? limit : p->bpos));
}

static void song_start(sh_t *s)
{
    sh_play_t *p = &s->play;
    acc_off(s);
    sing_off(s);
    p->pos = 0;
    p->chord_now = 0;
    p->waiting = 1;
    p->next_in = 0;
    band_reset(s);
}

static void song_end(sh_t *s)
{
    sh_play_t *p = &s->play;
    p->songs_done++;
    p->end_t = 0;
    if (p->song < SH_SKY && p->sky[p->song] < 99)
        p->sky[p->song]++;                            /* one more star's worth: her sky keeps it */
    s->home_t = 0;                                    /* the ring glows, as when a progression comes home */
    sh_friend_cheer_big(s);
    p->pos = 0;
    p->waiting = 1;
    band_quiet(s);
    p->bpos = -SH_ALONG_COUNT_IN;                     /* (the layers stay: she earned them) */
}

/* ---- play along: the song scrolls to a line; she plays each note as it gets there ---- */

int sh_along_onset(const sh_t *s, int i)
{
    const sh_sn_t *sn = SONGS[s->play.song].n;
    int at = 0;
    for (int k = 0; k < i && k < SONGS[s->play.song].count; k++)
        at += sn[k].len;
    return at;
}

static void along_ready(sh_t *s)                      /* the start of the song waiting just off the line */
{
    sh_play_t *p = &s->play;
    acc_off(s);
    p->started = 0;
    p->pos = 0;
    p->pt = -SH_ALONG_COUNT_IN;
    p->chord_now = 0;
    band_quiet(s);
    p->bpos = -SH_ALONG_COUNT_IN;
    p->on_time = p->close = p->missed = 0;
    for (int i = 0; i < SH_ALONG_MAX; i++)
        p->hit[i] = 0;
}

void sh_along_score(const sh_t *s, int *on_time, int *close, int *missed)
{
    *on_time = s->play.on_time;
    *close = s->play.close;
    *missed = s->play.missed;
}

static void along_down(sh_t *s, int key)
{
    sh_play_t *p = &s->play;
    const sh_sn_t *sn = SONGS[p->song].n;
    int count = SONGS[p->song].count;
    if (!p->started) {                                /* her first key starts it: a bar of clicks, then the song */
        along_ready(s);
        p->started = 1;
        p->pt = p->flow == SH_FLOW_GO ? -SH_ALONG_COUNT_IN : -SH_ALONG_COUNT_IN / 2;
        if (p->flow == SH_FLOW_GO)
            s->click_out = 2;
        return;
    }
    if (p->pos >= count)
        return;
    uint32_t e = eighth_ms(s);
    int32_t diff = (int32_t)(((int64_t)p->pt - (int64_t)sh_along_onset(s, p->pos) * 256) * (int32_t)e / 256);   /* ms; - early */
    if (p->level != SH_LEVEL_ANY && sh_pc(SH_KEY_LO + key) != sh_pc(sn[p->pos].note)) {
        band_miss(s);                                 /* a wrong note: the band steps back */
        return;
    }
    if (p->flow == SH_FLOW_GO ? (diff < -400 || diff > 400) : diff < -(int32_t)(2u * e))
        return;                                       /* (too early to be meant for it) */
    band_good(s);
    band_to(s, sh_along_onset(s, p->pos) * 256);
    int grade = p->flow == SH_FLOW_WAIT || (diff >= -160 && diff <= 160) ? 1 : 2;
    p->hit[p->pos] = (uint8_t)grade;
    if (grade == 1)
        p->on_time++;
    else
        p->close++;
    p->bloom[p->bloom_next].note = sn[p->pos].note;
    p->bloom[p->bloom_next].age = 0;
    p->bloom_next = (uint8_t)((p->bloom_next + 1u) & 3u);
    if (p->flow == SH_FLOW_WAIT && sn[p->pos].chord && sn[p->pos].chord != p->chord_now) {
        p->chord_now = sn[p->pos].chord;
        acc_on(s, p->chord_now);
    }
    p->pos++;
}

static void along_frame(sh_t *s, uint32_t dt)
{
    sh_play_t *p = &s->play;
    const sh_sn_t *sn = SONGS[p->song].n;
    int count = SONGS[p->song].count, total = sh_along_onset(s, count);
    for (int b = 0; b < 4; b++)
        p->bloom[b].age = (uint16_t)(p->bloom[b].age + dt > 60000u ? 60000u : p->bloom[b].age + dt);
    if (!p->started)
        return;
    uint32_t e = eighth_ms(s);
    uint32_t q = dt * 256u + p->pt_rem;               /* (exact over time: the remainder carries) */
    p->pt_rem = q % e;
    int32_t next = p->pt + (int32_t)(q / e);
    if (p->flow == SH_FLOW_WAIT && p->pos < count) {  /* it waits for her at the line */
        int32_t lim = sh_along_onset(s, p->pos) * 256;
        if (next > lim)
            next = p->pt > lim ? p->pt : lim;
    }
    if ((next >> 9) != (p->pt >> 9)) {                /* a beat: the count-in clicks, and the click if it's on */
        int32_t beat = next >> 9;
        if ((next < 0 && p->flow == SH_FLOW_GO) || s->click)
            s->click_out = (beat & 3) ? 1u : 2u;
    }
    if (p->flow == SH_FLOW_GO)                        /* the friend's chords keep time, whatever she does */
        for (int i = 0; i < count; i++) {
            int32_t at = sh_along_onset(s, i) * 256;
            if (sn[i].chord && at > p->pt && at <= next) {
                if (sn[i].chord != p->chord_now || !p->acc_n) {
                    p->chord_now = sn[i].chord;
                    acc_on(s, p->chord_now);
                }
            }
        }
    p->pt = next;
    if (p->flow == SH_FLOW_GO)                        /* a note she let go by */
        while (p->pos < count && (int64_t)(p->pt - sh_along_onset(s, p->pos) * 256) * e / 256 > 400) {
            p->hit[p->pos++] = 3;
            p->missed++;
            band_miss(s);
        }
    {                                                 /* the band keeps the song's time (waiting where it waits) */
        int32_t lim = p->flow == SH_FLOW_WAIT && p->pos < count ? sh_along_onset(s, p->pos) * 256 - 1 : p->pt;
        band_to(s, p->pt < lim ? p->pt : lim);
        p->drop_t = p->drop_t + dt > 100000u ? 100000u : p->drop_t + dt;
        p->thump_t = p->thump_t + dt > 100000u ? 100000u : p->thump_t + dt;
    }
    if (p->pos >= count && p->pt >= total * 256 + 512) {   /* the end: a glow, the cheer, and ready again */
        int a = p->on_time, c = p->close, m = p->missed;
        uint8_t keep[SH_ALONG_MAX];
        for (int i = 0; i < SH_ALONG_MAX; i++)
            keep[i] = p->hit[i];
        song_end(s);
        int32_t pt = p->pt;
        along_ready(s);
        p->pt = pt;                                   /* (the page stays where it ended until she starts again) */
        for (int i = 0; i < SH_ALONG_MAX; i++)
            p->hit[i] = keep[i];
        p->on_time = (uint16_t)a;
        p->close = (uint16_t)c;
        p->missed = (uint16_t)m;
        p->pos = (uint16_t)count;
    }
}

/* ---- the shapes game: a journey of chords, each a turn (the same shape, moved) or a mirror (one note moves) ---- */

static const sh_chordref_t JOURNEY[] = {
    { 0, SH_CH_MAJ }, { 5, SH_CH_MAJ }, { 7, SH_CH_MAJ }, { 0, SH_CH_MAJ },   /* C F G C: turns, and home */
    { 9, SH_CH_MIN }, { 5, SH_CH_MAJ }, { 2, SH_CH_MIN }, { 7, SH_CH_MAJ },   /* Am F Dm G: mirrors, a turn */
    { 0, SH_CH_MAJ }, { 4, SH_CH_MIN }, { 9, SH_CH_MIN }, { 7, SH_CH_MAJ },   /* C Em Am G */
};
#define NJOURNEY (int)(sizeof JOURNEY / sizeof JOURNEY[0])

static uint16_t pc_phase(uint32_t pc) { return (uint16_t)((pc * 65536u) / 12u); }

static void ghost_set(sh_t *s, int i, int glide)
{
    sh_play_t *p = &s->play;
    uint8_t n[3], want[3];
    p->ghost = (uint8_t)(i % NJOURNEY);
    p->target = JOURNEY[p->ghost];
    triad(60 + (int)p->target.root, p->target.kind, n);
    for (int k = 0; k < 3; k++)
        want[k] = (uint8_t)(n[k] % 12u);
    if (glide) {                                      /* each point to the nearest new one: what stays, stays */
        static const uint8_t PERM[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
        int best = 0, cost = 1 << 30;
        for (int q = 0; q < 6; q++) {
            int c = 0;
            for (int k = 0; k < 3; k++) {
                int d = ((int)want[PERM[q][k]] - (int)p->gpc[k] + 12) % 12;
                c += d > 6 ? 12 - d : d;
            }
            if (c < cost)
                cost = c, best = q;
        }
        uint8_t w[3] = { want[PERM[best][0]], want[PERM[best][1]], want[PERM[best][2]] };
        for (int k = 0; k < 3; k++)
            p->gpc[k] = w[k];
    } else {
        for (int k = 0; k < 3; k++) {
            p->gpc[k] = want[k];
            p->gang[k] = pc_phase(want[k]);
        }
    }
}

/* ---- keys & feelings ---- */

/* each feeling: its notes and its chords (as masks of semitones above home), and the four chords its band plays (as
 * degrees of its chord scale, one a bar). The modes are the major scale started from another of its notes */
static const struct { uint16_t notes, chords; uint8_t prog[4]; const char *name, *scale; } MOOD[SH_MOODS] = {
    { 0x295, 0xAB5, { 0, 5, 3, 4 }, "sunny", "major pentatonic" },   /* I vi IV V */
    { 0xAB5, 0xAB5, { 0, 3, 4, 0 }, "happy", "major" },              /* I IV V I */
    { 0x5AD, 0x5AD, { 0, 5, 2, 6 }, "tender", "minor" },             /* i VI III VII */
    { 0xAD5, 0xAD5, { 0, 1, 0, 1 }, "dreamy", "Lydian" },            /* I II: the raised fourth */
    { 0x6B5, 0x6B5, { 0, 6, 3, 0 }, "playful", "Mixolydian" },       /* I bVII IV I: the lowered seventh */
    { 0x6AD, 0x6AD, { 0, 3, 0, 3 }, "cool", "Dorian" },              /* i IV: the raised sixth */
    { 0x5AB, 0x5AB, { 0, 1, 0, 1 }, "mysterious", "Phrygian" },      /* i bII: the lowered second */
};

const char *sh_mood_name(int m) { return m >= 0 && m < SH_MOODS ? MOOD[m].name : ""; }
const char *sh_mood_scale(int m) { return m >= 0 && m < SH_MOODS ? MOOD[m].scale : ""; }

static int has(uint16_t rel, uint32_t home, uint32_t pc) { return (rel >> ((pc + 12u - home) % 12u)) & 1u; }

static int snap(uint16_t rel, uint32_t home, int note)   /* the nearest note in the key (a tie goes up) */
{
    static const int8_t TRY[5] = { 0, 1, -1, 2, -2 };
    for (int i = 0; i < 5; i++)
        if (has(rel, home, sh_pc(note + TRY[i])))
            return note + TRY[i];
    return note;
}

static void deg_triad(uint16_t rel, int deg, uint32_t home, uint32_t *root, int *kind)   /* the chord on a degree */
{
    uint8_t d[12];
    int n = 0;
    for (int i = 0; i < 12; i++)
        if (rel & (1u << i))
            d[n++] = (uint8_t)i;
    int a = d[deg % n], b = d[(deg + 2) % n] + ((deg % n) + 2 >= n ? 12 : 0), c = d[(deg + 4) % n] + ((deg % n) + 4 >= n ? 12 : 0);
    int third = b - a, fifth = c - a;
    *root = (home + (uint32_t)a) % 12u;
    *kind = third == 4 ? (fifth == 8 ? SH_CH_AUG : SH_CH_MAJ) : (fifth == 6 ? SH_CH_DIM : SH_CH_MIN);
}

static uint16_t key_notes(const sh_t *s)              /* the notes her keys keep to, relative to home */
{
    return s->play.game == SH_GAME_NIGHT ? (uint16_t)0x295 : MOOD[s->play.mood].notes;
}

static uint32_t key_home(const sh_t *s) { return s->play.game == SH_GAME_NIGHT ? 0u : s->play.home; }

static void jam_fire(sh_t *s, int e)                  /* what the feeling's band plays at eighth e */
{
    sh_play_t *p = &s->play;
    uint32_t root;
    int kind, third, fifth;
    deg_triad(MOOD[p->mood].chords, MOOD[p->mood].prog[(e >> 3) & 3], p->home, &root, &kind);
    third = kind == SH_CH_MAJ ? 4 : 3;
    fifth = kind == SH_CH_DIM ? 6 : 7;
    if (!(e & 7)) {                                   /* a new bar: its chord, held by the friend */
        p->chord_now = (uint8_t)((root + 1u) | ((uint32_t)kind << 4));
        acc_on(s, p->chord_now);
    }
    if (!(e & 1))
        sh_friend_beat(s, (e >> 1) & 3);
    if (!(e & 3)) {                                   /* the bass: root, then fifth */
        if (p->bass)
            sh_echo_out(s, p->bass, 0, SH_VOICE_BASS);
        p->bass = (uint8_t)(36 + (int)root + ((e & 7) ? fifth : 0));
        sh_echo_out(s, p->bass, 80, SH_VOICE_BASS);
        p->thump_t = 0;
    }
    if (p->jam_idle < 5000u) {                        /* while she plays: broken chords too */
        static const uint8_t PAT[4] = { 0, 2, 1, 2 };
        int iv[3] = { 0, third + 12, fifth + 12 };
        if (p->arp)
            sh_echo_out(s, p->arp, 0, SH_VOICE_ARP);
        p->arp = (uint8_t)(48 + (int)root + iv[PAT[e & 3]]);
        sh_echo_out(s, p->arp, 64, SH_VOICE_ARP);
    } else if (p->arp) {
        sh_echo_out(s, p->arp, 0, SH_VOICE_ARP);
        p->arp = 0;
    }
}

static void jam_stop(sh_t *s)
{
    sh_play_t *p = &s->play;
    band_quiet(s);
    acc_off(s);
    p->jam_on = 0;
}

static void keys_frame(sh_t *s, uint32_t dt)
{
    sh_play_t *p = &s->play;
    for (uint32_t pc = 0; pc < 12u; pc++) {           /* the key's notes ease in and out: a change shows which move */
        int32_t want = has(key_notes(s), key_home(s), pc) ? FULL : 0;
        int32_t step = (int32_t)(dt * FULL / 450u);
        p->scale_lv[pc] += want > p->scale_lv[pc] ? (want - p->scale_lv[pc] < step ? want - p->scale_lv[pc] : step)
                                                  : -(p->scale_lv[pc] - want < step ? p->scale_lv[pc] - want : step);
    }
    if (p->game != SH_GAME_KEYS)
        return;
    p->jam_idle = p->jam_idle + dt > 100000u ? 100000u : p->jam_idle + dt;
    p->thump_t = p->thump_t + dt > 100000u ? 100000u : p->thump_t + dt;
    if (!p->jam_on)
        return;
    if (p->jam_idle > 16000u) {                       /* she's gone quiet: the band stops too */
        jam_stop(s);
        return;
    }
    uint32_t e = eighth_ms(s), q = dt * 256u + p->jrem;
    p->jrem = q % e;
    int32_t next = p->jpos + (int32_t)(q / e);
    for (int32_t k = (p->jpos >> 8) + 1; k <= (next >> 8); k++)
        jam_fire(s, (int)k);
    p->jpos = next;
}

void sh_set_home(sh_t *s, int pc)
{
    s->play.home = (uint8_t)(((pc % 12) + 12) % 12);
    if (s->play.jam_on)
        s->play.jpos = -1;                            /* (the band starts the new key from its home chord) */
}

void sh_set_mood(sh_t *s, int mood)
{
    s->play.mood = (uint8_t)(mood >= 0 && mood < SH_MOODS ? mood : SH_MOOD_HAPPY);
    if (s->play.game == SH_GAME_KEYS)
        s->friend.mood = (uint8_t)(s->play.mood + 1);
    if (s->play.jam_on)
        s->play.jpos = -1;
}

/* ---- goodnight: Brahms' Wiegenlied (Op. 49 No. 4, 1868), in C, 3/4 ----
 * From the Mutopia Project's public-domain engraving (E flat), moved down a minor third. A 0 is a rest */
#define B4 71
#define C5 72
#define G7_ CH(7, SH_CH_7)
static const sh_sn_t LULLABY[] = {
    { E4, 1, C_ }, { E4, 1, 0 },
    { G4, 3, 0 }, { E4, 1, 0 }, { E4, 2, 0 }, { G4, 2, 0 }, { 0, 2, 0 }, { E4, 1, 0 }, { G4, 1, 0 },
    { C5, 2, G7_ }, { B4, 3, 0 }, { A4, 1, 0 }, { A4, 2, 0 }, { G4, 2, 0 }, { D4, 1, 0 }, { E4, 1, 0 },
    { F4, 2, 0 }, { D4, 2, 0 }, { D4, 1, 0 }, { E4, 1, 0 }, { F4, 2, 0 }, { 0, 2, 0 }, { D4, 1, 0 }, { F4, 1, 0 },
    { B4, 1, 0 }, { A4, 1, 0 }, { G4, 2, 0 }, { B4, 2, 0 }, { C5, 2, C_ }, { 0, 2, 0 }, { C4, 1, 0 }, { C4, 1, 0 },
    { C5, 4, F_ }, { A4, 1, 0 }, { F4, 1, 0 }, { G4, 4, C_ }, { E4, 1, 0 }, { C4, 1, 0 },
    { F4, 2, G7_ }, { G4, 2, 0 }, { A4, 2, 0 }, { G4, 4, C_ }, { C4, 1, 0 }, { C4, 1, 0 },
    { C5, 4, F_ }, { A4, 1, 0 }, { F4, 1, 0 }, { G4, 4, C_ }, { E4, 1, 0 }, { C4, 1, 0 },
    { F4, 2, G7_ }, { E4, 2, 0 }, { D4, 2, 0 }, { C4, 4, C_ }, { 0, 2, 0 },
};
#define NLULL (int)(sizeof LULLABY / sizeof LULLABY[0])
#define NIGHT_PASSES 4
static const uint8_t NIGHT_BPM[NIGHT_PASSES] = { 66, 60, 54, 48 };
static const uint16_t NIGHT_LOUD[NIGHT_PASSES] = { 230, 190, 155, 120 };

static int lull_at(int i)                             /* where note i starts, in eighths */
{
    int at = 0;
    for (int k = 0; k < i; k++)
        at += LULLABY[k].len;
    return at;
}

static void night_frame(sh_t *s, uint32_t dt)
{
    sh_play_t *p = &s->play;
    int total = lull_at(NLULL);
    if (p->night_done)
        return;
    uint32_t e = 30000u / NIGHT_BPM[p->night_pass], q = dt * 256u + p->nrem;
    p->nrem = q % e;
    int32_t next = p->npos + (int32_t)(q / e);
    for (int i = 0; i < NLULL; i++) {                 /* notes whose time has come */
        int32_t at = lull_at(i) * 256;
        if (at <= p->npos || at > next)
            continue;
        sing_off(s);
        if (LULLABY[i].chord) {
            p->chord_now = LULLABY[i].chord;
            acc_on(s, p->chord_now);
        }
        if (LULLABY[i].note) {
            p->sing = LULLABY[i].note;
            p->sing_on = 1;
            sh_echo_sing(s, p->sing, 1, SH_VOICE_FRIEND);
        }
    }
    p->npos = next;
    if (p->npos >= total * 256) {                     /* round again: slower, softer, and the friend yawns */
        sing_off(s);
        p->npos = -2 * 256;
        p->night_pass++;
        if (p->night_pass >= NIGHT_PASSES) {
            acc_off(s);
            p->night_done = 1;
            p->loud = 0;
            return;
        }
        p->loud = NIGHT_LOUD[p->night_pass];
        if (p->night_pass <= 2)
            sh_friend_yawn(s);
    }
}

int sh_backlight(const sh_t *s)
{
    const sh_play_t *p = &s->play;
    if (p->game != SH_GAME_NIGHT)
        return 255;
    int total = lull_at(NLULL) * 256, prog = p->night_done ? 256 : (p->night_pass * 256 + (p->npos > 0 ? p->npos / (total / 256) : 0)) / NIGHT_PASSES;
    return 255 - 150 * prog / 256;                    /* down to 105: the screen itself dims */
}

static int32_t night_calm(const sh_t *s)              /* how awake the ring may look, as the lullaby goes on */
{
    const sh_play_t *p = &s->play;
    int total = lull_at(NLULL) * 256, prog = p->night_done ? 256 : (p->night_pass * 256 + (p->npos > 0 ? p->npos / (total / 256) : 0)) / NIGHT_PASSES;
    return FULL - (int32_t)((int64_t)(FULL - FULL / 7) * prog / 256);
}

/* ---- songs as shapes: each song's tune, as a path between the points it visits; her sky keeps the ones she's
 * finished ---- */

int sh_play_song_path(int song, uint8_t *pcs, int max)   /* the tune's notes, one pitch class after another */
{
    int n = 0;
    if (song < 0 || song >= NSONGS)
        return 0;
    for (int i = 0; i < SONGS[song].count && n < max; i++) {
        uint8_t pc = (uint8_t)sh_pc(SONGS[song].n[i].note);
        if (!n || pcs[n - 1] != pc)
            pcs[n++] = pc;
    }
    return n;
}

int sh_sky(const sh_t *s, int song) { return song >= 0 && song < SH_SKY ? s->play.sky[song] : 0; }
void sh_sky_set(sh_t *s, int song, int n)
{
    if (song >= 0 && song < SH_SKY)
        s->play.sky[song] = (uint8_t)(n < 0 ? 0 : n > 99 ? 99 : n);
}

int sh_play_home_kind(const sh_t *s)
{
    uint32_t r;
    int k;
    deg_triad(MOOD[s->play.mood].chords, 0, s->play.home, &r, &k);
    return k;
}

int32_t sh_play_night_calm(const sh_t *s) { return s->play.game == SH_GAME_NIGHT ? night_calm(s) : FULL; }

/* ---- settings ---- */

static void reset(sh_t *s)
{
    sh_play_t *p = &s->play;
    band_reset(s);
    descant_line(s);
    acc_off(s);
    sing_off(s);
    p->gone = 0;
    p->won_t = 100000u;
    p->end_t = 100000u;
    if (p->game == SH_GAME_SONG)
        song_start(s);
    if (p->game == SH_GAME_SHAPES)
        ghost_set(s, 0, 0);
    if (p->game == SH_GAME_ALONG)
        along_ready(s);
    p->jam_on = 0;
    p->night_pass = 0;
    p->night_done = 0;
    p->npos = -2 * 256;
    p->nrem = 0;
    p->loud = p->game == SH_GAME_NIGHT ? NIGHT_LOUD[0] : 0;
    s->friend.mood = (uint8_t)(p->game == SH_GAME_KEYS ? p->mood + 1 : 0);
}

void sh_set_game(sh_t *s, int game)
{
    s->play.game = (uint8_t)(game >= SH_GAME_FREE && game <= SH_GAME_NIGHT ? game : SH_GAME_FREE);
    if (s->play.game != SH_GAME_FREE && s->echo.on) { /* the echo friend steps back while a game is on */
        sh_echo_set(s, 0);
        sh_echo_set(s, 1);
    }
    s->friend.uw = s->friend.uh = 0;                  /* (the view may change: nothing to put back) */
    reset(s);
}
void sh_set_level(sh_t *s, int level) { s->play.level = level == SH_LEVEL_FOLLOW ? (uint8_t)SH_LEVEL_FOLLOW : (uint8_t)SH_LEVEL_ANY; }
void sh_set_part(sh_t *s, int part)
{
    s->play.part = part == SH_PART_CHORDS ? (uint8_t)SH_PART_CHORDS : (uint8_t)SH_PART_TUNE;
    reset(s);
}
void sh_set_song(sh_t *s, int song)
{
    s->play.song = (uint8_t)(song >= 0 && song < NSONGS ? song : 0);
    reset(s);
}
void sh_set_chord_keys(sh_t *s, int on) { s->play.chord_keys = on ? 1u : 0u; }
void sh_set_flow(sh_t *s, int flow)
{
    s->play.flow = flow == SH_FLOW_GO ? (uint8_t)SH_FLOW_GO : (uint8_t)SH_FLOW_WAIT;
    if (s->play.game == SH_GAME_ALONG)
        along_ready(s);
}

int sh_play_echo_ok(const sh_t *s) { return s->play.game == SH_GAME_FREE && !chord_keys_on(s); }

/* ---- her keys ---- */

int sh_play_notes(sh_t *s, int key, uint8_t notes[3])
{
    const sh_play_t *p = &s->play;
    int note = SH_KEY_LO + key;
    if (p->game == SH_GAME_SONG && p->level == SH_LEVEL_ANY) {
        const sh_sn_t *sn = SONGS[p->song].n;
        if (p->part == SH_PART_TUNE) {                /* any key: the tune's next note */
            notes[0] = sn[p->pos].note;
            return 1;
        }
        if (p->waiting && sn[p->pos].chord)           /* any key: the chord the song needs now */
            return triad(48 + (int)SH_SN_ROOT(sn[p->pos].chord), SH_SN_KIND(sn[p->pos].chord), notes);
    }
    if (p->game == SH_GAME_ALONG && p->level == SH_LEVEL_ANY && p->started && p->pos < SONGS[p->song].count) {
        notes[0] = SONGS[p->song].n[p->pos].note;     /* any key: the song's next note */
        return 1;
    }
    if (p->game == SH_GAME_SHAPES && p->level == SH_LEVEL_ANY && !p->gone)   /* any key: the ghost's chord */
        return triad(60 + (int)p->target.root, p->target.kind, notes);
    uint32_t root;
    int kind;
    if (p->game == SH_GAME_KEYS || p->game == SH_GAME_NIGHT) {   /* the key's notes only: nothing is wrong */
        int n2 = snap(key_notes(s), key_home(s), note);
        if (p->game == SH_GAME_KEYS && p->chord_keys && key < SH_CHORD_KEYS) {   /* the key's own chords */
            uint16_t cs = MOOD[p->mood].chords;
            int deg = 0;
            for (int i = 0, k = 0; i < 12; i++)
                if (cs & (1u << i)) {
                    if ((p->home + (uint32_t)i) % 12u == sh_pc(n2))
                        deg = k;
                    k++;
                }
            deg_triad(cs, deg, p->home, &root, &kind);
            return triad(n2 - (int)((sh_pc(n2) + 12u - root) % 12u), kind, notes);
        }
        notes[0] = (uint8_t)n2;
        return 1;
    }
    if (chord_keys_on(s) && sh_play_chord_key(key, &root, &kind))
        return triad(note, kind, notes);
    notes[0] = (uint8_t)note;
    return 1;
}

void sh_play_down(sh_t *s, int key)
{
    sh_play_t *p = &s->play;
    if (p->game == SH_GAME_KEYS) {                    /* she plays: the band comes in (or stays) */
        p->jam_idle = 0;
        if (!p->jam_on) {
            p->jam_on = 1;
            p->jpos = -1;
            p->jrem = 0;
        }
    }
    if (p->game == SH_GAME_ALONG)
        along_down(s, key);
    if (p->game != SH_GAME_SONG)
        return;
    const sh_sn_t *sn = SONGS[p->song].n;
    int count = SONGS[p->song].count;
    if (p->part == SH_PART_TUNE) {
        int ok = p->level == SH_LEVEL_ANY || sh_pc(SH_KEY_LO + key) == sh_pc(sn[p->pos].note);
        if (!ok) {
            band_miss(s);                             /* a wrong note: the band steps back */
            return;
        }
        if (p->pos > 0 && p->t < 4000u) {             /* her pace: the band follows it */
            uint32_t est = p->t / sn[p->pos - 1].len;
            est = est < 120u ? 120u : est > 1000u ? 1000u : est;
            p->brate = p->brate ? (p->brate * 3u + est) / 4u : est;
        } else if (!p->brate) {
            p->brate = eighth_ms(s);
        }
        band_good(s);
        if (sn[p->pos].chord && sn[p->pos].chord != p->chord_now) {
            p->chord_now = sn[p->pos].chord;
            acc_on(s, p->chord_now);
        } else if (!p->acc_n && p->chord_now) {       /* back after a pause: the chord again */
            acc_on(s, p->chord_now);
        }
        p->t = 0;
        band_to(s, sh_along_onset(s, p->pos) * 256);
        if (++p->pos >= count) {
            song_end(s);
            p->chord_now = 0;
        }
        return;
    }
    /* her chords: the friend waits for the one the song needs, then sings on to the next change */
    if (!p->waiting)
        return;
    uint32_t root;
    int kind, need = sn[p->pos].chord;
    int ok = p->level == SH_LEVEL_ANY ||
             (sh_play_chord_key(key, &root, &kind) && root == SH_SN_ROOT(need) && kind == SH_SN_KIND(need));
    if (!ok) {
        if (key < SH_CHORD_KEYS)
            band_miss(s);                             /* the wrong chord: the band steps back */
        return;
    }
    band_good(s);
    band_to(s, sh_along_onset(s, p->pos) * 256);
    p->waiting = 0;
    p->next_in = 0;                                   /* (sung in the frame, from this note: it carries her chord) */
    p->seg_first = 1;
}

void sh_play_chord(sh_t *s, int root, int kind)
{
    sh_play_t *p = &s->play;
    if (p->game != SH_GAME_SHAPES || p->gone || (uint32_t)root != p->target.root || kind != p->target.kind)
        return;
    p->gone = 1;                                      /* she made it: it fills, the friend sings it, then the next */
    p->won_t = 0;
    p->wins++;
    uint8_t n[3];
    triad(48 + (int)p->target.root, p->target.kind, n);
    p->acc_n = 3;
    for (int k = 0; k < 3; k++) {
        p->acc[k] = n[k];
        sh_echo_sing(s, n[k], 1, SH_VOICE_CHORDS);
    }
}

void sh_play_frame(sh_t *s, uint32_t dt)
{
    sh_play_t *p = &s->play;
    keys_frame(s, dt);
    {                                                 /* her sky shows when the ring sleeps (and at goodnight) */
        int show = (p->game == SH_GAME_FREE || p->game == SH_GAME_NIGHT) && s->view == SH_VIEW_RING &&
                   (s->calm < FULL / 2 || p->game == SH_GAME_NIGHT);
        int32_t want = show ? FULL : 0, step = (int32_t)(dt * FULL / 2000u);
        p->sky_lv += want > p->sky_lv ? (want - p->sky_lv < step ? want - p->sky_lv : step)
                                      : -(p->sky_lv - want < step ? p->sky_lv - want : step);
    }
    p->t = p->t + dt > 100000u ? 100000u : p->t + dt;
    p->end_t = p->end_t + dt > 100000u ? 100000u : p->end_t + dt;
    p->won_t = p->won_t + dt > 100000u ? 100000u : p->won_t + dt;
    if (p->game == SH_GAME_SONG && p->part == SH_PART_TUNE) {
        int count = SONGS[p->song].count;
        if (p->acc_n && p->t > 3000u)                 /* she stopped: the friend lets the chord go */
            acc_off(s);
        if (p->t > 3000u)
            band_quiet(s);
        band_frame(s, dt, p->pos < count && p->pos > 0 && p->t <= 3000u ? sh_along_onset(s, p->pos) * 256 - 1 : p->bpos,
                   p->brate);
    } else if (p->game == SH_GAME_SONG) {             /* the friend sings her chords' tune, at the tempo */
        const sh_sn_t *sn = SONGS[p->song].n;
        int count = SONGS[p->song].count;
        band_frame(s, dt, p->waiting && p->pos < count ? sh_along_onset(s, p->pos) * 256 - 1 : 1 << 30,
                   p->waiting ? 0u : eighth_ms(s));
        if (!p->waiting) {
            p->next_in = p->next_in > dt ? p->next_in - dt : 0u;
            while (!p->waiting && p->next_in == 0u) {
                sing_off(s);
                if (p->pos >= count) {
                    song_end(s);
                    break;
                }
                if (sn[p->pos].chord && !p->seg_first) {
                    p->waiting = 1;                   /* the next chord: the friend waits for her */
                    break;
                }
                p->seg_first = 0;
                p->sing = sn[p->pos].note;
                p->sing_on = 1;
                sh_echo_sing(s, p->sing, 1, SH_VOICE_FRIEND);
                p->next_in = sn[p->pos].len * eighth_ms(s);
                p->pos++;
            }
        }
    } else if (p->game == SH_GAME_ALONG) {
        along_frame(s, dt);
    } else if (p->game == SH_GAME_NIGHT) {
        night_frame(s, dt);
    } else if (p->game == SH_GAME_SHAPES) {
        for (int k = 0; k < 3; k++) {                 /* the ghost's points glide to where they belong */
            int32_t diff = (int16_t)(uint16_t)(pc_phase(p->gpc[k]) - p->gang[k]);
            int32_t step = diff * (int32_t)(dt > 60u ? 60u : dt) / 220, floor = (int32_t)dt * 8;
            if (step > -floor && step < floor)
                step = diff > floor ? floor : diff < -floor ? -floor : diff;
            p->gang[k] = (uint16_t)(p->gang[k] + step);
        }
        if (p->gone && p->won_t >= 900u && p->acc_n)
            acc_off(s);
        if (p->gone && p->won_t >= 1700u) {
            p->gone = 0;
            ghost_set(s, p->ghost + 1, 1);
        }
    }
}

/* ---- hints ---- */

uint32_t sh_play_pulse(const sh_t *s)
{
    uint32_t ph = s->now % 1400u;
    uint32_t tri = ph < 700u ? ph * 256u / 700u : (1400u - ph) * 256u / 700u;
    return tri * tri / 256u;
}

/* the guide: is this key the one to play now? 0 no; else how bright (0..63). It is the brightest light on the keys:
 * at least 44, breathing up to full, whatever the level (with any key it still shows where the note lives) */
uint8_t sh_play_guide(const sh_t *s, int key)
{
    const sh_play_t *p = &s->play;
    uint32_t hint = 44u + 19u * sh_play_pulse(s) / 256u;
    if (p->game == SH_GAME_SONG) {
        const sh_sn_t *sn = SONGS[p->song].n;
        if (p->part == SH_PART_TUNE && p->end_t > 1500u && sn[p->pos].note == SH_KEY_LO + key)
            return (uint8_t)hint;
        if (p->part == SH_PART_CHORDS && p->waiting && p->end_t > 1500u && sn[p->pos].chord &&
            key_for_chord(SH_SN_ROOT(sn[p->pos].chord), SH_SN_KIND(sn[p->pos].chord)) == key)
            return (uint8_t)hint;
    } else if (p->game == SH_GAME_ALONG && p->pos < SONGS[p->song].count && SONGS[p->song].n[p->pos].note == SH_KEY_LO + key) {
        if (!p->started || p->flow == SH_FLOW_WAIT)   /* waiting at the line: it breathes */
            return (uint8_t)hint;
        /* coming: lit as soon as it's next, brighter as it nears the line, like a falling note */
        int32_t lead = (int32_t)((int64_t)(sh_along_onset(s, p->pos) * 256 - p->pt) * (int32_t)eighth_ms(s) / 256);
        return (uint8_t)(lead > 1500 ? 30 : lead < 0 ? 63 : 30 + 33 * (1500 - lead) / 1500);
    } else if (p->game == SH_GAME_SHAPES && !p->gone) {
        if (chord_keys_on(s))
            return key_for_chord(p->target.root, p->target.kind) == key ? (uint8_t)hint : 0u;
        uint8_t n[3];                                 /* the three keys of the chord, from middle C up */
        triad(60 + (int)p->target.root, p->target.kind, n);
        for (int k = 0; k < 3; k++)
            if (n[k] == SH_KEY_LO + key)
                return (uint8_t)hint;
    }
    return 0;
}

int sh_play_guiding(const sh_t *s)                    /* is there a key to show her right now? */
{
    for (int k = 0; k < SH_KEYS; k++)
        if (sh_play_guide(s, k))
            return 1;
    return 0;
}

uint8_t sh_play_led(const sh_t *s, int key)
{
    uint8_t g = sh_play_guide(s, key);
    if (g)
        return g;
    if (s->play.game == SH_GAME_KEYS || s->play.game == SH_GAME_NIGHT) {   /* the key's notes, home a little brighter */
        uint32_t pc = sh_pc(SH_KEY_LO + key);
        if (!has(key_notes(s), key_home(s), pc))
            return 0;
        return s->play.game == SH_GAME_NIGHT ? 3u : pc == key_home(s) ? 16u : 6u;
    }
    return chord_keys_on(s) && key < SH_CHORD_KEYS ? 4u : 0u;   /* the chord keys, faintly, so she sees where */
}
