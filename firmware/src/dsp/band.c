/* SPDX-License-Identifier: GPL-3.0-only */
/* The band (band.h): FoMni's harp, chord and bass voices (dsp/omni.c, Copyright (C) 2026 Charles Vestal, GPL-3.0-only;
 * the waves and envelopes after Jan125's Chordian, CC0), taken off the strum plate and the chord buttons so any note can
 * play: Shapes decides the notes, the band only sounds them. */
#include "band.h"
#include "fastmath.h"
#include "band_waves.h"
#include "band_click.h"

#define SR 44100.0f
#define BARRIER() __asm__ volatile("" ::: "memory")

volatile uint32_t band_dropped;
volatile uint8_t band_sounding;

/* ---- commands: a single-producer ring, drained at the start of each chunk */
enum { C_LEVEL, C_REVERB, C_PLUCK, C_RELEASE, C_CHON, C_CHOFF, C_BSON, C_BSOFF, C_CLICK, C_PANIC };
#define QN 64u
static uint32_t q[QN];
static volatile uint32_t q_w, q_r;
static void post(uint32_t c, uint32_t a, uint32_t b)
{
    if (q_w - q_r >= QN) {
        band_dropped++;
        return;
    }
    q[q_w % QN] = c << 24 | (a & 0xFFFu) << 12 | (b & 0xFFFu);
    BARRIER();
    q_w++;
}
void band_level(int which, int v) { post(C_LEVEL, (uint32_t)which, (uint32_t)v); }
void band_reverb(int v) { post(C_REVERB, (uint32_t)v, 0); }
void band_pluck(int kind, int note, int vel) { post(C_PLUCK, (uint32_t)(kind << 7 | (note & 127)), (uint32_t)vel); }
void band_release(int note) { post(C_RELEASE, (uint32_t)note, 0); }
void band_chord_on(int note, int vel) { post(C_CHON, (uint32_t)note, (uint32_t)vel); }
void band_chord_off(int note) { post(C_CHOFF, (uint32_t)note, 0); }
void band_bass_on(int note, int vel) { post(C_BSON, (uint32_t)note, (uint32_t)vel); }
void band_bass_off(int note) { post(C_BSOFF, (uint32_t)note, 0); }
void band_click(int accent) { post(C_CLICK, (uint32_t)(accent != 0), 0); }
void band_panic(void) { post(C_PANIC, 0, 0); }

/* ---- shared */
static float lvl[BL_N] = {0.6f, 0.5f, 0.6f, 0.4f}, rsend = 0.12f;
static float sin3[360];                            /* Chordian's shimmer shape: |sin|^0.6 */
static float shim_ph;

static float note_inc(int n) { return 440.0f * fm_exp2f((float)(n - 69) * (1.0f / 12.0f)) * (100.0f / SR); }
static inline float wave(const float *w, float pos)
{
    int i = (int)pos;
    float f = pos - (float)i, a = w[i], b = w[i + 1 < 100 ? i + 1 : 0];
    return a + (b - a) * f;
}
static inline float adv(float pos, float inc)
{
    pos += inc;
    while (pos >= 100.0f)
        pos -= 100.0f;
    return pos;
}
static float pan_of(int note) { return fm_clampf((float)(note - 66) * (1.0f / 30.0f), -0.8f, 0.8f); }   /* low left */

/* ---- strings (omni.c str_t): a pluck sets the level to 1, it decays by itself; release makes it decay faster */
typedef struct {
    float pos, inc, v, g, y1, y2, k, c, m, modamt, amp, gl, gr, rate;
    uint16_t shim_off;
    uint8_t on, note, kind;
    uint32_t age;
} str_t;
static str_t str[BAND_NSTR];
static uint32_t age_now;
static const float KIND_AMP[BK_N] = {1.0f, 0.55f, 0.45f};   /* the friend leads; the counter-melody and arpeggio sit back */
static const float KIND_SHIM[BK_N] = {0.35f, 0.0f, 1.0f};   /* the friend shimmers a little, the arpeggio most */

static void pluck(int kind, int n, int vel)
{
    str_t *v = 0;
    int i;
    for (i = 0; i < BAND_NSTR && !v; i++)          /* the same note again: that string */
        if (str[i].on && str[i].note == n)
            v = &str[i];
    for (i = 0; i < BAND_NSTR && !v; i++)          /* else a free one */
        if (!str[i].on)
            v = &str[i];
    if (!v) {                                      /* else the quietest */
        v = &str[0];
        for (i = 1; i < BAND_NSTR; i++)
            if (str[i].v < v->v)
                v = &str[i];
    }
    if (!v->on) {
        v->y1 = v->y2 = 0.0f;
        v->g = 0.0f;
    }
    {
        float u = fm_exp2f((float)(n - 69) * (1.0f / 12.0f)), base = fm_maxf(((18.0f - u) / 18.0f) * 0.31f + 0.34f, 0.05f);
        float p = pan_of(n), a = (p + 1.0f) * (FM_PI / 4.0f);
        v->note = (uint8_t)n;
        v->inc = note_inc(n);
        v->k = fm_powf(base, 2.85f);
        v->gl = fm_cosf(a);
        v->gr = fm_sinf(a);
    }
    v->kind = (uint8_t)kind;
    v->on = 1;
    v->v = 1.0f;
    v->rate = 1.0f;
    v->amp = KIND_AMP[kind] * (0.35f + 0.65f * (float)vel * (1.0f / 127.0f));
    v->modamt = KIND_SHIM[kind];
    v->shim_off = (uint16_t)((n * 27) % 360);
    v->age = ++age_now;
}

static void release(int n)
{
    int i;
    for (i = 0; i < BAND_NSTR; i++)
        if (str[i].on && str[i].note == n)
            str[i].rate = 6.0f;
}

static void render_strings(uint32_t n, float *l, float *r, float *send)
{
    const float sus = (1.0f / SR) / (0.366f + 2.734f * 0.55f), g0 = lvl[BL_STRINGS] * 0.42f / 0.55f;
    int s;
    for (s = 0; s < BAND_NSTR; s++) {
        str_t *v = &str[s];
        float pos = v->pos, y1 = v->y1, y2 = v->y2, e = v->v, g = v->g, c = v->c, m = v->m;
        const float inc = v->inc, gl = v->gl * v->amp * g0, gr = v->gr * v->amp * g0, rate = sus * v->rate;
        uint32_t j;
        if (!v->on)
            continue;
        for (j = 0; j < n; j++) {
            float x1, x2, o;
            if (!(j & 15u)) {                      /* every 16 samples: the filter and the shimmer */
                float c96 = (0.15f + 0.85f * e) * v->k;
                int ph = (int)shim_ph + v->shim_off;
                c = 1.0f - fm_exp2f(2.1768707f * fm_log2f(1.0f - c96));
                m = (0.61f + 0.61f * sin3[ph % 360]) * v->modamt;
            }
            x1 = wave(BW_HARP_BASE, pos) + wave(BW_HARP_MOD, pos) * m;
            x2 = wave(BW_HARP, pos);
            y1 += c * (x1 - y1);
            y2 += c * (x2 - y2);
            g += 0.05f * (e - g);
            o = (y1 * 0.6f + y2 * 0.4f) * g;
            l[j] += o * gl;
            r[j] += o * gr;
            send[j] += o * (gl + gr) * 0.5f * rsend;
            pos = adv(pos, inc);
            e -= rate * (0.34f + 8.5f * e * e * e);
            if (e <= 0.0f) {
                e = 0.0f;
                if (g < 1e-4f) {
                    v->on = 0;
                    break;
                }
            }
        }
        v->pos = pos;
        v->y1 = fm_flush(y1);
        v->y2 = fm_flush(y2);
        v->v = e;
        v->g = g;
        v->c = c;
        v->m = m;
    }
    shim_ph += 4.0f * 360.0f * (float)n / SR;       /* the shimmer, ~4 Hz */
    while (shim_ph >= 360.0f)
        shim_ph -= 360.0f;
}

/* ---- chord and bass (omni.c cv_t and env_step): attack to 1, decay to 0.95 and hold, release */
enum { E_OFF, E_DEC, E_SUS, E_REL };
typedef struct {
    float pos, inc, v, g, amp;
    uint8_t st, note;
} cv_t;
static cv_t chv[BAND_NCHORD], bsv;

static void cv_on(cv_t *v, int n, int vel)
{
    v->note = (uint8_t)n;
    v->inc = note_inc(n);
    v->v = 1.0f;
    v->st = E_DEC;
    v->amp = 0.35f + 0.65f * (float)vel * (1.0f / 127.0f);
}
static void chord_on(int n, int vel)
{
    cv_t *v = 0;
    int i;
    for (i = 0; i < BAND_NCHORD && !v; i++)
        if (chv[i].st != E_OFF && chv[i].note == n)
            v = &chv[i];
    for (i = 0; i < BAND_NCHORD && !v; i++)
        if (chv[i].st == E_OFF || chv[i].st == E_REL)
            v = &chv[i];
    if (!v)
        v = &chv[0];
    cv_on(v, n, vel);
}
static void chord_off(int n)
{
    int i;
    for (i = 0; i < BAND_NCHORD; i++)
        if (chv[i].st != E_OFF && chv[i].st != E_REL && chv[i].note == n)
            chv[i].st = E_REL;
}

static float env_step(cv_t *v, int bass)
{
    switch (v->st) {
    case E_DEC:
        v->v -= (1.0f / SR) / (bass ? 1.222f : 0.333f);
        if (v->v <= 0.95f) {
            v->v = 0.95f;
            v->st = E_SUS;
        }
        break;
    case E_REL:
        v->v -= bass ? (1.0f / SR) / 0.333f * (0.5f + v->v) : (1.0f / SR) / 0.25f;
        break;
    default:
        break;
    }
    if (v->v <= 0.0f) {
        v->v = 0.0f;
        if (v->g < 1e-4f)
            v->st = E_OFF;
    }
    return v->v;
}

static void render_chord(uint32_t n, float *l, float *r, float *send)
{
    const float gc = 0.4f * lvl[BL_CHORD] * 0.7071f * 0.42f / 0.55f, gb = lvl[BL_BASS] * 0.7071f * 0.42f / 0.55f;
    int i;
    uint32_t j;
    for (i = 0; i < BAND_NCHORD; i++) {
        cv_t *v = &chv[i];
        for (j = 0; j < n && v->st != E_OFF; j++) {
            float e = env_step(v, 0), o;
            v->g += 0.05f * (e - v->g);
            o = wave(BW_CHORD, v->pos) * v->g * gc * v->amp;
            l[j] += o;
            r[j] += o;
            send[j] += o * rsend * 0.25f;
            v->pos = adv(v->pos, v->inc);
        }
    }
    if (bsv.st != E_OFF) {
        cv_t *v = &bsv;
        for (j = 0; j < n && v->st != E_OFF; j++) {
            float e = env_step(v, 1), o;
            v->g += 0.05f * (e - v->g);
            o = (wave(BW_BASS_BASE, v->pos) + wave(BW_BASS_MOD, v->pos) * (1.0f - e * e)) * v->g * gb * v->amp;
            l[j] += o;
            r[j] += o;
            v->pos = adv(v->pos, v->inc);
        }
    }
}

/* ---- the click */
static uint32_t click_pos = sizeof BAND_CLICK / 2u;
static float click_g;
static void render_click(uint32_t n, float *l, float *r)
{
    const uint32_t len = sizeof BAND_CLICK / 2u;
    const float g = lvl[BL_CLICK] * click_g * (1.0f / 32768.0f) * 0.7071f * 0.42f / 0.55f;
    uint32_t j;
    for (j = 0; j < n && click_pos < len; j++) {
        float o = (float)BAND_CLICK[click_pos++] * g;
        l[j] += o;
        r[j] += o;
    }
}

static void quiet(void)
{
    int i;
    for (i = 0; i < BAND_NSTR; i++)
        str[i].on = 0;
    for (i = 0; i < BAND_NCHORD; i++)
        chv[i].st = E_OFF;
    bsv.st = E_OFF;
    click_pos = sizeof BAND_CLICK / 2u;
}

void band_init(void)
{
    int i;
    for (i = 0; i < 360; i++) {
        float s = fm_sinf((float)(i + 125) * (FM_PI / 180.0f));
        sin3[i] = s == 0.0f ? 0.0f : (s > 0.0f ? 1.0f : -1.0f) * fm_powf(fm_fabsf(s), 0.6f);
    }
    q_r = q_w = 0;
    quiet();
}

static void drain(void)
{
    while (q_r != q_w) {
        uint32_t c = q[q_r % QN];
        int a = (int)(c >> 12 & 0xFFFu), b = (int)(c & 0xFFFu);
        BARRIER();
        q_r++;
        switch (c >> 24) {
        case C_LEVEL:
            if (a < BL_N)
                lvl[a] = (float)(b > 100 ? 100 : b) * 0.01f;
            break;
        case C_REVERB: rsend = (float)(a > 100 ? 100 : a) * 0.01f; rsend *= rsend; break;
        case C_PLUCK: pluck(a >> 7 < BK_N ? a >> 7 : 0, a & 127, b ? b : 1); break;
        case C_RELEASE: release(a); break;
        case C_CHON: chord_on(a, b); break;
        case C_CHOFF: chord_off(a); break;
        case C_BSON: cv_on(&bsv, a, b); break;
        case C_BSOFF:
            if (bsv.st != E_OFF && bsv.note == a)
                bsv.st = E_REL;
            break;
        case C_CLICK:
            click_pos = 0;
            click_g = a ? 1.0f : 0.6f;
            break;
        case C_PANIC: quiet(); break;
        }
    }
}

void band_mix_in(uint32_t n, float *l, float *r, float *send)
{
    int i, k = 0;
    drain();
    render_strings(n, l, r, send);
    render_chord(n, l, r, send);
    render_click(n, l, r);
    for (i = 0; i < BAND_NSTR; i++)
        k += str[i].on;
    for (i = 0; i < BAND_NCHORD; i++)
        k += chv[i].st != E_OFF;
    k += bsv.st != E_OFF;
    band_sounding = (uint8_t)k;
}
