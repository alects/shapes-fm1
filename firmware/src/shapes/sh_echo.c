/* SPDX-License-Identifier: MIT */
/* The echo friend (see shapes.h): listen, wait for her pause, breathe in, answer, and give way the moment she plays. */
#include "sh_echo.h"
#include "sh_fix.h"
#include "sh_pcs.h"

#define FULL 32767
#define NOKEY 255u
#define TOP (SH_KEY_LO + SH_KEYS - 1)
#define HOP_MS 180u                                   /* how long the friend's hop to a note takes, at most */

static void out(sh_t *s, uint8_t note, uint8_t vel, uint8_t voice)
{
    uint8_t w = (uint8_t)((s->out_w + 1u) % SH_OUT_MAX);
    if (w == s->out_r)
        return;                                       /* full: the host is not polling */
    s->out[s->out_w].note = note;
    s->out[s->out_w].vel = vel;
    s->out[s->out_w].voice = voice;
    s->out_w = w;
}

int sh_poll_voice(sh_t *s, uint8_t *note, uint8_t *vel, uint8_t *voice)
{
    if (s->out_r == s->out_w)
        return 0;
    *note = s->out[s->out_r].note;
    *vel = s->out[s->out_r].vel;
    *voice = s->out[s->out_r].voice;
    s->out_r = (uint8_t)((s->out_r + 1u) % SH_OUT_MAX);
    return 1;
}

int sh_poll(sh_t *s, uint8_t *note, uint8_t *vel)
{
    uint8_t v;
    return sh_poll_voice(s, note, vel, &v);
}

static uint32_t rnd(sh_echo_t *e)                     /* xorshift32 */
{
    e->seed ^= e->seed << 13;
    e->seed ^= e->seed >> 17;
    e->seed ^= e->seed << 5;
    return e->seed;
}

void sh_echo_out(sh_t *s, int note, int vel, int voice) { out(s, (uint8_t)note, (uint8_t)vel, (uint8_t)voice); }

void sh_echo_sing(sh_t *s, int note, int on, int voice)
{
    uint32_t pc = sh_pc(note);
    uint32_t loud = s->play.loud ? s->play.loud : 256u, vel = (voice == SH_VOICE_CHORDS ? 70u : 90u) * loud / 256u;
    out(s, (uint8_t)note, on ? (uint8_t)(vel ? vel : 1u) : 0u, (uint8_t)voice);
    if (on) {
        s->echo.held[pc]++;
        s->echo.level[pc] = FULL;
        sh_ripple_at(s, SH_R2, pc, note, voice == SH_VOICE_CHORDS ? 4u : 6u, 1);
    } else if (s->echo.held[pc]) {
        s->echo.held[pc]--;
    }
    sh_friend_note(s, note, 1, on);
}

static void note_on(sh_t *s, uint8_t note)
{
    uint32_t pc = sh_pc(note);
    out(s, note, 90, SH_VOICE_FRIEND);
    s->echo.held[pc]++;
    s->echo.level[pc] = FULL;
    sh_ripple_at(s, SH_R2, pc, note, 6u, 1);
    sh_friend_note(s, note, 1, 1);
}

static void note_off(sh_t *s, uint8_t note)
{
    uint32_t pc = sh_pc(note);
    out(s, note, 0, SH_VOICE_FRIEND);
    if (s->echo.held[pc])
        s->echo.held[pc]--;
    sh_friend_note(s, note, 1, 0);
}

static void silence(sh_t *s)                          /* stop every note the friend is sounding */
{
    sh_echo_t *e = &s->echo;
    for (int i = 0; i < e->pn; i++)
        if (e->sounding[i]) {
            e->sounding[i] = 0;
            note_off(s, e->play[i].note);
        }
    e->next = e->pn;
}

static void listen_fresh(sh_t *s)
{
    sh_echo_t *e = &s->echo;
    e->state = SH_ECHO_LISTEN;
    e->n = 0;
    e->t0 = s->now;
    e->quiet = 0;
    for (int k = 0; k < SH_KEYS; k++)
        e->rec_key[k] = NOKEY;
}

void sh_echo_init(sh_t *s)
{
    sh_echo_t *e = &s->echo;
    e->on = 1;
    e->seed = 0x2545F491u;
    for (int k = 0; k < SH_KEYS; k++)
        e->rec_key[k] = NOKEY;
}

void sh_echo_set(sh_t *s, int on)
{
    sh_echo_t *e = &s->echo;
    if (!on) {
        silence(s);
        e->state = SH_ECHO_IDLE;
        e->n = 0;
    }
    e->on = on ? 1u : 0u;
}

void sh_echo_key(sh_t *s, int key, int down)
{
    sh_echo_t *e = &s->echo;
    if (!e->on)
        return;
    if (down) {
        if (e->state == SH_ECHO_WAIT || e->state == SH_ECHO_PLAY)
            silence(s);                               /* her turn again */
        if (e->state != SH_ECHO_LISTEN)
            listen_fresh(s);
        e->quiet = 0;
        if (e->n == SH_ECHO_MAX) {                    /* keep the last 12: the phrase now starts at its second note */
            for (int i = 1; i < e->n; i++)
                e->rec[i - 1] = e->rec[i];
            e->n--;
            uint16_t base = e->rec[0].at;
            for (int i = 0; i < e->n; i++)
                e->rec[i].at = (uint16_t)(e->rec[i].at - base);
            e->t0 += base;
            for (int k = 0; k < SH_KEYS; k++)
                if (e->rec_key[k] != NOKEY)
                    e->rec_key[k] = e->rec_key[k] ? (uint8_t)(e->rec_key[k] - 1u) : (uint8_t)NOKEY;
        }
        sh_ev_t *v = &e->rec[e->n];
        uint32_t at = s->now - e->t0;
        v->note = (uint8_t)(SH_KEY_LO + key);
        v->at = (uint16_t)(at > 65535u ? 65535u : at);
        v->len = 0;
        e->rec_key[key] = e->n++;
    } else if (e->state == SH_ECHO_LISTEN && e->rec_key[key] != NOKEY) {
        sh_ev_t *v = &e->rec[e->rec_key[key]];
        uint32_t len = s->now - e->t0 - v->at;
        v->len = (uint16_t)(len > 65535u ? 65535u : len);
        e->rec_key[key] = NOKEY;
    }
}

/* her phrase into the friend's answer: gaps eased halfway to her usual gap (chords stay chords), notes kept to a
 * singable length, and from the fourth answer on, sometimes an octave away or ending on her first note */
static void answer(sh_t *s)
{
    sh_echo_t *e = &s->echo;
    int n = e->n, m = 0;
    uint32_t ioi[SH_ECHO_MAX], srt[SH_ECHO_MAX];
    for (int i = 0; i + 1 < n; i++) {
        ioi[i] = (uint32_t)(e->rec[i + 1].at - e->rec[i].at);
        if (ioi[i] >= 60u) {
            int j = m++;
            while (j > 0 && srt[j - 1] > ioi[i]) {
                srt[j] = srt[j - 1];
                j--;
            }
            srt[j] = ioi[i];
        }
    }
    uint32_t med = m ? srt[m / 2] : 300u, at = 0;
    med = med < 150u ? 150u : med > 900u ? 900u : med;
    for (int i = 0; i < n; i++) {
        if (i) {
            uint32_t d = ioi[i - 1], g = (d + med) / 2u;
            at += d < 60u ? d : g < 150u ? 150u : g > 900u ? 900u : g;
        }
        e->play[i].note = e->rec[i].note;
        e->play[i].at = (uint16_t)(at > 65535u ? 65535u : at);
        e->sounding[i] = 0;
    }
    for (int i = 0; i < n; i++) {
        uint32_t len = e->rec[i].len ? e->rec[i].len : 300u;
        len = len < 120u ? 120u : len > 700u ? 700u : len;
        if (i + 1 < n) {
            uint32_t gap = (uint32_t)(e->play[i + 1].at - e->play[i].at);
            if (gap >= 60u && len > gap * 9u / 10u)
                len = gap * 9u / 10u < 120u ? 120u : gap * 9u / 10u;
        }
        e->play[i].len = (uint16_t)len;
    }

    uint16_t her = 0;                                 /* did her notes spell a chord? */
    int bass = -1, low = 999;
    for (int i = 0; i < n; i++) {
        her |= (uint16_t)(1u << sh_pc(e->rec[i].note));
        if (e->rec[i].note < low) {
            low = e->rec[i].note;
            bass = (int)sh_pc(e->rec[i].note);
        }
    }
    uint32_t root = 0;
    int chord = sh_chord(her, bass, &root);

    int v = SH_VAR_SAME;
    if (e->answers >= 3u) {
        uint32_t r = rnd(e) % 10u;
        v = r < 4u ? SH_VAR_SAME : r < 7u ? SH_VAR_OCTAVE : SH_VAR_HOME;
        if (chord >= 0 && v == SH_VAR_HOME)
            v = SH_VAR_OCTAVE;                        /* (a chord answer keeps her notes, to end on her chord) */
    }
    if (v == SH_VAR_HOME) {
        uint32_t pf = sh_pc(e->play[0].note), pl = sh_pc(e->play[n - 1].note);
        if (n < 2 || pf == pl) {
            v = SH_VAR_OCTAVE;
        } else {
            int last = e->play[n - 1].note + ((int)pf - (int)pl + 18) % 12 - 6;
            last += last < SH_KEY_LO ? 12 : last > TOP ? -12 : 0;
            e->play[n - 1].note = (uint8_t)last;
        }
    }
    if (v == SH_VAR_OCTAVE) {
        int lo = 127, hi = 0;
        for (int i = 0; i < n; i++) {
            lo = e->play[i].note < lo ? e->play[i].note : lo;
            hi = e->play[i].note > hi ? e->play[i].note : hi;
        }
        int d = hi + 12 <= TOP ? 12 : lo - 12 >= SH_KEY_LO ? -12 : 0;
        if (!d)
            v = SH_VAR_SAME;
        for (int i = 0; i < n; i++)
            e->play[i].note = (uint8_t)(e->play[i].note + d);
    }
    int pn = n;
    if (chord >= 0 && e->play[n - 1].at >= 60u) {     /* then the chord, all together: her notes were one chord */
                                                      /* (unless she played it all at once: no need to say it twice) */
        uint32_t start = (uint32_t)e->play[n - 1].at + (med > 350u ? med : 350u);
        for (uint32_t k = 0; k < 12u && pn < SH_ECHO_PLAYS; k++) {
            uint32_t pc = (root + k) % 12u;           /* root first, so the friend lands on the root */
            if (!(her & (1u << pc)))
                continue;
            int note = 999;
            for (int i = 0; i < n; i++)
                if (sh_pc(e->play[i].note) == pc && e->play[i].note < note)
                    note = e->play[i].note;
            if (note == 999)
                continue;
            e->play[pn].note = (uint8_t)note;
            e->play[pn].at = (uint16_t)(start > 65535u ? 65535u : start);
            e->play[pn].len = 900;
            e->sounding[pn++] = 0;
        }
    }
    e->chord = (int8_t)chord;
    e->variation = (uint8_t)v;
    e->pn = (uint8_t)pn;
    e->aim = 0;
    e->next = 0;
    e->pt = 0;
    e->n = 0;
}

void sh_echo_frame(sh_t *s, uint32_t dt)
{
    sh_echo_t *e = &s->echo;
    int any = 0;
    for (int k = 0; k < SH_KEYS; k++)
        any |= s->key_held[k];

    if (e->state == SH_ECHO_LISTEN) {
        if (any) {
            e->quiet = 0;
        } else if ((e->quiet += dt) >= SH_ECHO_PAUSE_MS) {
            answer(s);
            e->state = SH_ECHO_WAIT;
        }
    } else if (e->state == SH_ECHO_WAIT) {
        if ((e->pt += dt) >= SH_ECHO_LEAD_MS) {
            e->state = SH_ECHO_PLAY;
            e->pt = 0;
        } else if (e->aim == 0 && e->pt + HOP_MS >= SH_ECHO_LEAD_MS) {
            sh_friend_go(s, e->play[0].note, SH_ECHO_LEAD_MS - e->pt);   /* out of the breath, onto its first note */
            e->aim = 1;
        }
    } else if (e->state == SH_ECHO_PLAY) {
        e->pt += dt;
        while (e->aim < e->pn && e->play[e->aim].at <= e->pt + HOP_MS) {   /* it knows what's next: leave early, land on time */
            int prev = e->aim ? (int)e->play[e->aim - 1].at : -1000;
            if ((int)e->play[e->aim].at - prev >= 60)  /* (a chord's other notes: it stays where it is) */
                sh_friend_go(s, e->play[e->aim].note, e->play[e->aim].at > e->pt ? e->play[e->aim].at - e->pt : 1u);
            e->aim++;
        }
        while (e->next < e->pn && e->play[e->next].at <= e->pt) {
            note_on(s, e->play[e->next].note);
            e->sounding[e->next++] = 1;
        }
        int still = 0;
        for (int i = 0; i < e->next; i++) {
            if (!e->sounding[i])
                continue;
            if ((uint32_t)e->play[i].at + e->play[i].len <= e->pt) {
                e->sounding[i] = 0;
                note_off(s, e->play[i].note);
            } else {
                still = 1;
                int k = e->play[i].note - SH_KEY_LO;  /* its key glows, a little softer than hers */
                if (k >= 0 && k < SH_KEYS && s->key_glow[k] < 22000)
                    s->key_glow[k] = 22000;
            }
        }
        if (e->next == e->pn && !still) {
            e->state = SH_ECHO_IDLE;
            if (e->answers < 255u)
                e->answers++;
        }
    }

    int32_t most = 0;
    for (uint32_t pc = 0; pc < 12u; pc++) {
        if (e->held[pc])
            e->level[pc] = FULL;
        else
            e->level[pc] = sh_clamp(e->level[pc] - (int32_t)(dt * FULL / SH_LINGER_MS), 0, FULL);
        most = e->level[pc] > most ? e->level[pc] : most;
    }
    int32_t want = (e->state == SH_ECHO_WAIT || e->state == SH_ECHO_PLAY) ? FULL : most;
    if (want > e->glow)
        e->glow = sh_clamp(e->glow + (int32_t)(dt * FULL / SH_ECHO_LEAD_MS), 0, want);
    else
        e->glow = sh_clamp(e->glow - (int32_t)(dt * FULL / 1500u), want, FULL);
}
