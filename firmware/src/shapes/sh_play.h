/* SPDX-License-Identifier: MIT */
/* Between sh_play.c and the rest of the core only. */
#ifndef SH_PLAY_H
#define SH_PLAY_H
#include "shapes.h"

typedef struct { uint8_t note, len, chord; } sh_sn_t;   /* a song's note: MIDI, eighths, its chord (0: no change) */
#define SH_SN_ROOT(c) ((uint32_t)((c) & 15u) - 1u)
#define SH_SN_KIND(c) ((int)((c) >> 4))

int  sh_play_notes(sh_t *s, int key, uint8_t notes[3]);   /* what her key sounds now */
void sh_play_down(sh_t *s, int key);                 /* after her key is on the ring: the game moves on? */
void sh_play_chord(sh_t *s, int root, int kind);     /* a chord formed on the ring */
void sh_play_frame(sh_t *s, uint32_t dt);
uint8_t sh_play_led(const sh_t *s, int key);         /* a hint on a key: 0..63 */
uint8_t sh_play_guide(const sh_t *s, int key);       /* the key to play now: 44..63 (0 if not) */
int  sh_play_guiding(const sh_t *s);                 /* a game is showing her a key */
int  sh_play_echo_ok(const sh_t *s);                 /* the echo friend plays only in plain free play */
const sh_sn_t *sh_play_song(const sh_t *s, int *n);  /* the song on the staff, or 0 */
int  sh_play_mark(const sh_t *s);                    /* the song's next note, as the staff should light it */
int  sh_play_chord_key(int key, uint32_t *root, int *kind);   /* is it a chord key's chord? (keys 0..11) */
uint32_t sh_play_pulse(const sh_t *s);               /* 0..256: a slow breath for hints */
int  sh_along_onset(const sh_t *s, int i);           /* play along: note i's start, in eighths */
int  sh_play_descant(const sh_t *s, int half);       /* the counter-melody's note for half-bar half (0: none) */
int  sh_play_song_path(int song, uint8_t *pcs, int max);   /* a song's tune as pitch classes, repeats run together */
int32_t sh_play_night_calm(const sh_t *s);
int  sh_play_home_kind(const sh_t *s);                /* keys & feelings: the home chord's kind (C, or Am...) */           /* goodnight: the most awake the ring may look (Q15) */
#define SH_ALONG_COUNT_IN (8 * 256)                   /* one bar of clicks before the song, Q8 eighths */

#endif
