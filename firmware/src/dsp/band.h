/* SPDX-License-Identifier: GPL-3.0-only */
/* The band: what plays under her kalimba. FoMni's Omnichord voices (dsp/omni.c, Charles Vestal), made note-driven
 * for Shapes:
 *
 *   STRINGS  BAND_NSTR plucked harp strings, any note: the friend's tune, the counter-melody, the broken chords.
 *            Each kind has its own level and shimmer (the OM-84's VOICE 1 tremolo, or VOICE 2 plain).
 *   CHORD    BAND_NCHORD held organ-like voices: the friend's held chords, note on, note off.
 *   BASS     one voice: the band's bass line.
 *   CLICK    the OM-84's claves: the staff's metronome.
 *
 * The band has no output of its own: the kalimba's render calls band_mix_in() for each chunk (km_mix_in), and the
 * band adds its dry sound to the kalimba's mix and its reverb send to the kalimba's plate, so one reverb serves both.
 * Threads: band_mix_in runs in the audio interrupt; everything else posts commands (main loop only). Float, no libm. */
#pragma once
#include <stdint.h>

#define BAND_NSTR 8
#define BAND_NCHORD 4

enum { BK_FRIEND, BK_COUNTER, BK_ARP, BK_N };     /* who plucks a string */
enum { BL_STRINGS, BL_CHORD, BL_BASS, BL_CLICK, BL_N };   /* levels, 0..100 */

void band_init(void);
void band_level(int which, int v);                /* BL_* 0..100 */
void band_reverb(int v);                          /* the strings' send, 0..100 (the chord and bass get a quarter) */
void band_pluck(int kind, int note, int vel);     /* a string: BK_*, MIDI note, 1..127 */
void band_release(int note);                      /* the friend lets a string go: it fades faster */
void band_chord_on(int note, int vel);
void band_chord_off(int note);
void band_bass_on(int note, int vel);
void band_bass_off(int note);
void band_click(int accent);
void band_panic(void);                            /* everything quiet, now */

void band_mix_in(uint32_t n, float *l, float *r, float *send);   /* the render (km_mix_in) */

extern volatile uint32_t band_dropped;            /* commands lost to a full queue (never, we hope) */
extern volatile uint8_t band_sounding;            /* voices sounding (UI, tests) */
