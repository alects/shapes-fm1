/* SPDX-License-Identifier: MIT */
#include "shapes.h"
#include "sh_echo.h"
#include "sh_fix.h"
#include "sh_pcs.h"
#include "sh_font.h"
#include "sh_staff.h"
#include "sh_play.h"

#define FULL 32767
#define SHOW 600                                      /* a pitch class takes part in the shape above this level */

static uint16_t pc_ang(uint32_t pc) { return (uint16_t)((pc * 65536u) / 12u); }

static void ring_pt(uint16_t a, int32_t r, int32_t *x, int32_t *y)
{
    *x = SH_CX + ((r * sh_sin(a)) >> 15);             /* C at the top, clockwise */
    *y = SH_CY - ((r * sh_cos(a)) >> 15);
}

void sh_init(sh_t *s)
{
    uint8_t *p = (uint8_t *)s;
    for (unsigned i = 0; i < sizeof *s; i++)
        p[i] = 0;
    for (uint32_t pc = 0; pc < 12u; pc++) {
        s->ang[pc] = pc_ang(pc);
        s->note[pc] = (uint8_t)(60u + pc);
    }
    s->calm = FULL;
    s->chord_kind = -1;
    s->chord_t = 100000u;
    s->home_t = 100000u;
    s->bpm = 80;
    sh_echo_init(s);
    sh_friend_init(s);
    for (int y = 0; y < SH_H; y++)
        s->fb.rowsum[y] = 1u;                         /* the first frame pushes everything */
}

void sh_ripple_at(sh_t *s, int32_t radius, uint32_t pc, int note, uint32_t inten, int small)
{
    sh_ripple_t *r = &s->rip[s->rip_next++ % 12u];
    int32_t lo = sh_clamp(SH_KEY_LO + SH_KEYS - 1 - note, 0, 40);   /* how far below the top key: lower is wider, slower */
    ring_pt(pc_ang(pc), radius, &r->x, &r->y);
    r->r0 = (small ? 3 : 5) * 256;
    r->r1 = (small ? 10 + lo / 2 : 18 + lo * 9 / 10) * 256;
    r->life = (1900u + (uint32_t)lo * 38u) * (small ? 3u : 4u) / 4u;   /* hers: 1.9 s at the top key, 2.9 s at the bottom */
    r->age = 0;
    r->slot = (uint8_t)sh_hue(pc);
    r->inten = (uint8_t)inten;
    r->on = 1;
}

/* ---- chords and progressions ---- */

static int same(sh_chordref_t a, sh_chordref_t b) { return a.root == b.root && a.kind == b.kind; }

static const struct { uint8_t name, n; int8_t deg[5]; } PATTERN[] = {   /* degrees from home; -1 - d: a minor chord */
    { SH_PROG_POP, 5, { 0, 7, -1 - 9, 5, 0 } },                         /* I V vi IV, and home */
    { SH_PROG_DOOWOP, 5, { 0, -1 - 9, 5, 7, 0 } },                      /* I vi IV V, and home */
    { SH_PROG_I_IV_V_I, 4, { 0, 5, 7, 0 } },
    { SH_PROG_II_V_I, 3, { -1 - 2, 7, 0 } },
    { SH_PROG_PERFECT, 2, { 7, 0 } },
    { SH_PROG_PLAGAL, 2, { 5, 0 } },
};

static uint8_t name_way_home(const sh_t *s)
{
    for (unsigned p = 0; p < sizeof PATTERN / sizeof PATTERN[0]; p++) {
        int n = PATTERN[p].n, ok = s->prog_n >= n;
        for (int i = 0; ok && i < n; i++) {
            sh_chordref_t c = s->prog[s->prog_n - n + i];
            int want = PATTERN[p].deg[i], minor = want < 0, deg = minor ? -1 - want : want;
            ok = (int)((c.root + 12u - s->home_root) % 12u) == deg && sh_chord_minorish(c.kind) == minor &&
                 c.kind != SH_CH_DIM && c.kind != SH_CH_AUG;
        }
        if (ok)
            return PATTERN[p].name;
    }
    return SH_PROG_HOME;
}

static void progress(sh_t *s, sh_chordref_t c, int grew)
{
    if (s->prog_n && same(s->prog[s->prog_n - 1], c))
        return;
    if (grew && s->prog_n) {                          /* G, then G7: the same chord, grown a note */
        s->prog[s->prog_n - 1] = c;
        if (s->prog_n == 1)
            s->home_kind = (int8_t)c.kind;
        return;
    }
    if (s->prog_closed) {                             /* it came home last time: carry on from home */
        s->prog[0] = s->prog[s->prog_n - 1];
        s->prog_n = 1;
        s->prog_closed = 0;
    }
    if (s->prog_n == 0) {
        s->home_root = c.root;
        s->home_kind = (int8_t)c.kind;
    }
    if (s->prog_n == SH_PROG_MAX) {                   /* full: keep the first, drop the second */
        for (int i = 2; i < SH_PROG_MAX; i++)
            s->prog[i - 1] = s->prog[i];
        s->prog_n--;
    }
    s->prog[s->prog_n++] = c;
    if (s->prog_n < 2)
        return;
    sh_chordref_t was = s->prog[s->prog_n - 2];
    int back_home = s->prog_n >= 3 && c.root == s->home_root && (int)c.kind == s->home_kind;
    /* a V resolving down a fifth is home too, when it can't be heard another way: a dominant seventh (G7 C), or a V
     * after a ii or a IV (Dm G C, F G C). A plain C to F could be I to IV as well as V to I: not on its own */
    int falls = (was.root + 12u - c.root) % 12u == 7u &&
                (c.kind == SH_CH_MAJ || c.kind == SH_CH_MIN || c.kind == SH_CH_MAJ7 || c.kind == SH_CH_M7);
    int before = 0;
    if (s->prog_n >= 3) {
        sh_chordref_t pre = s->prog[s->prog_n - 3];
        uint32_t d = (pre.root + 12u - c.root) % 12u;
        before = (d == 2u && sh_chord_minorish(pre.kind)) || (d == 5u && !sh_chord_minorish(pre.kind));
    }
    int cadence = falls && (was.kind == SH_CH_7 || (was.kind == SH_CH_MAJ && before));
    if (!back_home && !cadence)
        return;
    if (!back_home) {                                 /* a V resolving: this is home now */
        s->home_root = c.root;
        s->home_kind = (int8_t)c.kind;
    }
    s->prog_name = name_way_home(s);
    s->prog_closed = 1;
    s->home_t = 0;
    s->homes++;
    sh_friend_cheer_big(s);
}

/* her notes on the ring make a chord? The keys held now, her last four notes, her last three, then the whole ring */
static void chord_check(sh_t *s, int from_keys)
{
    uint16_t active = sh_active(s), cand[4] = { 0, 0, 0, active };
    for (uint32_t pc = 0; pc < 12u; pc++)
        if (s->held[pc])
            cand[0] |= (uint16_t)(1u << pc);
    if (sh_pcs_count(cand[0]) < 3)
        cand[0] = 0;
    uint16_t seen = 0;
    for (int i = s->hist_n - 1; i >= 0; i--) {
        uint16_t b = (uint16_t)(1u << s->hist[i].pc);
        if (!(active & b) || (seen & b))
            continue;
        seen |= b;
        if (sh_pcs_count(seen) == 3)
            cand[2] = seen;
        if (sh_pcs_count(seen) == 4) {
            cand[1] = seen;
            break;
        }
    }
    for (int c = 0; c < 4; c++) {
        uint16_t set = cand[c];
        if (!set)
            continue;
        int bass = -1;
        for (uint32_t pc = 0; pc < 12u; pc++)
            if ((set & (1u << pc)) && (bass < 0 || s->note[pc] < s->note[bass]))
                bass = (int)pc;
        uint32_t root = 0;
        int kind = sh_chord(set, bass, &root);
        if (kind < 0)
            continue;
        if (s->chord_set == set && s->chord_kind == kind && s->chord_root == root)
            return;                                   /* (the same chord, still on the ring) */
        int grew = s->chord_set && root == s->chord_root && (set & s->chord_set) == s->chord_set;
        s->chord_set = set;
        s->chord_kind = (int8_t)kind;
        s->chord_root = (uint8_t)root;
        s->chord_t = 0;
        s->chords++;
        for (uint32_t pc = 0; pc < 12u; pc++)         /* the last chord's leftovers make way */
            if (!(set & (1u << pc)) && !s->held[pc] && s->level[pc] > FULL / 5)
                s->level[pc] = FULL / 5;
        sh_friend_cheer(s);
        if (from_keys)
            sh_staff_chord(s, (int)root, kind);
        sh_play_chord(s, (int)root, kind);
        progress(s, (sh_chordref_t){ (uint8_t)root, (uint8_t)kind }, grew);
        return;
    }
}

void sh_set_names(sh_t *s, int style) { s->names = style == SH_NAMES_SOLFEGE ? (uint8_t)SH_NAMES_SOLFEGE : (uint8_t)SH_NAMES_LETTERS; }
void sh_set_map(sh_t *s, int on) { s->map = on ? 1u : 0u; }

void sh_set_view(sh_t *s, int view)
{
    int v = view == SH_VIEW_STAFF ? SH_VIEW_STAFF : SH_VIEW_RING;
    if (v == s->view)
        return;
    s->view = (uint8_t)v;
    s->click_out = 0;
    s->friend.uw = s->friend.uh = 0;                  /* the old view fades out on its own: nothing to put back */
    if (s->echo.on) {                                 /* the friend waits on the ring: no answer half-played */
        sh_echo_set(s, 0);
        sh_echo_set(s, 1);
    }
}
void sh_set_clef(sh_t *s, int clef) { s->clef = (uint8_t)(clef == SH_CLEF_BASS || clef == SH_CLEF_GRAND ? clef : SH_CLEF_TREBLE); }
void sh_set_tempo(sh_t *s, int bpm) { sh_staff_tempo(s, sh_clamp(bpm, 40, 200)); }

const char *sh_prog_text(const sh_t *s, char *b, int len)
{
    int at = 0;
    b[0] = 0;
    for (int i = 0; i < s->prog_n && at < len - 1; i++) {
        char r[12];
        sh_roman(s->home_root, s->home_kind, s->prog[i].root, s->prog[i].kind, r, (int)sizeof r);
        for (const char *c = i ? " " : ""; *c && at < len - 1; c++)
            b[at++] = *c;
        for (const char *c = r; *c && at < len - 1; c++)
            b[at++] = *c;
    }
    b[at] = 0;
    return b;
}

const char *sh_prog_name(const sh_t *s)
{
    static const char *const N[] = { "", "home", "perfect cadence (V-I)", "plagal cadence (IV-I)", "I-IV-V-I",
                                     "ii-V-I", "I-V-vi-IV", "I-vi-IV-V" };
    return s->prog_closed && s->prog_name < sizeof N / sizeof N[0] ? N[s->prog_name] : "";
}

void sh_key(sh_t *s, int key, int vel)
{
    if (key < 0 || key >= SH_KEYS)
        return;
    s->idle = 0;
    int echo = s->view == SH_VIEW_RING && sh_play_echo_ok(s);
    if (vel > 0) {
        if (s->key_held[key])
            return;
        uint8_t notes[3];
        int n = sh_play_notes(s, key, notes);         /* her key's own note, or a chord, or the song's next note */
        s->key_held[key] = 1;
        s->key_n[key] = (uint8_t)n;
        s->key_glow[key] = FULL;
        for (int i = 0; i < n; i++) {
            int note = notes[i];
            uint32_t pc = sh_pc(note);
            if (s->level[pc] < SHOW)
                s->ang[pc] = pc_ang(pc);              /* a new point starts where it belongs */
            s->key_pc[key][i] = (uint8_t)pc;
            s->key_note[key][i] = (uint8_t)note;
            s->held[pc]++;
            s->level[pc] = FULL;
            s->note[pc] = (uint8_t)note;
            if (note - SH_KEY_LO != key && note >= SH_KEY_LO && note < SH_KEY_LO + SH_KEYS)
                s->key_glow[note - SH_KEY_LO] = FULL; /* (any key: the key that note lives on lights too) */
            sh_ripple_at(s, SH_R, pc, note, 6u + (uint32_t)sh_clamp(vel, 1, 127) * 6u / 127u, 0);
            sh_staff_key(s, key, note, 1);
            if (s->hist_n == 8u) {
                for (int j = 1; j < 8; j++)
                    s->hist[j - 1] = s->hist[j];
                s->hist_n--;
            }
            s->hist[s->hist_n].pc = (uint8_t)pc;
            s->hist[s->hist_n++].note = (uint8_t)note;
        }
        if (echo)
            sh_echo_key(s, key, 1);
        sh_friend_note(s, notes[0], 0, 1);
        s->chord_wait = SH_CHORD_WAIT_MS;
        sh_play_down(s, key);
    } else if (s->key_held[key]) {
        s->key_held[key] = 0;
        for (int i = 0; i < s->key_n[key]; i++) {
            uint32_t pc = s->key_pc[key][i];
            if (s->held[pc])
                s->held[pc]--;
        }
        if (echo)
            sh_echo_key(s, key, 0);
        sh_staff_key(s, key, SH_KEY_LO + key, 0);
    }
}

int sh_key_notes(const sh_t *s, int key, uint8_t notes[3])
{
    if (key < 0 || key >= SH_KEYS)
        return 0;
    for (int i = 0; i < s->key_n[key]; i++)
        notes[i] = s->key_note[key][i];
    return s->key_n[key];
}

void sh_all_up(sh_t *s)
{
    for (int k = 0; k < SH_KEYS; k++)
        if (s->key_held[k])
            sh_key(s, k, 0);
}

uint16_t sh_active(const sh_t *s)
{
    uint16_t m = 0;
    for (uint32_t pc = 0; pc < 12u; pc++)
        if (s->level[pc] >= SHOW)
            m |= (uint16_t)(1u << pc);
    return m;
}

/* move the sounding set through perm. Points that are in the shape before and after stay put; the others glide from
 * where their note was, so a major chord mirrored keeps its root and fifth and only its third slides down a step */
static void remap(sh_t *s, const uint8_t perm[12])
{
    uint16_t old = sh_active(s);
    int32_t lv[12] = { 0 };
    uint8_t hd[12] = { 0 }, nt[12], src[12];
    uint16_t an[12];
    for (uint32_t pc = 0; pc < 12u; pc++) {
        nt[pc] = s->note[pc];
        an[pc] = pc_ang(pc);
        src[perm[pc]] = (uint8_t)pc;
    }
    for (uint32_t q = 0; q < 12u; q++) {
        uint32_t p = src[q];
        if (s->level[p] < SHOW && !s->held[p])
            continue;
        int d = ((int)q - (int)p + 18) % 12 - 6;      /* the nearest way to the new note */
        hd[q] = s->held[p];
        if (old & (1u << q)) {                        /* in the shape before and after: it stays, note and all */
            lv[q] = s->level[q] > s->level[p] ? s->level[q] : s->level[p];
            an[q] = s->ang[q];
            continue;
        }
        lv[q] = s->level[p];
        nt[q] = (uint8_t)sh_clamp(s->note[p] + d, 0, 127);
        an[q] = s->ang[p];
        sh_ripple_at(s, SH_R, q, nt[q], 5u, 0);
    }
    for (uint32_t pc = 0; pc < 12u; pc++) {
        s->level[pc] = lv[pc];
        s->held[pc] = hd[pc];
        s->note[pc] = nt[pc];
        s->ang[pc] = an[pc];
    }
    for (int k = 0; k < SH_KEYS; k++)
        if (s->key_held[k])
            for (int i = 0; i < s->key_n[k]; i++)
                s->key_pc[k][i] = perm[s->key_pc[k][i]];
    s->idle = 0;
    s->hist_n = 0;                                    /* (moved: the whole ring is the chord now) */
    chord_check(s, 0);
}

void sh_turn(sh_t *s, int steps)
{
    uint8_t perm[12];
    for (uint32_t pc = 0; pc < 12u; pc++)
        perm[pc] = (uint8_t)(((int)pc + steps % 12 + 12) % 12);
    remap(s, perm);
}

void sh_mirror(sh_t *s)
{
    uint16_t set = sh_active(s);
    if (!set)
        return;
    uint32_t root = 0;                                /* the lowest-sounding note's pitch class */
    for (uint32_t pc = 0, lo = 999u; pc < 12u; pc++)
        if ((set & (1u << pc)) && s->note[pc] < lo) {
            lo = s->note[pc];
            root = pc;
        }
    uint32_t axis2 = sh_pcs_mirror_axis(set, root);
    uint8_t perm[12];
    for (uint32_t pc = 0; pc < 12u; pc++)
        perm[pc] = (uint8_t)((axis2 + 24u - pc) % 12u);
    remap(s, perm);
}

/* a game's hints on the ring: the song's next note breathing at its point; the chord the friend waits for, or the
 * shapes game's ghost, as a faint outline with hollow points */
static void ghost(sh_t *s, const uint16_t ang[3], const uint8_t pc[3], uint32_t line, uint32_t dot)
{
    int32_t x[3], y[3];
    for (int k = 0; k < 3; k++)
        ring_pt(ang[k], SH_R, &x[k], &y[k]);
    for (int k = 0; k < 3; k++)
        sh_line(&s->fb, x[k], y[k], x[(k + 1) % 3], y[(k + 1) % 3], SH_NEUTRAL, line);
    for (int k = 0; k < 3; k++)
        sh_annulus(&s->fb, x[k], y[k], 2300, 150, sh_hue(pc[k]), dot);
}

/* her sky: each song she has finished, as a small constellation of the points its tune visits, joined in its order;
 * brighter the more she's played it. Corners, and inside the ring away from the friend */
static void draw_sky(sh_t *s)
{
    static const uint8_t SPOT[SH_SKY][2] = { { 30, 30 }, { 210, 30 }, { 30, 210 }, { 210, 210 },
                                             { 120, 64 }, { 74, 158 }, { 166, 158 }, { 120, 196 } };
    const sh_play_t *p = &s->play;
    for (int i = 0; i < sh_song_count() && i < SH_SKY; i++) {
        int32_t lv = p->sky[i] ? p->sky_lv : 0;
        if (p->game == SH_GAME_SONG && p->song == i && p->end_t < 3000u)   /* just finished: it shows itself */
            lv = (int32_t)((3000u - p->end_t) * (uint32_t)FULL / 3000u) > lv ? (int32_t)((3000u - p->end_t) * (uint32_t)FULL / 3000u) : lv;
        if (lv <= 0)
            continue;
        uint8_t pcs[64];
        int n = sh_play_song_path(i, pcs, 64);
        int32_t cx = SPOT[i][0] * 256 + 128, cy = SPOT[i][1] * 256 + 128, r = 15 * 256;
        uint32_t bright = 5u + 2u * (uint32_t)(p->sky[i] > 3 ? 3 : p->sky[i]);
        for (int k = 1; k < n; k++) {
            uint16_t a = pc_ang(pcs[k - 1]), b = pc_ang(pcs[k]);
            int32_t ax = cx + (int32_t)(sh_m64(r, sh_sin(a)) >> 15), ay = cy - (int32_t)(sh_m64(r, sh_cos(a)) >> 15);
            int32_t bx = cx + (int32_t)(sh_m64(r, sh_sin(b)) >> 15), by = cy - (int32_t)(sh_m64(r, sh_cos(b)) >> 15);
            sh_line(&s->fb, ax, ay, bx, by, SH_NEUTRAL, (uint32_t)(2 * lv / FULL) + 1u);
        }
        for (int k = 0; k < n; k++) {                 /* the stars, twinkling a little */
            uint16_t a = pc_ang(pcs[k]);
            int32_t x = cx + (int32_t)(sh_m64(r, sh_sin(a)) >> 15), y = cy - (int32_t)(sh_m64(r, sh_cos(a)) >> 15);
            int32_t tw = sh_sin((uint16_t)(s->now * 47u + pcs[k] * 9000u + (uint32_t)i * 5000u));
            int32_t in = ((int32_t)bright + tw / 16384) * lv / FULL;   /* (a step either way) */
            sh_disc(&s->fb, x, y, 330, sh_hue(pcs[k]), (uint32_t)(in < 0 ? 0 : in));
        }
    }
}

static void draw_play(sh_t *s)
{
    const sh_play_t *p = &s->play;
    uint32_t pulse = sh_play_pulse(s), follow = p->level == SH_LEVEL_FOLLOW;
    if (p->sky_lv > 0 || (p->game == SH_GAME_SONG && p->end_t < 3000u))
        draw_sky(s);
    if (p->game == SH_GAME_KEYS) {                    /* the key's shape: its notes joined round the ring, home ringed */
        int32_t x[12], y[12];
        for (uint32_t pc = 0; pc < 12u; pc++)
            ring_pt(pc_ang(pc), SH_R, &x[pc], &y[pc]);
        for (uint32_t pc = 0; pc < 12u; pc++) {
            if (p->scale_lv[pc] <= 0)
                continue;
            uint32_t nx = (pc + 1u) % 12u;
            while (p->scale_lv[nx] <= 0 && nx != pc)
                nx = (nx + 1u) % 12u;
            int32_t lv = p->scale_lv[pc] < p->scale_lv[nx] ? p->scale_lv[pc] : p->scale_lv[nx];
            if (nx != pc)
                sh_line(&s->fb, x[pc], y[pc], x[nx], y[nx], SH_NEUTRAL, (uint32_t)(3 * lv / FULL));
            sh_annulus(&s->fb, x[pc], y[pc], 2100, 150, sh_hue(pc), (uint32_t)((4 + 3 * (int32_t)pulse / 256) * p->scale_lv[pc] / FULL));
        }
        if (p->scale_lv[p->home] > 0)
            sh_annulus(&s->fb, x[p->home], y[p->home], 3300, 160, sh_hue(p->home), (uint32_t)(8 * p->scale_lv[p->home] / FULL));
        if (s->chord_show < FULL / 4) {               /* its name, faintly, where a chord's would be */
            char sym[12];
            sh_chord_label(p->home, sh_play_home_kind(s), s->names, sym, (int)sizeof sym);
            sh_text(&s->fb, sym, SH_CX, SH_CY - 40 * 256, 15 * 256, SH_NEUTRAL, 3u);
        }
    }
    if (p->game == SH_GAME_SONG) {
        int n;
        const sh_sn_t *sn = sh_play_song(s, &n);
        {                                             /* the song's shape: its tune's path, drawn as it goes */
            int upto = p->end_t < 3000u ? n : p->pos, last = -1;
            uint32_t glow = p->end_t < 3000u ? 9u * (3000u - p->end_t) / 3000u : 0u;
            for (int i = 0; i < upto; i++) {
                int pc = (int)sh_pc(sn[i].note);
                if (last >= 0 && pc != last) {
                    int32_t ax, ay, bx, by;
                    ring_pt(pc_ang((uint32_t)last), SH_R * 86 / 100, &ax, &ay);
                    ring_pt(pc_ang((uint32_t)pc), SH_R * 86 / 100, &bx, &by);
                    sh_line(&s->fb, ax, ay, bx, by, SH_NEUTRAL, (i == upto - 1 ? 6u : 3u) + glow);
                }
                last = pc;
            }
        }
        if (p->part == SH_PART_TUNE && p->end_t > 1500u) {
            uint32_t pc = sh_pc(sn[p->pos].note);
            int32_t x, y;
            ring_pt(pc_ang(pc), SH_R, &x, &y);
            sh_annulus(&s->fb, x, y, 2300 + (int32_t)pulse * 3, 150, sh_hue(pc), 2u + (follow ? 8u : 4u) * pulse / 256u);
        } else if (p->part == SH_PART_CHORDS && p->waiting && p->end_t > 1500u && sn[p->pos].chord) {
            uint8_t pc[3];
            uint16_t an[3];
            uint32_t root = SH_SN_ROOT(sn[p->pos].chord);
            int kind = SH_SN_KIND(sn[p->pos].chord);
            pc[0] = (uint8_t)root;
            pc[1] = (uint8_t)((root + (kind == SH_CH_MAJ ? 4u : 3u)) % 12u);
            pc[2] = (uint8_t)((root + (kind == SH_CH_DIM ? 6u : 7u)) % 12u);
            for (int k = 0; k < 3; k++)
                an[k] = pc_ang(pc[k]);
            ghost(s, an, pc, 2u + (follow ? 4u : 2u) * pulse / 256u, 3u + (follow ? 6u : 3u) * pulse / 256u);
        }
    } else if (p->game == SH_GAME_SHAPES) {
        uint32_t won = p->gone ? 10u * (1700u - (p->won_t < 1700u ? p->won_t : 1700u)) / 1700u : 0u;
        ghost(s, p->gang, p->gpc, 3u + 3u * pulse / 256u + won, 4u + 5u * pulse / 256u + won);
        if (s->chord_show < FULL / 4) {               /* its name, faintly, where hers would be */
            char sym[12];
            sh_chord_label(p->target.root, p->target.kind, s->names, sym, (int)sizeof sym);
            sh_text(&s->fb, sym, SH_CX, SH_CY - 40 * 256, 15 * 256, SH_NEUTRAL, 2u + 3u * pulse / 256u);
        }
    }
}

static void draw_lissajous(sh_t *s, uint32_t a, uint32_t b, uint32_t inten, uint32_t dt)
{
    uint32_t lo = s->note[a] <= s->note[b] ? a : b, hi = lo == a ? b : a;
    uint32_t d = (hi + 12u - lo) % 12u;
    if (d == 0u)
        return;
    const uint32_t *L = SH_LISS[d];
    uint32_t dev = L[3] > 8000u ? 8000u : L[3];
    s->liss = (uint16_t)(s->liss + dt * (1u + dev / 1200u)); /* how far from closing: how fast it rolls */
    int32_t A = SH_R * 45 / 100;
    int n = 96 * (int)L[1];
    int32_t px = 0, py = 0;
    for (int k = 0; k <= n; k++) {
        uint32_t th = (uint32_t)(sh_mu64(sh_mu64(65536u, L[1]), (uint32_t)k) / (uint32_t)n);
        uint16_t tx = (uint16_t)(th + s->liss), ty = (uint16_t)(sh_mu64(th, L[0]) >> 16);
        int32_t x = SH_CX + ((A * sh_sin(tx)) >> 15), y = SH_CY - ((A * sh_sin(ty)) >> 15);
        int edge = k < n - k ? k : n - k, taper = n / 10;   /* the figure never quite closes: fade its two ends */
        if (k)
            sh_line(&s->fb, px, py, x, y, SH_NEUTRAL, edge >= taper ? inten : (inten * (uint32_t)edge + (uint32_t)taper - 1u) / (uint32_t)taper);
        px = x; py = y;
    }
}

void sh_frame(sh_t *s, uint32_t dt)
{
    if (dt > 200u)
        dt = 200u;
    s->now += dt;
    s->idle += dt;

    int answering = s->echo.state == SH_ECHO_WAIT || s->echo.state == SH_ECHO_PLAY;
    for (uint32_t pc = 0; pc < 12u; pc++) {          /* levels, and the points gliding home */
        if (s->held[pc])
            s->level[pc] = FULL;
        else if (!answering)                          /* (her shape waits while the friend copies it inside) */
            s->level[pc] = sh_clamp(s->level[pc] - (int32_t)(dt * FULL / SH_LINGER_MS), 0, FULL);
        int32_t diff = (int16_t)(uint16_t)(pc_ang(pc) - s->ang[pc]);   /* ease out, with a floor so it lands */
        int32_t step = diff * (int32_t)(dt > 60u ? 60u : dt) / 140, floor = (int32_t)dt * 12;
        if (step > -floor && step < floor)
            step = diff > floor ? floor : diff < -floor ? -floor : diff;
        s->ang[pc] = (uint16_t)(s->ang[pc] + step);
    }
    for (int k = 0; k < SH_KEYS; k++)
        if (!s->key_held[k])
            s->key_glow[k] = sh_clamp(s->key_glow[k] - (int32_t)(dt * FULL / 500u), 0, FULL);
    if (s->idle > 20000u)                             /* a long quiet: the ring dims, slowly */
        s->calm = sh_clamp(s->calm - (int32_t)(dt * FULL / 8000u), 0, FULL);
    else
        s->calm = sh_clamp(s->calm + (int32_t)(dt * FULL / 400u), 0, FULL);
    {                                                 /* goodnight: the ring may only get sleepier */
        int32_t nc = sh_play_night_calm(s);
        if (s->calm > nc)
            s->calm = nc;
    }
    s->breath = (uint16_t)(s->breath + dt * 13u);     /* about 0.2 Hz */
    sh_echo_frame(s, dt);
    sh_play_frame(s, dt);

    /* a chord? (a moment after the last key, so a block is heard as one); it stays named while its notes are on the
     * ring; a quiet ring ends the progression */
    if (s->chord_wait) {
        s->chord_wait = dt >= s->chord_wait ? 0u : (uint8_t)(s->chord_wait - dt);
        if (!s->chord_wait)
            chord_check(s, 1);
    }
    uint16_t set = sh_active(s);
    if (s->chord_set && (set & s->chord_set) != s->chord_set)
        s->chord_set = 0;
    int chord_on = s->chord_set != 0;
    s->chord_t = s->chord_t + dt > 100000u ? 100000u : s->chord_t + dt;
    s->home_t = s->home_t + dt > 100000u ? 100000u : s->home_t + dt;
    s->quiet = set ? 0u : (s->quiet + dt > 100000u ? 100000u : s->quiet + dt);
    if (s->quiet >= SH_PROG_QUIET_MS) {
        s->prog_n = 0;
        s->prog_closed = 0;
        s->prog_name = SH_PROG_NONE;
    }
    s->chord_show = chord_on ? sh_clamp(s->chord_show + (int32_t)(dt * FULL / 150u), 0, FULL)
                             : sh_clamp(s->chord_show - (int32_t)(dt * FULL / 450u), 0, FULL);
    sh_friend_frame(s, dt);

    int staff = s->view == SH_VIEW_STAFF || s->play.game == SH_GAME_ALONG;   /* (play along is always the staff) */
    if (!staff)
        sh_friend_undraw(s);                          /* the scene as it was under the friend */
    s->decay_acc += dt;
    sh_fb_decay(&s->fb, s->decay_acc / SH_DECAY_MS);
    s->decay_acc %= SH_DECAY_MS;
    if (staff) {
        sh_staff_frame(s, dt);
        s->rows = sh_fb_changed_rows(&s->fb);
        s->rows += sh_theme_sparkle_rows(s, dt);
        return;
    }

    /* the ring: a hairline and twelve small points in their colours */
    uint32_t hair = 2u + (uint32_t)(s->calm / FULL), dot = 3u + (uint32_t)(s->calm * 2 / FULL);   /* asleep: 2 and 3 */
    if (s->home_t < 1800u)                            /* home: the ring itself glows, and settles */
        hair += 7u * (1800u - s->home_t) / 1800u;
    if (s->play.thump_t < 300u)                       /* the band's bass: the ring feels each note */
        hair += 2u * (300u - s->play.thump_t) / 300u;
    sh_annulus(&s->fb, SH_CX, SH_CY, SH_R, 40, SH_NEUTRAL, hair);
    for (uint32_t pc = 0; pc < 12u; pc++) {
        int32_t x, y;
        ring_pt(pc_ang(pc), SH_R, &x, &y);
        sh_disc(&s->fb, x, y, 400, sh_hue(pc), dot);
    }

    /* a chord's bloom: a soft ring from the middle out to the ring (home: slower, brighter, wider) */
    uint32_t bt = s->home_t < s->chord_t ? s->home_t : s->chord_t, blen = s->home_t <= s->chord_t ? 1400u : 900u;
    if (bt < blen) {
        int32_t t = (int32_t)(bt * FULL / blen), u = FULL - t;
        int32_t reach = s->home_t <= s->chord_t ? SH_R + 10 * 256 : SH_R;
        int32_t rad = (int32_t)(sh_m64(reach, FULL - (int32_t)(sh_m64(u, u) >> 15)) >> 15);
        uint32_t in = (uint32_t)(sh_m64(sh_m64(s->home_t <= s->chord_t ? 10 : 6, u), u) >> 30);
        if (in && rad > 256)
            sh_annulus(&s->fb, SH_CX, SH_CY, rad, 110, SH_NEUTRAL, in);
    }

    /* ripples */
    for (int i = 0; i < 12; i++) {
        sh_ripple_t *r = &s->rip[i];
        if (!r->on)
            continue;
        r->age += dt;
        if (r->age >= r->life) {
            r->on = 0;
            continue;
        }
        int32_t t = (int32_t)(((uint64_t)r->age << 15) / r->life), u = FULL - t;   /* Q15 */
        int32_t ease = FULL - (int32_t)(sh_m64(u, u) >> 15);
        int32_t rad = r->r0 + (int32_t)(sh_m64(r->r1 - r->r0, ease) >> 15);
        uint32_t in = (uint32_t)(sh_m64(sh_m64(r->inten, u), u) >> 30);
        if (in)
            sh_annulus(&s->fb, r->x, r->y, rad, 90, r->slot, in);
    }

    /* the friend: an inner ring that fades up when it is about to answer, its notes as hollow points, its shape */
    const sh_echo_t *e = &s->echo;
    int32_t br2 = SH_R2 + ((SH_R2 / 80) * sh_sin(s->breath) >> 15);
    if (e->glow * 3 / FULL > 0)
        sh_annulus(&s->fb, SH_CX, SH_CY, SH_R2, 40, SH_NEUTRAL, (uint32_t)(e->glow * 3 / FULL));
    int fn = 0;
    int32_t fx[12], fy[12], fl[12];
    uint8_t fp[12];
    for (uint32_t pc = 0; pc < 12u; pc++)
        if (e->level[pc] >= SHOW) {
            ring_pt(pc_ang(pc), br2, &fx[fn], &fy[fn]);
            fl[fn] = e->level[pc];
            fp[fn++] = (uint8_t)pc;
        }
    for (int i = 0; fn >= 2 && i < fn; i++) {
        int j = (i + 1) % fn;
        if (fn == 2 && i == 1)
            break;
        int32_t lv = fl[i] < fl[j] ? fl[i] : fl[j];
        sh_line(&s->fb, fx[i], fy[i], fx[j], fy[j], SH_NEUTRAL, 1u + (uint32_t)(lv * 7 / FULL));
    }
    for (int i = 0; i < fn; i++)
        sh_annulus(&s->fb, fx[i], fy[i], 820, 150, sh_hue(fp[i]), 1u + (uint32_t)(fl[i] * 13 / FULL));

    /* the progression: root to root, a soft curve bowing in, brighter as it comes home */
    if (s->prog_n >= 2) {
        uint32_t fade = s->quiet >= SH_PROG_QUIET_MS ? 0u : 16u - (s->quiet * 16u / SH_PROG_QUIET_MS);   /* 16ths */
        uint32_t lift = s->prog_closed && s->home_t < 2000u ? 6u * (2000u - s->home_t) / 2000u : 0u;
        for (int i = 1; i < s->prog_n; i++) {
            int32_t ax, ay, bx, by;
            ring_pt(pc_ang(s->prog[i - 1].root), SH_R - 3 * 256, &ax, &ay);
            ring_pt(pc_ang(s->prog[i].root), SH_R - 3 * 256, &bx, &by);
            int32_t kx = SH_CX + ((ax + bx) / 2 - SH_CX) * 3 / 10, ky = SH_CY + ((ay + by) / 2 - SH_CY) * 3 / 10;
            uint32_t in = (3u + (i == s->prog_n - 1 ? 3u : 0u) + lift) * fade / 16u;
            int32_t px = ax, py = ay;
            for (int k = 1; k <= 20; k++) {           /* a quadratic curve, in 20 steps */
                int64_t t = k * 256 / 20, u = 256 - t;
                int64_t uu = sh_m64(u, u), ut = sh_m64(2 * u, t), tt = sh_m64(t, t);
                int32_t qx = (int32_t)((sh_m64(uu, ax) + sh_m64(ut, kx) + sh_m64(tt, bx)) >> 16);
                int32_t qy = (int32_t)((sh_m64(uu, ay) + sh_m64(ut, ky) + sh_m64(tt, by)) >> 16);
                if (in)
                    sh_line(&s->fb, px, py, qx, qy, SH_NEUTRAL, in);
                px = qx;
                py = qy;
            }
        }
    }

    /* the shape: the sounding and lingering notes in angular order */
    uint8_t ord[12];
    int n = 0;
    for (uint32_t pc = 0; pc < 12u; pc++)
        if (s->level[pc] >= SHOW) {
            int j = n++;
            while (j > 0 && s->ang[ord[j - 1]] > s->ang[pc]) {
                ord[j] = ord[j - 1];
                j--;
            }
            ord[j] = (uint8_t)pc;
        }
    int32_t br = SH_R + ((SH_R / 80) * sh_sin(s->breath) >> 15);   /* the shape breathes, a little over 1 % */
    int32_t vx[12], vy[12];
    for (int i = 0; i < n; i++)
        ring_pt(s->ang[ord[i]], br, &vx[i], &vy[i]);
    if (n >= 3) {
        int32_t sum = 0;
        for (int i = 0; i < n; i++)
            sum += s->level[ord[i]];
        sh_fill_convex(&s->fb, vx, vy, n, SH_NEUTRAL, chord_on ? 3u : sum / n > FULL / 2 ? 2u : 1u);
    }
    if (n >= 2)
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            if (n == 2 && i == 1)
                break;
            int32_t lv = s->level[ord[i]] < s->level[ord[j]] ? s->level[ord[i]] : s->level[ord[j]];
            uint32_t glow = chord_on && s->chord_t < 1500u ? 4u * (1500u - s->chord_t) / 1500u : 0u;   /* a chord: brighter */
            sh_line(&s->fb, vx[i], vy[i], vx[j], vy[j], SH_NEUTRAL, 1u + (uint32_t)(lv * 10 / FULL) + glow);
        }
    if (n == 2) {
        int32_t lv = s->level[ord[0]] < s->level[ord[1]] ? s->level[ord[0]] : s->level[ord[1]];
        draw_lissajous(s, ord[0], ord[1], 1u + (uint32_t)(lv * 7 / FULL), dt);
    }
    for (int i = 0; i < n; i++)
        sh_disc(&s->fb, vx[i], vy[i], 1150, sh_hue(ord[i]), 1u + (uint32_t)(s->level[ord[i]] * 14 / FULL));

    /* the map: all twelve names, faintly, where they live */
    if (s->map)
        for (uint32_t pc = 0; pc < 12u; pc++) {
            int32_t lx, ly;
            ring_pt(pc_ang(pc), SH_R + 16 * 256, &lx, &ly);
            sh_text(&s->fb, sh_note_label(pc, s->names), lx, ly, 10 * 256, sh_hue(pc), s->calm > FULL / 2 ? 7u : 5u);
        }
    /* each sounding note's name, just outside its point, in its colour */
    for (int i = 0; i < n; i++) {
        int32_t lx, ly;
        ring_pt(s->ang[ord[i]], SH_R + 16 * 256, &lx, &ly);
        sh_text(&s->fb, sh_note_label(ord[i], s->names), lx, ly, 10 * 256, sh_hue(ord[i]), 4u + (uint32_t)(s->level[ord[i]] * 10 / FULL));
    }
    /* the chord's symbol, above the friend */
    if (s->chord_show > FULL / 16 && s->chord_kind >= 0) {
        char sym[12];
        sh_chord_label(s->chord_root, s->chord_kind, s->names, sym, (int)sizeof sym);
        sh_text(&s->fb, sym, SH_CX, SH_CY - 40 * 256, 15 * 256, SH_NEUTRAL, 1u + (uint32_t)(s->chord_show * 12 / FULL));
    }

    draw_play(s);
    sh_friend_draw(s);                                /* the friend, over everything */
    s->rows = sh_fb_changed_rows(&s->fb);
    s->rows += sh_theme_sparkle_rows(s, dt);
}

int sh_guide(const sh_t *s, int key) { return key >= 0 && key < SH_KEYS && sh_play_guide(s, key) != 0; }

uint8_t sh_led(const sh_t *s, int key)
{
    if (key < 0 || key >= SH_KEYS)
        return 0;
    int32_t own = s->key_glow[key] * 63 / FULL, mate = s->level[sh_pc(SH_KEY_LO + key)] * 14 / FULL;
    int32_t hint = sh_play_led(s, key);
    if (sh_play_guiding(s) && !sh_play_guide(s, key)) {   /* a key to show her: nothing else competes with it */
        mate = 0;
        own = own > 20 ? 20 : own;
    }
    own = own > mate ? own : mate;
    return (uint8_t)(own > hint ? own : hint);
}
