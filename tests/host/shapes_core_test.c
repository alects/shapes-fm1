/* SPDX-License-Identifier: MIT */
/* Host tests for the core. Run tests/run.sh, or: cc -std=c99 -Icore tests/test_core.c core/sh_*.c */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "shapes.h"
#include "sh_pcs.h"
#include "sh_play.h"
#include "sh_fix.h"
#include "sh_font.h"

static int fails, checks;
#define CHECK(what, ok) do { checks++; if (!(ok)) { fails++; printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

static uint16_t set(const int *pcs, int n)
{
    uint16_t m = 0;
    for (int i = 0; i < n; i++)
        m |= (uint16_t)(1u << pcs[i]);
    return m;
}

static uint32_t fb_hash(const sh_t *s)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < SH_W * SH_H; i++)
        h = (h ^ s->fb.px[i]) * 16777619u;
    return h;
}

static int lit(const sh_t *s)
{
    int n = 0;
    for (int i = 0; i < SH_W * SH_H; i++)
        n += (s->fb.px[i] & 15u) != 0;
    return n;
}

static void run(sh_t *s, uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 16)
        sh_frame(s, 16);
}

static int key_of(int midi) { return midi - SH_KEY_LO; }

/* the echo friend's notes, as the host would hear them */
typedef struct { uint32_t t; uint8_t note, vel; } heard_t;
static heard_t heard[256];
static int nheard;
static uint32_t clock_ms;

static void listen_run(sh_t *s, uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 16) {
        sh_frame(s, 16);
        clock_ms += 16;
        uint8_t n, v;
        while (sh_poll(s, &n, &v))
            if (nheard < 256)
                heard[nheard++] = (heard_t){ clock_ms, n, v };
    }
}

static void tap(sh_t *s, int midi, uint32_t hold, uint32_t after)
{
    sh_key(s, key_of(midi), 100);
    listen_run(s, hold);
    sh_key(s, key_of(midi), 0);
    listen_run(s, after);
}

static int ons(int from, uint8_t *notes, uint32_t *times)
{
    int n = 0;
    for (int i = from; i < nheard; i++)
        if (heard[i].vel) {
            if (notes) notes[n] = heard[i].note;
            if (times) times[n] = heard[i].t;
            n++;
        }
    return n;
}

static int balanced(void)
{
    int on = 0, off = 0;
    for (int i = 0; i < nheard; i++)
        heard[i].vel ? on++ : off++;
    return on == off;
}

int main(void)
{
    char b[48];
    const int C_MAJ[] = { 0, 4, 7 }, C_MIN[] = { 0, 3, 7 }, E_MIN[] = { 4, 7, 11 }, A_MIN[] = { 9, 0, 4 };
    uint16_t cmaj = set(C_MAJ, 3), cmin = set(C_MIN, 3);

    /* fixed point */
    CHECK("sin 0", sh_sin(0) == 0);
    CHECK("sin quarter", sh_sin(16384) == 32767);
    CHECK("sin half ~0", sh_sin(32768) > -2 && sh_sin(32768) < 2);
    CHECK("cos 0", sh_cos(0) == 32767);
    CHECK("isqrt", sh_isqrt(0) == 0 && sh_isqrt(1) == 1 && sh_isqrt(99) == 9 && sh_isqrt(100) == 10 && sh_isqrt(4000000000u) == 63245);

    /* colour by fifths: C G D A E are hue slots 0 1 2 3 4, so the pentatonic is one arc; the tritone is opposite */
    CHECK("hue C G D A E = 0 1 2 3 4", sh_hue(0) == 0 && sh_hue(7) == 1 && sh_hue(2) == 2 && sh_hue(9) == 3 && sh_hue(4) == 4);
    CHECK("hue tritone opposite", (sh_hue(6) + 12 - sh_hue(0)) % 12 == 6);
    for (uint32_t a = 0; a < 12; a++)
        for (uint32_t c = a + 1; c < 12; c++)
            CHECK("hues distinct", sh_hue(a) != sh_hue(c));

    /* shapes */
    CHECK("rotate C major by 7 is G major", sh_pcs_rotate(cmaj, 7) == set((const int[]){ 7, 11, 2 }, 3));
    CHECK("rotate by -1 and 11 agree", sh_pcs_rotate(cmaj, -1) == sh_pcs_rotate(cmaj, 11));
    CHECK("mirror C major is C minor", sh_pcs_mirror(cmaj, sh_pcs_mirror_axis(cmaj, 0)) == cmin);
    CHECK("mirror C minor is C major", sh_pcs_mirror(cmin, sh_pcs_mirror_axis(cmin, 0)) == cmaj);
    uint16_t aug = set((const int[]){ 0, 4, 8 }, 3), dim7 = set((const int[]){ 0, 3, 6, 9 }, 4);
    CHECK("augmented: the same after a third of a turn", sh_pcs_rotate(aug, 4) == aug);
    CHECK("diminished 7th: the same after a quarter turn", sh_pcs_rotate(dim7, 3) == dim7);
    uint16_t t;
    CHECK("P: C major -> C minor", sh_pcs_plr(cmaj, 'P', &t) && t == cmin);
    CHECK("L: C major -> E minor", sh_pcs_plr(cmaj, 'L', &t) && t == set(E_MIN, 3));
    CHECK("R: C major -> A minor", sh_pcs_plr(cmaj, 'R', &t) && t == set(A_MIN, 3));
    for (uint32_t r = 0; r < 12; r++)
        for (int k = 0; k < 3; k++) {
            uint16_t x = sh_pcs_rotate(k & 1 ? cmin : cmaj, (int)r), y, z;
            char op = "PLR"[k];
            CHECK("P, L, R undo themselves and keep two notes", sh_pcs_plr(x, op, &y) && sh_pcs_plr(y, op, &z) && z == x &&
                  sh_pcs_count((uint16_t)(x & y)) == 2);
        }
    CHECK("PLR refuses a non-triad", !sh_pcs_plr(aug, 'P', &t));
    CHECK("name C major", !strcmp(sh_pcs_name(cmaj, b, 48), "C major"));
    CHECK("name A minor", !strcmp(sh_pcs_name(set(A_MIN, 3), b, 48), "A minor"));
    CHECK("name fifth", !strcmp(sh_pcs_name(set((const int[]){ 0, 7 }, 2), b, 48), "C and G: fifth"));
    CHECK("name C and E", !strcmp(sh_pcs_name(set((const int[]){ 0, 4 }, 2), b, 48), "C and E: major third"));
    CHECK("name tritone", !strcmp(sh_pcs_name(set((const int[]){ 0, 6 }, 2), b, 48), "C and F#: tritone"));
    CHECK("name pentatonic", !strcmp(sh_pcs_name(set((const int[]){ 0, 2, 4, 7, 9 }, 5), b, 48), "C pentatonic"));
    CHECK("name 11 notes", !strcmp(sh_pcs_name(0x7FF, b, 48), "11 notes"));
    CHECK("name short buffer stays terminated", strlen(sh_pcs_name(cmaj, b, 4)) == 3);

    /* chords as the toy names them */
    {
        static const struct { int pcs[4], n, bass; const char *sym; } T[] = {
            { { 0, 4, 7 }, 3, 0, "C" },        { { 9, 0, 4 }, 3, 9, "Am" },     { { 11, 2, 5 }, 3, 11, "B^" },
            { { 0, 4, 8 }, 3, 0, "C+" },       { { 0, 4, 8 }, 3, 4, "E+" },     { { 7, 11, 2, 5 }, 4, 7, "G7" },
            { { 0, 4, 7, 11 }, 4, 0, "Cmaj7" }, { { 2, 5, 9, 0 }, 4, 2, "Dm7" }, { { 11, 2, 5, 9 }, 4, 11, "B%7" },
            { { 0, 3, 6, 9 }, 4, 0, "C^7" },   { { 0, 5, 7 }, 3, 0, "Csus4" },  { { 0, 5, 7 }, 3, 5, "Fsus2" },
            { { 10, 2, 5 }, 3, 10, "Bb" },     { { 3, 6, 10 }, 3, 3, "Ebm" },   { { 6, 10, 1 }, 3, 6, "F#" },
            { { 8, 0, 3 }, 3, 8, "Ab" },
        };
        for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) {
            uint32_t root = 99;
            int kind = sh_chord(set(T[i].pcs, T[i].n), T[i].bass, &root);
            char sym[12];
            sh_chord_symbol(root, kind, sym, (int)sizeof sym);
            if (strcmp(sym, T[i].sym))
                printf("  chord %u: got %s, want %s\n", i, sym, T[i].sym);
            CHECK("chord symbol", !strcmp(sym, T[i].sym));
            for (const char *c = sym; *c; c++)
                CHECK("the font can write it", sh_font_has(*c));
        }
        uint32_t r;
        CHECK("two notes are no chord", sh_chord(set((const int[]){ 0, 7 }, 2), 0, &r) < 0);
        CHECK("C E G A is A minor seventh", sh_chord(set((const int[]){ 0, 4, 7, 9 }, 4), 0, &r) == SH_CH_M7 && r == 9);
        CHECK("a cluster is no chord", sh_chord(set((const int[]){ 0, 1, 2 }, 3), 0, &r) < 0);
        for (uint32_t pc = 0; pc < 12; pc++)
            for (const char *c = sh_note_name(pc); *c; c++)
                CHECK("every note name is in the font", sh_font_has(*c));
        CHECK("spelling", !strcmp(sh_note_name(3), "Eb") && !strcmp(sh_note_name(6), "F#") && !strcmp(sh_note_name(10), "Bb"));
    }

    /* renderer */
    static sh_fb_t fb;
    sh_fb_clear(&fb);
    sh_line(&fb, -5000, -5000, 300 * 256, 300 * 256, 3, 15);   /* off the edges both ends: clipped, no stray writes */
    sh_circle(&fb, 0, 0, 200 * 256, 3, 15);
    sh_disc(&fb, 239 * 256, 239 * 256, 20 * 256, 3, 15);
    sh_fill_convex(&fb, (const int32_t[]){ -9000, 70000, 30000 }, (const int32_t[]){ -9000, 10000, 70000 }, 3, 2, 2);
    int bright = 0;
    for (int i = 0; i < SH_W * SH_H; i++)
        bright += (fb.px[i] & 15u) == 15u;
    CHECK("drawing off the edges lands only inside", bright > 100);
    sh_plot(&fb, 10, 10, 5, 4);
    sh_plot(&fb, 10, 10, 6, 3);
    CHECK("the brighter stays", (fb.px[10 * SH_W + 10] >> 4) == 5 || (fb.px[10 * SH_W + 10] & 15u) == 15u);
    sh_fb_clear(&fb);                                 /* covering: a darker ellipse hides what is brighter, wholly */
    sh_disc(&fb, 50 * 256, 50 * 256, 6 * 256, 3, 15);
    sh_ellipse(&fb, 50 * 256, 50 * 256, 10 * 256, 10 * 256, SH_NEUTRAL, 9, 1);
    int under = 0;
    for (int y = 44; y <= 56; y++)
        for (int x = 44; x <= 56; x++)
            under += fb.px[y * SH_W + x] != (uint8_t)((SH_NEUTRAL << 4) | 9u);
    CHECK("an opaque ellipse hides a brighter disc under it", under == 0);
    sh_fb_decay(&fb, 8);
    int left = 0;
    for (int i = 0; i < SH_W * SH_H; i++)
        left += fb.px[i] != 0;
    CHECK("8 decay steps fade everything to the ground", left == 0);
    uint8_t c[3];
    sh_palette_rgb(0x00, c);
    CHECK("index 0 is the ground", c[0] == SH_BG[0] && c[1] == SH_BG[1] && c[2] == SH_BG[2]);
    sh_palette_rgb(0x50, c);
    CHECK("intensity 0 is the ground whatever the hue", c[0] == SH_BG[0]);
    sh_palette_rgb(0xCF, c);
    CHECK("neutral at full", c[0] == 222 && c[2] == 232);
    CHECK("565 of the ground", sh_palette_565(0) == (uint16_t)(((15 >> 3) << 11) | ((20 >> 2) << 5) | (26 >> 3)));

    /* the scene */
    static sh_t s;
    sh_init(&s);
    sh_echo_set(&s, 0);                               /* (the echo friend has its own tests below) */
    run(&s, 1000);
    int idle_px = lit(&s);
    CHECK("the ring alone is quiet: few pixels lit", idle_px > 200 && idle_px < 3500);
    CHECK("nothing active", sh_active(&s) == 0);
    run(&s, 400);
    CHECK("a still ring pushes no rows", s.rows == 0);

    sh_key(&s, key_of(60), 100);                      /* C */
    run(&s, 100);
    CHECK("C active", sh_active(&s) == 1u);
    CHECK("C's LED lit", sh_led(&s, key_of(60)) == 63);
    CHECK("the other Cs glow faintly", sh_led(&s, key_of(72)) > 0 && sh_led(&s, key_of(72)) < 20);
    CHECK("D's LED dark", sh_led(&s, key_of(62)) == 0);
    {                                                 /* C's point, at the top of the ring, is bright and in C's hue */
        uint8_t v = s.fb.px[(120 - 92) * SH_W + 120];
        CHECK("C's point at the top, bright, hue slot 0", (v & 15u) >= 12u && (v >> 4) == 0u);
    }
    sh_key(&s, key_of(60), 0);
    sh_key(&s, key_of(64), 100);                      /* then E and G, one after another: an arpeggio */
    run(&s, 200);
    sh_key(&s, key_of(64), 0);
    sh_key(&s, key_of(67), 100);
    run(&s, 200);
    sh_key(&s, key_of(67), 0);
    CHECK("an arpeggio lingers into a chord", sh_active(&s) == cmaj);
    CHECK("named C major", !strcmp(sh_pcs_name(sh_active(&s), b, 48), "C major"));
    CHECK("its triangle fills", s.fb.px[110 * SH_W + 130] != 0);

    sh_mirror(&s);
    CHECK("mirror: C minor", sh_active(&s) == cmin);
    CHECK("mirror: E slid to E flat", s.note[3] == 63 && s.ang[3] == (uint16_t)(4u * 65536u / 12u));
    CHECK("mirror: C and G stayed", s.ang[0] == 0 && s.ang[7] == (uint16_t)(7u * 65536u / 12u));
    run(&s, 600);
    CHECK("the third glided home", s.ang[3] == (uint16_t)(3u * 65536u / 12u));
    sh_turn(&s, 2);
    CHECK("turn 2: D minor", sh_active(&s) == sh_pcs_rotate(cmin, 2));
    CHECK("turn 2: notes moved up a whole step", s.note[2] == 62 && s.note[5] == 65 && s.note[9] == 69);

    run(&s, SH_LINGER_MS + SH_PROG_QUIET_MS + 1200);  /* all lingered out, the progression over, all faded */
    CHECK("everything fades back to the ring", sh_active(&s) == 0 && lit(&s) <= idle_px + 40);

    /* a held key through a turn: its release ends the note it moved to */
    sh_key(&s, key_of(60), 100);
    sh_turn(&s, 5);
    CHECK("held C turned is F", sh_active(&s) == (1u << 5));
    sh_key(&s, key_of(60), 0);
    run(&s, SH_LINGER_MS + 200);
    CHECK("released, F lingers out", sh_active(&s) == 0);

    /* two notes: the fifth's figure */
    sh_key(&s, key_of(60), 100);
    sh_key(&s, key_of(67), 100);
    run(&s, 300);
    int centre = 0;
    for (int y = 90; y < 150; y++)
        for (int x = 90; x < 150; x++)
            centre += (s.fb.px[y * SH_W + x] & 15u) != 0;
    CHECK("two notes draw a figure in the middle", centre > 150);
    sh_key(&s, key_of(60), 0);
    sh_key(&s, key_of(67), 0);

    /* mashing every key at once stays in bounds and keeps all twelve */
    for (int k = 0; k < SH_KEYS; k++)
        sh_key(&s, k, 127);
    run(&s, 300);
    CHECK("all twelve", sh_active(&s) == 0xFFF);
    for (int k = 0; k < SH_KEYS; k++)
        sh_key(&s, k, 0);
    sh_key(&s, -1, 100);
    sh_key(&s, SH_KEYS, 100);
    CHECK("keys out of range do nothing", sh_led(&s, -1) == 0 && sh_led(&s, SH_KEYS) == 0);

    /* all up: a host that lost track of its keys lets go of every one */
    sh_key(&s, key_of(60), 100);
    sh_key(&s, key_of(64), 100);
    sh_all_up(&s);
    run(&s, SH_LINGER_MS + 200);
    CHECK("all up: nothing held, everything lingers out", s.held[0] == 0 && s.held[4] == 0 && sh_active(&s) == 0);

    /* a long quiet dims the ring */
    run(&s, 40000);
    CHECK("asleep: calm 0", s.calm == 0);
    int sleepy = lit(&s);
    sh_key(&s, key_of(62), 100);
    run(&s, 500);
    CHECK("a key wakes it", s.calm == 32767);
    sh_key(&s, key_of(62), 0);
    (void)sleepy;


    /* ---- the echo friend ---- */
    static sh_t f;
    sh_init(&f);
    nheard = 0; clock_ms = 0;
    CHECK("echo on by default", f.echo.on == 1 && f.echo.state == SH_ECHO_IDLE);
    listen_run(&f, 300);
    tap(&f, 60, 150, 250);                            /* C E G, 400 ms apart */
    tap(&f, 64, 150, 250);
    tap(&f, 67, 150, 0);
    uint32_t released = clock_ms;
    listen_run(&f, 1200);
    CHECK("it waits for her pause: nothing yet after 1.2 s", nheard == 0 && f.echo.state == SH_ECHO_LISTEN);
    listen_run(&f, 300);
    CHECK("after the pause it breathes in, ring fading up", f.echo.state == SH_ECHO_WAIT && f.echo.glow > 0);
    listen_run(&f, 1000);
    CHECK("her shape waits while it answers: both showing", f.echo.state == SH_ECHO_PLAY && sh_active(&f) == 0x091);
    listen_run(&f, 1500);
    uint8_t nn[16];
    uint32_t tt[16];
    int k3 = ons(0, nn, tt);
    CHECK("it answers C E G, then C E G together (her notes spelled C major)", k3 == 6 && nn[0] == 60 && nn[1] == 64 && nn[2] == 67 &&
          nn[3] == 60 && nn[4] == 64 && nn[5] == 67 && tt[5] == tt[3] && tt[3] - tt[2] >= 350);
    CHECK("the answer knew the chord", f.echo.chord == SH_CH_MAJ);
    CHECK("about 1.6 s after her last key", tt[0] >= released + 1550 && tt[0] <= released + 1700);
    CHECK("400 ms apart, as she played", tt[1] - tt[0] >= 368 && tt[1] - tt[0] <= 432 && tt[2] - tt[1] >= 368 && tt[2] - tt[1] <= 432);
    CHECK("every note it starts, it ends", balanced());
    CHECK("done: idle, one answer, a copy", f.echo.state == SH_ECHO_IDLE && f.echo.answers == 1 && f.echo.variation == SH_VAR_SAME);
    CHECK("its notes sit on the inner ring", f.echo.level[0] > 0 && f.echo.level[4] > 0 && f.echo.level[7] > 0 && f.echo.level[2] == 0);
    {                                                 /* G's hollow point on the inner ring is lit, in G's hue */
        int32_t gx = 120 - 32, gy = 120 + 56;         /* G: 7 / 12 of a turn on the 64 px ring: (-0.5, +0.87) */
        int lit_g = 0;
        for (int y = gy - 4; y <= gy + 4; y++)
            for (int x = gx - 4; x <= gx + 4; x++)
                lit_g += (f.fb.px[y * SH_W + x] & 15u) && (f.fb.px[y * SH_W + x] >> 4) == sh_hue(7);
        CHECK("its G is drawn on the inner ring", lit_g > 4);
    }

    /* her key always wins */
    tap(&f, 62, 150, 250);
    tap(&f, 65, 150, 250);
    tap(&f, 69, 150, 250);
    tap(&f, 72, 150, 0);
    int before = nheard;
    while (ons(before, NULL, NULL) == 0 && clock_ms < 60000)
        listen_run(&f, 16);
    listen_run(&f, 100);                              /* its first note is sounding */
    int at_interrupt = nheard;
    sh_key(&f, key_of(55), 100);
    listen_run(&f, 16);
    CHECK("pressing a key stops it at once", f.echo.state == SH_ECHO_LISTEN && balanced() && nheard > at_interrupt);
    listen_run(&f, 120);
    sh_key(&f, key_of(55), 0);
    int after_interrupt = nheard;
    listen_run(&f, 1000);
    CHECK("and it plays nothing more of the old phrase", nheard == after_interrupt);
    listen_run(&f, 1500);
    int k1 = ons(after_interrupt, nn, NULL);
    CHECK("then it answers her new phrase: the one G", k1 == 1 && nn[0] == 55);

    /* answers 4 onward vary: an octave away, or home to her first note; never anything else */
    int varied = 0, homes = 0, octaves = 0;
    for (int round = 0; round < 14; round++) {
        int from = nheard;
        tap(&f, 60, 120, 200);
        tap(&f, 62, 120, 200);
        tap(&f, 64, 120, 200);
        tap(&f, 67, 120, 0);
        listen_run(&f, 3800);
        int kk = ons(from, nn, NULL);
        int v = f.echo.variation;
        int ok = kk == 4;
        if (v == SH_VAR_SAME)
            ok = ok && nn[0] == 60 && nn[1] == 62 && nn[2] == 64 && nn[3] == 67;
        if (v == SH_VAR_OCTAVE)
            ok = ok && nn[0] == 72 && nn[1] == 74 && nn[2] == 76 && nn[3] == 79, octaves++;
        if (v == SH_VAR_HOME)
            ok = ok && nn[0] == 60 && nn[1] == 62 && nn[2] == 64 && nn[3] % 12 == 0, homes++;
        CHECK("each answer is a copy, an octave up, or comes home", ok);
        if (f.echo.answers <= 4 && f.echo.answers >= 3 && round < 1)
            CHECK("the first answers are copies", v == SH_VAR_SAME);
        varied += v != SH_VAR_SAME;
    }
    CHECK("some answers vary, both ways", varied >= 3 && homes >= 1 && octaves >= 1);
    CHECK("still balanced", balanced());

    /* a long run: it answers her last 12 notes */
    {
        int from = nheard;
        for (int i = 0; i < 20; i++)
            tap(&f, 53 + i, 80, 120);
        listen_run(&f, 5500);
        int kk = ons(from, nn, NULL);
        CHECK("20 notes: it answers 12", kk == 12);
        int last12 = 1;
        for (int i = 0; i < kk && i < 12; i++)
            last12 &= nn[i] == 53 + 8 + i || nn[i] == 53 + 8 + i + 12 || nn[i] == 53 + 8 + i - 12 || i == 11;
        CHECK("the last 12, in order", last12);
    }

    /* a chord stays a chord */
    {
        int from = nheard;
        sh_key(&f, key_of(60), 100); sh_key(&f, key_of(64), 100); sh_key(&f, key_of(67), 100);
        listen_run(&f, 200);
        sh_key(&f, key_of(60), 0); sh_key(&f, key_of(64), 0); sh_key(&f, key_of(67), 0);
        listen_run(&f, 2600);
        int kk = ons(from, nn, tt);
        CHECK("a chord answered as a chord, once", kk == 3 && tt[2] - tt[0] <= 16);
    }

    /* off is off, and switching off mid-answer silences it */
    {
        tap(&f, 60, 100, 0);
        listen_run(&f, 1700);                        /* its note is sounding */
        sh_echo_set(&f, 0);
        listen_run(&f, 16);
        CHECK("switched off mid-answer: silent, balanced", f.echo.state == SH_ECHO_IDLE && balanced());
        int from = nheard;
        tap(&f, 62, 100, 3000);
        CHECK("off: no answer", nheard == from);
        sh_echo_set(&f, 1);
    }

    /* while it answers, its keys glow (softer than hers) */
    {
        tap(&f, 70, 600, 0);
        listen_run(&f, 1700);
        int last_on = -1;
        for (int i = 0; i < nheard; i++)
            if (heard[i].vel)
                last_on = heard[i].note;             /* (an octave away, maybe: its key, not hers) */
        uint8_t l = sh_led(&f, key_of(last_on));
        CHECK("its key glows while it plays", l >= 35 && l < 63);
        listen_run(&f, 2000);
    }
    CHECK("queue never jammed", f.out_r == f.out_w);

    /* ---- the friend ---- */
    {
        static sh_t q;
        sh_init(&q);
        run(&q, 600);
        uint8_t body = q.fb.px[120 * SH_W + 120];
        CHECK("it sits in the middle: an opaque neutral body", (body >> 4) == SH_NEUTRAL && (body & 15u) == 9u);
        int dark = 0;
        for (int y = 112; y < 122; y++)
            for (int x = 110; x < 131; x++)
                dark += (q.fb.px[y * SH_W + x] & 15u) <= 3u;
        CHECK("with two dark eyes", dark >= 6 && dark <= 30);

        int32_t top_lo = 0, top_hi = 0;
        sh_key(&q, key_of(53), 100);                  /* the lowest key: the biggest hop */
        for (int i = 0; i < 40; i++) { run(&q, 16); top_lo = q.friend.hop < top_lo ? q.friend.hop : top_lo; }
        sh_key(&q, key_of(53), 0);
        CHECK("a low note: it hops, and lands", top_lo < -10 * 256 && q.friend.hop == 0);
        run(&q, 600);
        sh_key(&q, key_of(79), 100);                  /* the highest: a small quick one */
        for (int i = 0; i < 40; i++) { run(&q, 16); top_hi = q.friend.hop < top_hi ? q.friend.hop : top_hi; }
        sh_key(&q, key_of(79), 0);
        CHECK("a high note: a smaller hop", top_hi < -3 * 256 && top_hi > top_lo / 2);
        CHECK("its cheeks take the note's colour", q.friend.cheek_slot == sh_hue(sh_pc(79)) && q.friend.cheek > 0);

        int squashed = 0;                             /* landing squashes it, and it recovers */
        sh_key(&q, key_of(55), 100);
        for (int i = 0; i < 60; i++) { run(&q, 16); squashed = q.friend.squash > 32767 / 10 ? 1 : squashed; }
        sh_key(&q, key_of(55), 0);
        run(&q, 800);
        CHECK("it squashes on landing and springs back", squashed && q.friend.squash < 32767 / 50);

        /* it sings the echo: on each note's point as the note sounds, then home; no trail behind it */
        run(&q, 3000);                                /* (the earlier hops were answered too: let that finish) */
        while (sh_poll(&q, &(uint8_t){ 0 }, &(uint8_t){ 0 }))
            ;
        nheard = 0;
        tap(&q, 60, 150, 250);
        tap(&q, 64, 150, 250);
        tap(&q, 67, 150, 0);
        nheard = 0;
        int on_time = 0, ons_n = 0, left_trail = 0, before_n = q.echo.answers;
        for (int i = 0; i < 300 && q.echo.answers == before_n; i++) {
            sh_frame(&q, 16);
            uint8_t n, v;
            while (sh_poll(&q, &n, &v))
                if (v) {
                    uint16_t a = (uint16_t)(sh_pc(n) * 65536u / 12u);
                    int32_t px = SH_CX + ((SH_R2 * sh_sin(a)) >> 15), py = SH_CY - ((SH_R2 * sh_cos(a)) >> 15);
                    int32_t dx = (q.friend.x - px) >> 8, dy = (q.friend.y - py) >> 8;
                    on_time += dx * dx + dy * dy <= 4;
                    ons_n++;
                }
            if (q.friend.mouth && (q.fb.px[120 * SH_W + 120] & 15u) == 9u && (q.fb.px[120 * SH_W + 120] >> 4) == SH_NEUTRAL)
                left_trail = 1;                       /* (its body left behind at home while it is out singing) */
        }
        CHECK("it is on each note's point as the note sounds (and on the root for the chord)", ons_n == 6 && on_time >= 4);
        CHECK("and leaves no copy of itself behind", !left_trail);
        run(&q, 700);
        CHECK("then it hops home", q.friend.x == SH_CX && q.friend.y == SH_CY && !q.friend.trip_len && q.friend.mouth == 0);

        /* her key mid-song sends it straight home */
        tap(&q, 62, 120, 200);
        tap(&q, 69, 120, 0);
        while (q.echo.state != SH_ECHO_PLAY)
            run(&q, 16);
        run(&q, 64);
        sh_key(&q, key_of(57), 100);
        run(&q, 16);
        CHECK("her key: it heads home at once", q.friend.trip_len && q.friend.tx == SH_CX && q.friend.ty == SH_CY && q.friend.mouth == 0);
        sh_key(&q, key_of(57), 0);
        run(&q, 400);
        CHECK("and is home", q.friend.x == SH_CX && q.friend.y == SH_CY);

        int blinked = 0;                              /* it blinks, now and then */
        for (int i = 0; i < 500; i++) { run(&q, 16); blinked |= q.friend.blink_t > 0; }
        CHECK("it blinks", blinked);
        run(&q, 40000);
        CHECK("a long quiet: it dozes", q.friend.asleep && q.friend.squash > 0);
        sh_key(&q, key_of(64), 100);
        run(&q, 300);
        sh_key(&q, key_of(64), 0);
        CHECK("a key wakes it", !q.friend.asleep);
        while (sh_poll(&q, &(uint8_t){ 0 }, &(uint8_t){ 0 }))
            ;
    }

    /* ---- what she sees: the note's letter, and a chord's moment ---- */
    {
        static sh_t c;
        sh_init(&c);
        sh_echo_set(&c, 0);
        run(&c, 300);
        sh_key(&c, key_of(60), 100);
        run(&c, 200);
        int letter = 0;                               /* C's letter, above its point at the top of the ring */
        for (int y = 2; y < 22; y++)
            for (int x = 110; x < 131; x++)
                letter += (c.fb.px[y * SH_W + x] >> 4) == sh_hue(0) && (c.fb.px[y * SH_W + x] & 15u) >= 6u;
        CHECK("a note's letter shows beside its point, in its colour", letter >= 12);
        sh_key(&c, key_of(60), 0);
        CHECK("one note is no chord", c.chords == 0);
        sh_key(&c, key_of(64), 100); run(&c, 200); sh_key(&c, key_of(64), 0);
        CHECK("two notes: still none", c.chords == 0);
        sh_key(&c, key_of(67), 100); run(&c, 120);
        CHECK("C, then E, then G: C major formed", c.chords == 1 && c.chord_kind == SH_CH_MAJ && c.chord_root == 0);
        CHECK("the friend is glad", c.friend.happy > 0);
        run(&c, 200);
        int sym = 0;                                  /* the symbol, above the friend */
        for (int y = 70; y < 92; y++)
            for (int x = 100; x < 141; x++)
                sym += (c.fb.px[y * SH_W + x] >> 4) == SH_NEUTRAL && (c.fb.px[y * SH_W + x] & 15u) >= 8u;
        CHECK("its symbol shows above the friend", sym >= 15 && c.chord_show == 32767);
        sh_key(&c, key_of(67), 0);
        run(&c, 600);
        CHECK("still the same chord as it lingers: no second moment", c.chords == 1);
        sh_key(&c, key_of(69), 100); run(&c, 100); sh_key(&c, key_of(69), 0);
        CHECK("adding A: A minor seventh, a new moment", c.chords == 2 && c.chord_kind == SH_CH_M7 && c.chord_root == 9);
        run(&c, SH_LINGER_MS + 600);
        CHECK("all faded: the symbol goes", c.chord_show == 0 && c.chord_set == 0);
        sh_key(&c, key_of(62), 100); sh_key(&c, key_of(65), 100); sh_key(&c, key_of(69), 100);
        run(&c, 100);
        CHECK("D F A together: D minor", c.chords == 3 && c.chord_kind == SH_CH_MIN && c.chord_root == 2);
        sh_all_up(&c);
        run(&c, SH_LINGER_MS + 600);
        sh_key(&c, key_of(62), 100); sh_key(&c, key_of(65), 100); sh_key(&c, key_of(69), 100);
        run(&c, 100);
        CHECK("made again after it faded: celebrated again", c.chords == 4);
        sh_all_up(&c);
    }

    /* ---- names, the map, numerals ---- */
    {
        char r[16];
        CHECK("solfege: Eb is Me, G is Sol", !strcmp(sh_note_label(3, SH_NAMES_SOLFEGE), "Me") && !strcmp(sh_note_label(7, SH_NAMES_SOLFEGE), "Sol"));
        CHECK("solfege chord: La minor is Lam", !strcmp(sh_chord_label(9, SH_CH_MIN, SH_NAMES_SOLFEGE, r, 16), "Lam"));
        for (uint32_t pc = 0; pc < 12; pc++)
            for (const char *c = sh_note_label(pc, SH_NAMES_SOLFEGE); *c; c++)
                CHECK("every solfege name is in the font", sh_font_has(*c));
        static const struct { uint32_t hr; int hk; uint32_t r; int k; const char *want; } R[] = {
            { 0, SH_CH_MAJ, 0, SH_CH_MAJ, "I" },   { 0, SH_CH_MAJ, 5, SH_CH_MAJ, "IV" },  { 0, SH_CH_MAJ, 7, SH_CH_7, "V7" },
            { 0, SH_CH_MAJ, 9, SH_CH_MIN, "vi" },  { 0, SH_CH_MAJ, 2, SH_CH_M7, "ii7" }, { 0, SH_CH_MAJ, 11, SH_CH_DIM, "vii^" },
            { 0, SH_CH_MAJ, 10, SH_CH_MAJ, "bVII" }, { 9, SH_CH_MIN, 0, SH_CH_MAJ, "III" }, { 9, SH_CH_MIN, 4, SH_CH_7, "V7" },
            { 9, SH_CH_MIN, 2, SH_CH_MIN, "iv" },
        };
        for (unsigned i = 0; i < sizeof R / sizeof R[0]; i++) {
            sh_roman(R[i].hr, R[i].hk, R[i].r, R[i].k, r, 16);
            if (strcmp(r, R[i].want))
                printf("  roman %u: got %s, want %s\n", i, r, R[i].want);
            CHECK("roman numeral", !strcmp(r, R[i].want));
            for (const char *c = r; *c; c++)
                CHECK("the font can write the numeral", sh_font_has(*c));
        }
        static sh_t m;
        sh_init(&m);
        sh_echo_set(&m, 0);
        run(&m, 300);
        int plain = lit(&m);
        sh_set_map(&m, 1);
        run(&m, 300);
        CHECK("the map adds the twelve names, faintly", lit(&m) > plain + 150);
        uint8_t v = 0;
        for (int y = 2; y < 22; y++)
            for (int x = 110; x < 131; x++)
                v = (m.fb.px[y * SH_W + x] & 15u) > v ? (m.fb.px[y * SH_W + x] & 15u) : v;
        CHECK("faint: C's name on the map is dim", v >= 4 && v <= 8);
        sh_key(&m, key_of(60), 100);
        run(&m, 120);
        v = 0;
        for (int y = 2; y < 22; y++)
            for (int x = 110; x < 131; x++)
                v = (m.fb.px[y * SH_W + x] & 15u) > v ? (m.fb.px[y * SH_W + x] & 15u) : v;
        CHECK("and lights when C sounds", v >= 10);
        sh_key(&m, key_of(60), 0);
    }

    /* ---- progressions ---- */
    {
        static sh_t p;
        char t[64];
        sh_init(&p);
        sh_echo_set(&p, 0);
        run(&p, 300);
        const int CEG[] = { 60, 64, 67 }, FAC[] = { 65, 69, 72 }, GBD[] = { 67, 71, 74 }, DFA[] = { 62, 65, 69 }, GBDF[] = { 67, 71, 74, 77 };
        #define STRUM(a, n) do { for (int i_ = 0; i_ < (n); i_++) { sh_key(&p, key_of((a)[i_]), 100); run(&p, 150); sh_key(&p, key_of((a)[i_]), 0); run(&p, 100); } } while (0)
        STRUM(CEG, 3);
        CHECK("C, strung: home", p.prog_n == 1 && p.home_root == 0 && p.chord_kind == SH_CH_MAJ);
        STRUM(FAC, 3);
        CHECK("then F, strung over C's lingering notes: found", p.prog_n == 2 && p.chord_root == 5 && p.chord_kind == SH_CH_MAJ);
        CHECK("C to F alone isn't heard as V-I: home stays C", p.homes == 0 && p.home_root == 0);
        CHECK("C's leftovers make way", p.level[4] <= 32767 / 5 && p.level[7] <= 32767 / 5);
        STRUM(GBD, 3);
        CHECK("then G", p.prog_n == 3 && p.chord_root == 7);
        CHECK("not home yet", p.homes == 0 && !strcmp(sh_prog_text(&p, t, 64), "I IV V"));
        STRUM(CEG, 3);
        CHECK("back to C: home, I-IV-V-I", p.homes == 1 && p.prog_name == SH_PROG_I_IV_V_I && !strcmp(sh_prog_name(&p), "I-IV-V-I"));
        CHECK("the numerals", !strcmp(sh_prog_text(&p, t, 64), "I IV V I"));
        CHECK("the friend's big cheer", p.friend.happy > 2000);
        run(&p, 200);
        int path = 0;                                 /* the path, inside the ring between C (top) and F (left) */
        for (int y = 40; y < 110; y++)
            for (int x = 40; x < 115; x++)
                path += (p.fb.px[y * SH_W + x] >> 4) == SH_NEUTRAL && (p.fb.px[y * SH_W + x] & 15u) >= 3u;
        CHECK("the progression's path is drawn", path >= 20);

        /* it carries on from home: C F G C F G C counts twice */
        STRUM(FAC, 3);
        CHECK("carrying on from home", p.prog_n == 2 && !strcmp(sh_prog_text(&p, t, 64), "I IV"));
        run(&p, SH_LINGER_MS + SH_PROG_QUIET_MS + 400);
        CHECK("a quiet ring ends the progression", p.prog_n == 0);

        /* ii-V-I: home is where the V resolves, not where it began */
        STRUM(DFA, 3);
        STRUM(GBDF, 4);
        STRUM(CEG, 3);
        CHECK("Dm G7 C: home is C, ii-V-I", p.homes == 2 && p.home_root == 0 && p.prog_name == SH_PROG_II_V_I &&
              !strcmp(sh_prog_text(&p, t, 64), "ii V7 I"));
        run(&p, SH_LINGER_MS + SH_PROG_QUIET_MS + 400);

        /* block chords, held: I V vi IV I, the pop progression */
        const int AM[] = { 69, 72, 76 };
        #define BLOCK(a) do { for (int i_ = 0; i_ < 3; i_++) sh_key(&p, key_of((a)[i_]), 100); run(&p, 300); for (int i_ = 0; i_ < 3; i_++) sh_key(&p, key_of((a)[i_]), 0); run(&p, 200); } while (0)
        BLOCK(CEG); BLOCK(GBD); BLOCK(AM); BLOCK(FAC);
        CHECK("I V vi IV, held", !strcmp(sh_prog_text(&p, t, 64), "I V vi IV") && p.homes == 2);
        BLOCK(CEG);
        CHECK("and home: named I-V-vi-IV", p.homes == 3 && p.prog_name == SH_PROG_POP);
        run(&p, SH_LINGER_MS + SH_PROG_QUIET_MS + 400);

        /* in solfege, the chord's name follows */
        sh_set_names(&p, SH_NAMES_SOLFEGE);
        BLOCK(AM);
        char sym[12];
        CHECK("solfege: La minor", !strcmp(sh_chord_label(p.chord_root, p.chord_kind, p.names, sym, 12), "Lam"));
        sh_all_up(&p);
        while (sh_poll(&p, &(uint8_t){ 0 }, &(uint8_t){ 0 }))
            ;
        #undef STRUM
        #undef BLOCK
    }

    /* ---- the staff ---- */
    {
        static sh_t w;
        sh_staff_item_t it[64];
        int k;
        sh_init(&w);
        sh_set_view(&w, SH_VIEW_STAFF);
        sh_echo_set(&w, 1);
        CHECK("tempo starts at 80", w.bpm == 80);
        run(&w, 300);
        int stafflines = 0;                           /* treble: five lines, 10 px apart, from y 86 to 126 */
        for (int l = 0; l < 5; l++)
            stafflines += (w.fb.px[(86 + l * 10) * SH_W + 150] & 15u) >= 3u;
        CHECK("the staff's five lines", stafflines == 5);
        CHECK("no ring on the staff", (w.fb.px[((SH_CY - SH_R) >> 8) * SH_W + (SH_CX >> 8)] & 15u) == 0u);

        #define TAP(n, ms, gap) do { sh_key(&w, key_of(n), 100); run(&w, (ms)); sh_key(&w, key_of(n), 0); run(&w, (gap)); } while (0)
        sh_key(&w, key_of(67), 100);
        run(&w, 200);
        k = sh_staff_layout(&w, it, 64);
        CHECK("a tap is a quarter", k == 1 && it[0].len == 2 && !it[0].rest && it[0].at == 0);
        run(&w, 1000);
        k = sh_staff_layout(&w, it, 64);
        CHECK("held: it grows to a half", k == 1 && it[0].len == 4);
        run(&w, 1000);
        k = sh_staff_layout(&w, it, 64);
        CHECK("then a dotted half", it[0].len == 6);
        run(&w, 900);
        k = sh_staff_layout(&w, it, 64);
        CHECK("then a whole", it[0].len == 8);
        run(&w, 3000);
        k = sh_staff_layout(&w, it, 64);
        CHECK("and no longer than a bar", k == 1 && it[0].len == 8);
        sh_key(&w, key_of(67), 0);
        run(&w, 120);
        TAP(64, 600, 150);                            /* quarter, legato */
        TAP(65, 600, 900);                            /* quarter, then a pause of about a beat */
        TAP(67, 1400, 100);                           /* a half, at beat 3: across the bar */
        k = sh_staff_layout(&w, it, 64);
        CHECK("whole, quarter, quarter, rest, then a half split and tied",
              k == 6 && it[1].at == 8 && it[1].len == 2 && it[2].len == 2 && it[3].rest && it[3].len == 2 &&
              it[3].at == 12 && it[4].at == 14 && it[4].len == 2 && it[5].tie && it[5].at == 16 && it[5].len == 2);
        CHECK("no echo while the staff is up", w.echo.state != SH_ECHO_WAIT && w.echo.state != SH_ECHO_PLAY);
        run(&w, 2500);
        uint8_t nn, vv;
        CHECK("and the friend plays nothing", !sh_poll(&w, &nn, &vv));

        /* the same playing at another tempo is written again */
        sh_set_tempo(&w, 160);
        k = sh_staff_layout(&w, it, 64);
        CHECK("at 160, the quarters are halves", it[1].len == 4 && it[0].len == 8);
        sh_set_tempo(&w, 1000);
        CHECK("tempo stays sensible", w.bpm == 200);
        sh_set_tempo(&w, 80);

        /* a chord: keys together are one stem, and named */
        run(&w, SH_STAFF_FRESH_MS + 500);
        sh_key(&w, key_of(60), 100);
        sh_key(&w, key_of(64), 100);
        run(&w, 16);
        sh_key(&w, key_of(67), 100);
        run(&w, 600);
        k = sh_staff_layout(&w, it, 64);
        CHECK("a long pause: a fresh page", k == 1 && it[0].at == 0);
        CHECK("three keys together: one chord", w.staff.n == 1 && w.staff.ev[0].n == 3 && w.staff.ev[0].note[0] == 60 &&
              w.staff.ev[0].note[2] == 67);
        CHECK("named C", w.staff.ev[0].chord_kind == SH_CH_MAJ && w.staff.ev[0].chord_root == 0);
        sh_all_up(&w);
        run(&w, 100);
        int top = 0;                                  /* its notes: E on the bottom line (y 126) in treble ... */
        for (int x = 55; x < 80; x++)
            top += (w.fb.px[126 * SH_W + x] >> 4) == sh_hue(4) && (w.fb.px[126 * SH_W + x] & 15u) >= 8u;
        CHECK("E sits on the bottom line", top >= 6);
        sh_set_clef(&w, SH_CLEF_BASS);
        run(&w, 100);
        top = 0;                                      /* ... and in the bass clef, four steps above the top line (138) */
        for (int x = 55; x < 80; x++)
            top += (w.fb.px[(138 - 20) * SH_W + x] >> 4) == sh_hue(4) && (w.fb.px[(138 - 20) * SH_W + x] & 15u) >= 8u;
        CHECK("and above the bass staff in the bass clef", top >= 6);
        sh_set_clef(&w, SH_CLEF_TREBLE);

        /* a long page keeps its place as old notes make room */
        for (int i = 0; i < SH_STAFF_MAX + 6; i++)
            TAP(60 + (i % 5), 600, 150);
        k = sh_staff_layout(&w, it, 64);
        CHECK("the page holds its newest notes", w.staff.n == SH_STAFF_MAX && k == SH_STAFF_MAX);
        CHECK("and the beats still count from the start", it[k - 1].at == 2 * (SH_STAFF_MAX + 6));
        CHECK("scrolled to the newest bars", w.staff.scroll > 100 * 256);

        /* the click: off by default; on, it starts with her first note and counts the bar */
        {
            static sh_t c;
            int got[64], ng = 0;
            sh_init(&c);
            sh_set_view(&c, SH_VIEW_STAFF);
            run(&c, 300);
            sh_key(&c, key_of(60), 100);
            run(&c, 16);
            CHECK("no click unless asked", sh_click(&c) == 0);
            sh_key(&c, key_of(60), 0);
            run(&c, SH_STAFF_FRESH_MS + 400);
            sh_set_click(&c, 1);
            sh_key(&c, key_of(60), 100);
            CHECK("her first note on a page: the bar's first click", sh_click(&c) == 2);
            for (int t = 0; t < 3000; t += 16) {      /* four beats at 80: 750 ms each */
                sh_frame(&c, 16);
                int k = sh_click(&c);
                if (k && ng < 64)
                    got[ng++] = k * 10000 + t;
                if (t == 400)
                    sh_key(&c, key_of(60), 0);
            }
            CHECK("then one a beat, the fourth a bar's first", ng == 4 && got[0] / 10000 == 1 && got[1] / 10000 == 1 &&
                  got[2] / 10000 == 1 && got[3] / 10000 == 2);
            CHECK("on the beat", ng == 4 && got[0] % 10000 >= 734 && got[0] % 10000 <= 750 && got[3] % 10000 >= 2984);
            sh_set_tempo(&c, 120);                    /* mid-beat: the count carries on, nothing extra */
            sh_frame(&c, 16);
            CHECK("a new tempo doesn't click by itself", sh_click(&c) == 0);
            ng = 0;
            for (int t = 0; t < 1100; t += 16) {
                sh_frame(&c, 16);
                ng += sh_click(&c) != 0;
            }
            CHECK("and clicks faster", ng == 2);
            sh_set_view(&c, SH_VIEW_RING);
            ng = 0;
            for (int t = 0; t < 1100; t += 16) {
                sh_frame(&c, 16);
                ng += sh_click(&c) != 0;
            }
            CHECK("no click on the ring", ng == 0);
            sh_set_view(&c, SH_VIEW_STAFF);
            run(&c, SH_STAFF_FRESH_MS);
            sh_click(&c);                             /* (a host takes each click as it comes) */
            ng = 0;
            for (int t = 0; t < 2000; t += 16) {
                sh_frame(&c, 16);
                ng += sh_click(&c) != 0;
            }
            CHECK("a long quiet: the click stops", ng == 0);
            sh_key(&c, key_of(64), 100);
            CHECK("and starts again with her", sh_click(&c) == 2);
            sh_set_click(&c, 0);
            ng = 0;
            for (int t = 0; t < 2000; t += 16) {
                sh_frame(&c, 16);
                ng += sh_click(&c) != 0;
            }
            CHECK("off is off", ng == 0);
        }

        /* back on the ring: the friend can answer again */
        sh_set_view(&w, SH_VIEW_RING);
        run(&w, 300);
        CHECK("the ring is back", (w.fb.px[((SH_CY - SH_R) >> 8) * SH_W + (SH_CX >> 8)] & 15u) >= 2u);
        #undef TAP
    }

    /* ---- games ---- */
    {
        static sh_t g;
        uint8_t nt[3], n, v, voice;
        sh_init(&g);
        sh_echo_set(&g, 0);
        run(&g, 200);

        /* chord keys: a whole chord from one key, in free play */
        sh_set_chord_keys(&g, 1);
        sh_key(&g, key_of(62), 100);
        CHECK("chord key D: D minor", sh_key_notes(&g, key_of(62), nt) == 3 && nt[0] == 62 && nt[1] == 65 && nt[2] == 69);
        run(&g, 100);
        CHECK("and it's on the ring as Dm", g.chord_kind == SH_CH_MIN && g.chord_root == 2);
        sh_key(&g, key_of(62), 0);
        sh_key(&g, key_of(58), 100);
        CHECK("B flat key: B flat major", sh_key_notes(&g, key_of(58), nt) == 3 && nt[0] == 58 && nt[1] == 62 && nt[2] == 65);
        sh_key(&g, key_of(58), 0);
        sh_key(&g, key_of(59), 100);
        CHECK("B: diminished", sh_key_notes(&g, key_of(59), nt) == 3 && nt[1] == 62 && nt[2] == 65);
        sh_key(&g, key_of(59), 0);
        sh_key(&g, key_of(65), 100);
        CHECK("from F4 up, keys are notes", sh_key_notes(&g, key_of(65), nt) == 1 && nt[0] == 65);
        sh_key(&g, key_of(65), 0);
        CHECK("the chord keys glow faintly", sh_led(&g, 3) >= 4 && sh_led(&g, 20) == 0);
        sh_set_chord_keys(&g, 0);
        run(&g, 4000);

        /* a song, any key: she sets the pace, the tune comes out right, the friend holds the chords */
        sh_set_game(&g, SH_GAME_SONG);
        sh_set_song(&g, 0);
        static const uint8_t TW[] = { 60, 60, 67, 67, 69, 69, 67, 65 };
        int tune_ok = 1, chord_c = 0, chord_f = 0, others = 0;
        for (int i = 0; i < 8; i++) {
            int k = (i * 7) % SH_KEYS;                /* all over the keys */
            sh_key(&g, k, 100);
            tune_ok &= sh_key_notes(&g, k, nt) == 1 && nt[0] == TW[i];
            run(&g, 150);
            sh_key(&g, k, 0);
            run(&g, 150);
            while (sh_poll_voice(&g, &n, &v, &voice)) {
                if (voice == SH_VOICE_CHORDS && v && (n == 48 || n == 52 || n == 55) && i == 0)
                    chord_c++;
                else if (voice == SH_VOICE_CHORDS && v && (n == 53 || n == 57 || n == 60) && i == 4)
                    chord_f++;
                else if (v && voice != SH_VOICE_CHORDS && voice < SH_VOICE_BASS)
                    others++;
            }
        }
        CHECK("any key plays Twinkle's tune", tune_ok);
        CHECK("the friend holds C, then F under it", chord_c == 3 && chord_f == 3 && others == 0);
        CHECK("eight notes in", g.play.pos == 8);
        sh_staff_item_t it[64];
        sh_set_view(&g, SH_VIEW_STAFF);
        int k = sh_staff_layout(&g, it, 64);
        CHECK("the staff shows the song, as written", k == 42 && it[6].len == 4 && it[7].at == 16);
        sh_set_view(&g, SH_VIEW_RING);
        for (int i = 8; i < 42; i++) {                /* to the end */
            sh_key(&g, 20, 100);
            run(&g, 100);
            sh_key(&g, 20, 0);
            run(&g, 100);
        }
        CHECK("the end: home, and the biggest cheer", g.play.songs_done == 1 && g.play.pos == 0 && g.home_t < 300u &&
              g.friend.happy > 2000);
        run(&g, 4000);
        while (sh_poll(&g, &n, &v))
            ;

        /* follow: only the glowing key moves the song on; other keys still sound */
        sh_set_level(&g, SH_LEVEL_FOLLOW);
        sh_set_song(&g, 1);                           /* Mary: E D C D */
        CHECK("follow: the next key glows", sh_led(&g, key_of(64)) >= 15 && sh_led(&g, key_of(62)) == 0);
        sh_key(&g, key_of(67), 100);
        CHECK("a wrong key sounds itself", sh_key_notes(&g, key_of(67), nt) == 1 && nt[0] == 67);
        sh_key(&g, key_of(67), 0);
        CHECK("and the song waits", g.play.pos == 0);
        sh_key(&g, key_of(76), 100);                  /* E, an octave up: near enough */
        sh_key(&g, key_of(76), 0);
        CHECK("the right note, any octave, moves it on", g.play.pos == 1);
        run(&g, 4000);

        /* her chords: the friend sings the tune to the next change, then waits for her */
        sh_set_part(&g, SH_PART_CHORDS);
        sh_set_song(&g, 0);
        while (sh_poll(&g, &n, &v))
            ;
        CHECK("chords: the C key glows", sh_led(&g, key_of(60)) >= 15);
        sh_key(&g, key_of(62), 100);                  /* D minor: not yet */
        sh_key(&g, key_of(62), 0);
        CHECK("a wrong chord: the friend waits", g.play.waiting == 1);
        sh_key(&g, key_of(60), 100);
        CHECK("the C key: C major", sh_key_notes(&g, key_of(60), nt) == 3 && nt[1] == 64);
        sh_key(&g, key_of(60), 0);
        int sung[8], ns = 0;
        for (int t = 0; t < 3600; t += 16) {
            sh_frame(&g, 16);
            while (sh_poll_voice(&g, &n, &v, &voice))
                if (voice == SH_VOICE_FRIEND && v && ns < 8)
                    sung[ns++] = n;
        }
        CHECK("the friend sings C C G G and waits for F", ns == 4 && sung[0] == 60 && sung[2] == 67 && sung[3] == 67 &&
              g.play.waiting && g.play.pos == 4);
        CHECK("the F key glows", sh_led(&g, key_of(53)) >= 15);
        sh_set_game(&g, SH_GAME_FREE);
        run(&g, 4000);
        while (sh_poll(&g, &n, &v))
            ;

        /* the shapes game: make the ghost, and the next one is it turned */
        sh_set_game(&g, SH_GAME_SHAPES);
        sh_set_level(&g, SH_LEVEL_FOLLOW);
        CHECK("shapes: a C major ghost", g.play.target.root == 0 && g.play.target.kind == SH_CH_MAJ);
        CHECK("its keys glow", sh_led(&g, key_of(60)) >= 15 && sh_led(&g, key_of(64)) >= 15 && sh_led(&g, key_of(67)) >= 15);
        sh_key(&g, key_of(64), 100); run(&g, 120); sh_key(&g, key_of(64), 0); run(&g, 120);
        sh_key(&g, key_of(67), 100); run(&g, 120); sh_key(&g, key_of(67), 0); run(&g, 120);
        CHECK("not yet", g.play.wins == 0);
        sh_key(&g, key_of(72), 100); run(&g, 120); sh_key(&g, key_of(72), 0);
        CHECK("E, G, then C: made, strung", g.play.wins == 1 && g.play.gone);
        run(&g, 1800);
        CHECK("then the next ghost: F", !g.play.gone && g.play.target.root == 5 && g.play.gpc[0] == 0 && g.play.gpc[1] == 5 &&
              g.play.gpc[2] == 9);
        run(&g, 1000);
        CHECK("its points glide there, the shared C staying", g.play.gang[0] == 0 && g.play.gang[2] == (uint16_t)(9u * 65536u / 12u));
        sh_set_level(&g, SH_LEVEL_ANY);
        sh_key(&g, 26, 100);                          /* any key: the ghost's chord */
        CHECK("any key: F major", sh_key_notes(&g, 26, nt) == 3 && nt[0] == 65 && nt[1] == 69 && nt[2] == 72);
        run(&g, 100);
        sh_key(&g, 26, 0);
        CHECK("made", g.play.wins == 2);
        CHECK("no echo while a game is on", g.echo.state == SH_ECHO_IDLE || !g.echo.on);
    }

    /* ---- play along ---- */
    {
        static sh_t a;
        int ot, cl, mi;
        uint8_t n, v;
        sh_init(&a);
        sh_set_game(&a, SH_GAME_ALONG);
        sh_set_song(&a, 0);                           /* Twinkle: C C G G A A G- */
        sh_set_level(&a, SH_LEVEL_FOLLOW);
        run(&a, 300);
        CHECK("play along: ready, the first key glowing", !a.play.started && sh_led(&a, key_of(60)) >= 15);
        int top = 0;                                  /* drawn as the staff, whatever the view */
        for (int l = 0; l < 5; l++)
            top += (a.fb.px[(86 + l * 10) * SH_W + 150] & 15u) >= 3u;
        CHECK("it's the staff", top == 5);
        sh_key(&a, key_of(72), 100);                  /* her first key starts it */
        sh_key(&a, key_of(72), 0);
        CHECK("started", a.play.started && a.play.pos == 0);
        run(&a, 3000);
        CHECK("waits for her: the song stops with C on the line", a.play.pt == 0 && a.play.pos == 0);
        sh_key(&a, key_of(67), 100);
        sh_key(&a, key_of(67), 0);
        CHECK("a wrong note: still waiting", a.play.pos == 0);
        sh_key(&a, key_of(60), 100);
        sh_key(&a, key_of(60), 0);
        CHECK("C: caught, and on it goes", a.play.pos == 1 && a.play.hit[0] == 1);
        run(&a, 400);
        CHECK("gliding to the next", a.play.pt > 0 && a.play.pt < 2 * 256);
        run(&a, 1000);
        CHECK("and waiting there", a.play.pt == 2 * 256);
        while (sh_poll(&a, &n, &v))
            ;

        /* keeps going: a bar's count-in, then steady; caught notes on time or close, the rest go by */
        sh_set_flow(&a, SH_FLOW_GO);
        sh_set_song(&a, 2);                           /* Hot Cross Buns: E D C- | E D C- | ... */
        sh_set_level(&a, SH_LEVEL_ANY);
        sh_key(&a, 0, 100);
        CHECK("start: the first count-in click", sh_click(&a) == 2);
        sh_key(&a, 0, 0);
        int clicks = 0;
        for (int t = 0; t < 2980; t += 16) {
            sh_frame(&a, 16);
            clicks += sh_click(&a) != 0;
        }
        CHECK("then three more, with the click setting off", clicks == 3);
        int leds[3];
        sh_frame(&a, 4);                              /* (the first E is due now) */
        sh_key(&a, 20, 100);                          /* any key, on time */
        sh_key(&a, 20, 0);
        CHECK("on time", a.play.hit[0] == 1);
        run(&a, 750 - 250);
        sh_key(&a, 3, 100);                           /* 250 ms early: close */
        sh_key(&a, 3, 0);
        CHECK("a little early: close", a.play.hit[1] == 2);
        leds[0] = sh_led(&a, key_of(60));             /* C is coming: its key brightens as it nears */
        run(&a, 400);
        leds[1] = sh_led(&a, key_of(60));
        CHECK("the coming note's key brightens as it nears", leds[1] > leds[0] && leds[0] >= 6);
        run(&a, 1000);                                /* let C go by */
        CHECK("let go by: missed", a.play.hit[2] == 3);
        sh_along_score(&a, &ot, &cl, &mi);
        CHECK("the score, for grown-ups", ot == 1 && cl == 1 && mi == 1);
        int chords = 0, voice_ok = 1;
        uint8_t vc;
        for (int t = 0; t < 30000 && a.play.songs_done < 1; t += 16) {
            sh_frame(&a, 16);
            while (sh_poll_voice(&a, &n, &v, &vc)) {
                chords += v && vc == SH_VOICE_CHORDS;
                voice_ok &= vc == SH_VOICE_CHORDS;
            }
        }
        CHECK("the friend's chords keep time without her (C G C G C, three notes each)", chords == 15 && voice_ok);
        CHECK("the end: everything else went by", a.play.songs_done == 1 && a.play.missed == 15 && !a.play.started);
        sh_set_tempo(&a, 120);
        sh_set_game(&a, SH_GAME_FREE);
    }

    /* ---- the band: right notes in a row add layers; a miss takes one away ---- */
    {
        static sh_t b;
        uint8_t n, v, voice;
        int streak;
        sh_init(&b);
        sh_set_game(&b, SH_GAME_SONG);
        sh_set_song(&b, 0);                           /* Twinkle */
        sh_set_level(&b, SH_LEVEL_ANY);
        run(&b, 200);
        int bass = 0, counter = 0, arp = 0, pad_after = 0, bass_lo = 1, counter_hi = 1;
        int layer_at[20];
        for (int i = 0; i < 20; i++) {
            sh_key(&b, 10, 100);
            run(&b, 200);
            sh_key(&b, 10, 0);
            run(&b, 360);                             /* (her pace: about 560 ms a quarter) */
            layer_at[i] = sh_band(&b, &streak);
            while (sh_poll_voice(&b, &n, &v, &voice)) {
                if (!v)
                    continue;
                bass += voice == SH_VOICE_BASS;
                bass_lo &= voice != SH_VOICE_BASS || (n >= 36 && n < 48 + 7);
                counter += voice == SH_VOICE_COUNTER;
                counter_hi &= voice != SH_VOICE_COUNTER || (n >= 69 && n <= 84);
                arp += voice == SH_VOICE_ARP;
                pad_after += voice == SH_VOICE_CHORDS && i >= 16;
            }
        }
        CHECK("no layers at first", layer_at[2] == 0);
        CHECK("four in a row: the bass", layer_at[3] == 1 && bass > 0 && bass_lo);
        CHECK("eight: the counter-melody, up above", layer_at[7] == 2 && counter > 0 && counter_hi);
        CHECK("sixteen: broken chords, in place of the held ones", layer_at[15] == 3 && arp > 0 && pad_after == 0);
        CHECK("the band keeps her pace", b.play.brate > 220u && b.play.brate < 340u);
        int ok = 1;                                   /* the counter-melody: chord tones, above the tune, smooth */
        for (int h = 0; h < 24; h++) {
            int d = sh_play_descant(&b, h);
            ok &= d >= 69 && d <= 84;
            if (h)
                ok &= abs(d - sh_play_descant(&b, h - 1)) <= 7;
        }
        CHECK("the counter-melody stays above and moves by small steps", ok);

        /* follow: a wrong note takes a layer away, but mashing only takes one a beat */
        sh_set_level(&b, SH_LEVEL_FOLLOW);
        sh_set_song(&b, 1);                           /* Mary: E D C D E E E- D D D- */
        static const int MARY[] = { 64, 62, 60, 62, 64, 64, 64, 62, 62, 62 };
        for (int i = 0; i < 9; i++) {
            sh_key(&b, key_of(MARY[i]), 100);
            run(&b, 150);
            sh_key(&b, key_of(MARY[i]), 0);
            run(&b, 250);
        }
        int before = sh_band(&b, &streak);
        sh_key(&b, key_of(77), 100);
        sh_key(&b, key_of(77), 0);
        sh_key(&b, key_of(79), 100);
        sh_key(&b, key_of(79), 0);
        CHECK("eight right, then a wrong note: one layer back", before == 2 && sh_band(&b, &streak) == 1 && streak == 4);
        run(&b, 700);
        sh_key(&b, key_of(77), 100);
        sh_key(&b, key_of(77), 0);
        CHECK("another later: another layer", sh_band(&b, &streak) == 0);
        while (sh_poll(&b, &n, &v))
            ;
        sh_set_game(&b, SH_GAME_FREE);
    }

    /* ---- keys & feelings ---- */
    {
        static sh_t k;
        uint8_t nt[3], n, v, voice;
        sh_init(&k);
        sh_set_game(&k, SH_GAME_KEYS);
        sh_set_home(&k, 7);                           /* G major */
        sh_set_mood(&k, SH_MOOD_HAPPY);
        sh_set_chord_keys(&k, 0);
        run(&k, 600);
        sh_key(&k, key_of(65), 100);                  /* F: not in G major */
        CHECK("G major: F snaps to F sharp", sh_key_notes(&k, key_of(65), nt) == 1 && nt[0] == 66);
        sh_key(&k, key_of(65), 0);
        sh_key(&k, key_of(67), 100);
        CHECK("G stays G", sh_key_notes(&k, key_of(67), nt) == 1 && nt[0] == 67);
        sh_key(&k, key_of(67), 0);
        run(&k, 700);                                 /* (her keys' own glow gone) */
        CHECK("the LEDs show the key: F sharp lit, F not, home brightest", sh_led(&k, key_of(66)) >= 6 && sh_led(&k, key_of(65)) == 0 &&
              sh_led(&k, key_of(55)) >= 16);
        CHECK("the ring: F sharp in, F out", k.play.scale_lv[6] == 32767 && k.play.scale_lv[5] == 0);
        sh_set_home(&k, 0);                           /* to C: one note moves */
        run(&k, 200);
        CHECK("to C: F sharp fades, F comes in, the rest stay", k.play.scale_lv[6] > 0 && k.play.scale_lv[6] < 32767 &&
              k.play.scale_lv[5] > 0 && k.play.scale_lv[7] == 32767);
        sh_set_chord_keys(&k, 1);
        sh_set_home(&k, 7);
        sh_key(&k, key_of(60), 100);
        CHECK("chord keys in G: C plays C major (IV)", sh_key_notes(&k, key_of(60), nt) == 3 && nt[0] == 60 && nt[1] == 64 && nt[2] == 67);
        sh_key(&k, key_of(60), 0);
        sh_key(&k, key_of(53), 100);
        CHECK("and F plays F sharp diminished (vii)", sh_key_notes(&k, key_of(53), nt) == 3 && nt[0] == 54 && nt[1] == 57 && nt[2] == 60);
        sh_key(&k, key_of(53), 0);
        sh_set_chord_keys(&k, 0);
        run(&k, 17000);                               /* (the band stops when she's quiet) */
        CHECK("quiet: the band stops", !k.play.jam_on);
        while (sh_poll(&k, &n, &v))
            ;

        /* each feeling's band plays its own chords: Playful in C is C, B flat, F, C */
        sh_set_home(&k, 0);
        sh_set_mood(&k, SH_MOOD_PLAYFUL);
        CHECK("the friend acts the feeling", k.friend.mood == SH_MOOD_PLAYFUL + 1);
        int roots[8], nr = 0;
        for (int t = 0; t < 12500; t += 16) {
            if (t % 2000 == 0) {                      /* (she keeps playing) */
                sh_key(&k, key_of(72), 100);
                sh_key(&k, key_of(72), 0);
            }
            sh_frame(&k, 16);
            while (sh_poll_voice(&k, &n, &v, &voice))
                if (voice == SH_VOICE_BASS && v && nr < 8 && (nr == 0 || roots[nr - 1] != n % 12) && (n % 12 == 0 || n % 12 == 10 || n % 12 == 5))
                    roots[nr++] = n % 12;
        }
        CHECK("Playful: C, B flat, F, C", nr >= 4 && roots[0] == 0 && roots[1] == 10 && roots[2] == 5 && roots[3] == 0);
        sh_set_mood(&k, SH_MOOD_DREAMY);
        sh_key(&k, key_of(66), 100);
        CHECK("Dreamy (Lydian): F sharp is in", sh_key_notes(&k, key_of(66), nt) == 1 && nt[0] == 66);
        sh_key(&k, key_of(66), 0);
        sh_set_mood(&k, SH_MOOD_TENDER);
        sh_set_home(&k, 9);
        CHECK("A, tender: A minor", sh_play_home_kind(&k) == SH_CH_MIN && !strcmp(sh_mood_scale(SH_MOOD_TENDER), "minor"));
        sh_set_game(&k, SH_GAME_FREE);
        CHECK("free play: the friend is itself again", k.friend.mood == 0);
    }

    /* ---- goodnight ---- */
    {
        static sh_t g;
        uint8_t nt[3], n, v, voice;
        sh_init(&g);
        sh_set_game(&g, SH_GAME_NIGHT);
        int sung[8], ns = 0, t_first = -1, t_third = -1;
        for (int t = 0; t < 4600; t += 16) {
            sh_frame(&g, 16);
            while (sh_poll_voice(&g, &n, &v, &voice))
                if (voice == SH_VOICE_FRIEND && v && ns < 8) {
                    if (ns == 0)
                        t_first = t;
                    if (ns == 2)
                        t_third = t;
                    sung[ns++] = n;
                }
        }
        CHECK("the lullaby: E E G E E G", ns >= 6 && sung[0] == 64 && sung[1] == 64 && sung[2] == 67 && sung[3] == 64 &&
              sung[4] == 64 && sung[5] == 67);
        CHECK("slowly: E E is two eighths at 66", t_third - t_first >= 880 && t_third - t_first <= 940);
        sh_key(&g, key_of(65), 100);                  /* F: not in the five-note scale */
        CHECK("her keys fit: F becomes E", sh_key_notes(&g, key_of(65), nt) == 1 && nt[0] == 64);
        sh_key(&g, key_of(65), 0);
        int bl0 = sh_backlight(&g);
        for (int t = 0; t < 300000 && !g.play.night_done; t += 16) {
            sh_frame(&g, 16);
            while (sh_poll(&g, &n, &v))
                ;
        }
        CHECK("four times round, then quiet", g.play.night_done && g.play.night_pass == 4);
        run(&g, 3000);
        CHECK("the ring asleep, and the friend", g.calm < 32767 / 3 && g.friend.asleep);
        CHECK("the screen dims", bl0 > 200 && sh_backlight(&g) < 120);
        sh_key(&g, key_of(72), 100);
        run(&g, 500);
        sh_key(&g, key_of(72), 0);
        CHECK("a key doesn't wake it", g.calm < 32767 / 3);
        int quiet = 1;
        for (int t = 0; t < 5000; t += 16) {
            sh_frame(&g, 16);
            while (sh_poll_voice(&g, &n, &v, &voice))
                quiet &= !v;
        }
        CHECK("and the friend stays quiet", quiet);
        sh_set_game(&g, SH_GAME_FREE);
        CHECK("the screen comes back", sh_backlight(&g) == 255);
    }

    /* ---- songs as shapes: her sky ---- */
    {
        static sh_t y;
        sh_init(&y);
        sh_echo_set(&y, 0);
        sh_set_game(&y, SH_GAME_SONG);
        sh_set_song(&y, 2);                           /* Hot Cross Buns */
        for (int i = 0; i < 17; i++) {
            sh_key(&y, 10, 100);
            run(&y, 80);
            sh_key(&y, 10, 0);
            run(&y, 80);
        }
        CHECK("a song finished: a star for it", sh_sky(&y, 2) == 1 && sh_sky(&y, 0) == 0);
        uint8_t pcs[64];
        int np = sh_play_song_path(2, pcs, 64);
        CHECK("its shape: E D C, D E D C...", np >= 5 && pcs[0] == 4 && pcs[1] == 2 && pcs[2] == 0);
        sh_set_game(&y, SH_GAME_FREE);
        sh_sky_set(&y, 0, 3);
        run(&y, 1000);
        CHECK("awake: no sky", y.play.sky_lv == 0);
        run(&y, 32000);                               /* asleep */
        int lit = 0;                                  /* the corner where Twinkle's stars are */
        for (int yy = 12; yy < 50; yy++)
            for (int x = 12; x < 50; x++)
                lit += (y.fb.px[yy * SH_W + x] & 15u) >= 3u;
        CHECK("asleep: her sky shows", y.play.sky_lv == 32767 && lit >= 6);
    }

    /* ---- the guide: the key to play is always the brightest, even when she mashes ---- */
    {
        static sh_t q;
        sh_init(&q);
        sh_set_game(&q, SH_GAME_SONG);
        sh_set_song(&q, 0);
        sh_set_level(&q, SH_LEVEL_FOLLOW);
        run(&q, 300);
        for (int k = 0; k < SH_KEYS; k += 2)          /* a handful of wrong keys, all at once */
            if (k != key_of(60))
                sh_key(&q, k, 100);
        run(&q, 50);
        int brightest = 1, others = 0;
        for (int k = 0; k < SH_KEYS; k++) {
            if (k == key_of(60))
                continue;
            others = sh_led(&q, k) > others ? sh_led(&q, k) : others;
        }
        brightest = sh_led(&q, key_of(60)) >= 44 && others <= 20;
        CHECK("mashing: the guide key stays the brightest by far", brightest && sh_guide(&q, key_of(60)) && !sh_guide(&q, 0));
        sh_all_up(&q);
        sh_set_level(&q, SH_LEVEL_ANY);
        CHECK("any key: it still shows where the note lives", sh_led(&q, key_of(60)) >= 44);
        sh_set_game(&q, SH_GAME_ALONG);
        sh_set_flow(&q, SH_FLOW_GO);
        sh_key(&q, 20, 100);
        sh_key(&q, 20, 0);
        run(&q, 200);
        CHECK("keeps going: lit as soon as it's next", sh_led(&q, key_of(60)) >= 30);
        sh_set_game(&q, SH_GAME_FREE);
        sh_key(&q, key_of(60), 100);
        run(&q, 50);
        CHECK("free play: no guide, octaves glow as before", !sh_guide(&q, key_of(60)) && sh_led(&q, key_of(72)) > 0);
        sh_key(&q, key_of(60), 0);
    }

    /* the same input draws the same frames */
    static sh_t a, z;
    sh_init(&a);
    sh_init(&z);
    for (int i = 0; i < 2; i++) {
        sh_t *p = i ? &z : &a;
        sh_key(p, key_of(57), 90); run(p, 300); sh_key(p, key_of(57), 0);
        sh_key(p, key_of(61), 90); run(p, 300); sh_key(p, key_of(61), 0);
        sh_key(p, key_of(64), 90); run(p, 300); sh_turn(p, 3); run(p, 500); sh_key(p, key_of(64), 0);
    }
    CHECK("deterministic", fb_hash(&a) == fb_hash(&z));
    printf("golden %08x\n", fb_hash(&a));

    /* themes: the same indexed screen in other colours */
    {
        uint8_t p[3], q[3], g[3];
        int same = 1;
        for (uint32_t i = 0; i < 256u; i++) {
            sh_palette_rgb(i, p);
            sh_theme_rgb(SH_THEME_SLATE, i, (int)(i % 240u), (int)(i % 7u), 0, q);
            same &= p[0] == q[0] && p[1] == q[1] && p[2] == q[2];
        }
        CHECK("theme: Slate is the palette as it was", same);
        CHECK("theme: names", sh_theme_name(SH_THEME_STARDUST)[0] == 'S' && sh_theme_name(99)[0] == 0);
        int ground = 1, lime = 1, sleek_dark = 1;
        for (int th = 0; th < SH_THEME_COUNT; th++)
            for (int y = 0; y < SH_H; y += 7)
                for (int x = 0; x < SH_W; x += 5) {
                    sh_theme_bg(th, x, y, 1234, g);
                    sh_theme_rgb(th, 0x40, x, y, 1234, q);        /* intensity 0: the ground, whatever the slot */
                    ground &= q[0] == g[0] && q[1] == g[1] && q[2] == g[2];
                }
        sh_theme_rgb(SH_THEME_MINIMAL, 0x3F, 10, 10, 0, q);       /* a note at full: lime */
        lime &= q[0] == 212 && q[1] == 255 && q[2] == 58;
        sh_theme_rgb(SH_THEME_MINIMAL, 0x38, 10, 10, 0, q);       /* fading: grey, not lime */
        lime &= q[0] == q[1] && q[1] == q[2];
        sh_theme_rgb(SH_THEME_MINIMAL, 0xCF, 10, 10, 0, q);       /* the neutral never turns lime */
        lime &= q[0] == q[1];
        for (uint32_t slot = 0; slot <= 12u; slot++) {             /* Sleek: inks darker than the porcelain */
            sh_theme_ink(SH_THEME_SLEEK, slot, q);
            sleek_dark &= q[0] + q[1] + q[2] < 3 * 200;
        }
        CHECK("theme: intensity 0 is the ground in every theme, painted grounds too", ground);
        CHECK("theme: Minimal's notes are lime only while they sound", lime);
        CHECK("theme: a light ground gets darker inks", sleek_dark);
        sh_theme_bg(SH_THEME_STARDUST, 14, 58, 650, p);           /* a sparkle at its brightest .. */
        sh_theme_bg(SH_THEME_STARDUST, 14, 58, 1950, q);          /* .. and dark */
        CHECK("theme: Stardust's sparkles twinkle", p[2] > q[2] + 60);
        sh_theme_bg(SH_THEME_VAPORWAVE, 120, 140, 0, p);          /* the sun */
        sh_theme_bg(SH_THEME_VAPORWAVE, 120, 20, 0, q);           /* the sky above it */
        CHECK("theme: Vaporwave's sun is warmer than its sky", p[0] > q[0] + 60);

        static sh_t t;
        sh_init(&t);
        sh_echo_set(&t, 0);
        run(&t, 1000);
        sh_set_theme(&t, SH_THEME_IMPRESSIONIST);
        sh_frame(&t, 16);
        CHECK("theme: a new theme pushes every row", t.rows == SH_H);
        run(&t, 1000);
        sh_set_theme(&t, SH_THEME_STARDUST);
        run(&t, 20);
        int quiet = 1 << 30;
        for (int i = 0; i < 20; i++) {                             /* nothing moving: only the sparkles' rows */
            run(&t, 20);
            quiet = t.rows < quiet ? t.rows : quiet;
        }
        CHECK("theme: Stardust pushes its sparkle rows now and then, no more", quiet <= 40);
        uint16_t row[SH_W];
        sh_set_theme(&t, SH_THEME_SLEEK);
        sh_theme_row565(&t, 0, row);
        CHECK("theme: a row in RGB565 (Sleek's porcelain)", row[0] == (uint16_t)(((236 >> 3) << 11) | ((235 >> 2) << 5) | (230 >> 3)));
        sh_set_theme(&t, 42);
        CHECK("theme: an unknown theme is Slate", t.theme == SH_THEME_SLATE);
    }
    printf("sizeof(sh_t) %u bytes\n", (unsigned)sizeof(sh_t));

    if (fails)
        printf("%d of %d checks FAILED\n", fails, checks);
    else
        printf("all %d checks ok\n", checks);
    return fails != 0;
}
