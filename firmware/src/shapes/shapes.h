/* SPDX-License-Identifier: MIT */
/* Shapes: the ring. Twelve points on a circle, one per note of the octave (C at the top, half steps clockwise). A note
 * lights its point and sends a ripple out from it (low notes wide and slow, high notes small and quick); notes stay a
 * moment after they end, and the notes that are sounding or still lingering join into a shape. Two notes draw their
 * interval's Lissajous figure in the middle: a fifth a calm loop, a tritone a restless knot. Turning moves the whole
 * shape round (transposition), mirroring flips it (major <-> minor), and the points glide there.
 *
 * Portable C99, integer only, no allocation: the FM-1 glue and the browser page call the same five functions. */
#ifndef SHAPES_H
#define SHAPES_H
#include <stdint.h>
#include "sh_gfx.h"

#define SH_KEYS 27                                    /* the FM-1's keys, F3 (MIDI 53) to G5 (79) */
#define SH_KEY_LO 53
#define SH_CX (120 * 256)
#define SH_CY (120 * 256)
#define SH_R (92 * 256)                               /* the ring's radius, Q8 */

typedef struct {
    int32_t x, y, r0, r1;
    uint32_t age, life;
    uint8_t slot, inten, on;
} sh_ripple_t;

/* The echo friend: it listens to her phrase and, once every key has been up for SH_ECHO_PAUSE_MS, takes a breath
 * (SH_ECHO_LEAD_MS, its inner ring fading up) and plays the phrase back on a smaller ring inside hers, with hollow
 * points. Her key always wins: pressing one while it answers stops it and it listens again. The first three answers
 * are copies; later ones are sometimes an octave away or come home to her first note. The core makes no sound: the
 * friend's notes come out of sh_poll for the host to play in the friend's own voice. */
#define SH_ECHO_MAX 12                                /* the friend keeps her last 12 notes */
#define SH_ECHO_PLAYS (SH_ECHO_MAX + 4)               /* its answer: her phrase, then the chord she spelled, together */
#define SH_ECHO_PAUSE_MS 1300u
#define SH_ECHO_LEAD_MS 300u
#define SH_R2 (SH_R * 70 / 100)                       /* the friend's ring */
#define SH_OUT_MAX 32
enum { SH_ECHO_IDLE, SH_ECHO_LISTEN, SH_ECHO_WAIT, SH_ECHO_PLAY };
enum { SH_VAR_SAME, SH_VAR_OCTAVE, SH_VAR_HOME };

typedef struct {
    uint8_t note;
    uint16_t at, len;                                 /* ms from the phrase's first note; how long it was held */
} sh_ev_t;

typedef struct {
    uint8_t on, state, n, pn, next, answers, variation, aim;   /* aim: the next note the friend sets off for */
    uint8_t rec_key[SH_KEYS];                         /* the rec[] entry each held key is timing, 255 none */
    uint8_t sounding[SH_ECHO_PLAYS];
    sh_ev_t rec[SH_ECHO_MAX], play[SH_ECHO_PLAYS];
    int8_t chord;                                     /* the chord her last phrase spelled (sh_pcs.h kind), -1 none */
    uint32_t t0, quiet, pt, seed;
    int32_t glow;                                     /* Q15: the inner ring's presence */
    int32_t level[12];                                /* the friend's notes, as sh_t.level */
    uint8_t held[12];
} sh_echo_t;

/* The friend: a small round creature with two dot eyes that lives in the middle of the ring. It breathes, blinks and
 * looks about; when she plays it looks at her note and hops (low notes higher and slower), its cheeks catching the
 * note's colour. It is the echo friend's body: it crouches in the breath before answering, hops out to each note on the
 * inner ring and sings it, and hops home when done, or at once when she plays. After a long quiet it dozes. */
#define SH_FRIEND_BOX 44                              /* px: the square it can draw into */
typedef struct {
    int32_t x, y;                                     /* where it stands, Q8 */
    int32_t hop, vy;                                  /* how high (negative is up), Q8 px; its speed, Q8 px per s */
    int32_t fx, fy, tx, ty;                           /* a trip: from, to */
    uint32_t trip_t, trip_len;                        /* ms into it, its length; 0: not on one */
    int32_t squash;                                   /* Q15: + squashed (landing, crouching, dozing) */
    int32_t lookx, looky, wantx, wanty;               /* where its eyes point, Q8 px */
    int32_t cheek;                                    /* Q15: the cheeks' glow */
    uint8_t cheek_slot, mouth, prev_echo, crouch, asleep, happy_hops;
    uint32_t blink_in, blink_t, wander_in, seed, happy;   /* happy: ms of ^ ^ eyes left (a chord!) */
    uint8_t mood;                                     /* keys & feelings: 0 none, else SH_MOOD_* + 1 */
    uint32_t yawn;                                    /* ms of a yawn left */
    uint8_t under[SH_FRIEND_BOX * SH_FRIEND_BOX];     /* the scene under it, put back before the next frame: no trail */
    int16_t ux, uy, uw, uh;
} sh_friend_t;

/* A progression: the chords she makes, one after another, while the ring isn't quiet for long. Each new chord's root is
 * joined to the last by a soft curve inside the ring, and a small Roman numeral beside each root says what it is to
 * home (the first chord, or the chord a V just resolved to). Coming back home closes the figure: the ring glows, a wide
 * bloom, and the friend's biggest cheer. Well-known paths are named for grown-ups (sh_prog_name). */
#define SH_PROG_MAX 8
#define SH_CHORD_WAIT_MS 40u                          /* a block chord's keys never land in the same millisecond */
#define SH_PROG_QUIET_MS 4000u                        /* this long with nothing on the ring starts a new progression */
enum { SH_PROG_NONE, SH_PROG_HOME, SH_PROG_PERFECT, SH_PROG_PLAGAL, SH_PROG_I_IV_V_I, SH_PROG_II_V_I,
       SH_PROG_POP, SH_PROG_DOOWOP };
typedef struct { uint8_t root, kind; } sh_chordref_t;

/* The staff: the same playing, written down as it happens. Each note's length is how long she held it, counted in beats
 * at the tempo and rounded: a tap is a quarter, then a half, a dotted half, a whole (shown growing while she holds). A
 * pause is a rest. Bars of 4/4; a note across a bar line is split and tied. Notes pressed together are one chord on one
 * stem, named above when it is one. Clef and tempo only change how it is written: the playing is kept in milliseconds,
 * so a new tempo or clef rewrites what is there. */
#define SH_STAFF_MAX 32
#define SH_STAFF_FRESH_MS 6000u                       /* a pause this long starts a fresh page */
enum { SH_VIEW_RING, SH_VIEW_STAFF };
enum { SH_CLEF_TREBLE, SH_CLEF_BASS, SH_CLEF_GRAND };
typedef struct {
    uint32_t on, off;                                 /* ms (sh_t.now) when it began, and when its last key let go */
    uint32_t keys;                                    /* its keys still down, one bit each: 0 once it is over */
    uint8_t note[6], n;                               /* lowest first */
    int8_t chord_kind;                                /* the chord it completed, if any */
    uint8_t chord_root;
} sh_staff_ev_t;
typedef struct {
    sh_staff_ev_t ev[SH_STAFF_MAX];
    uint8_t n;
    int32_t base;                                     /* the eighth ev[0] starts on (earlier ones made room) */
    int32_t scroll;                                   /* Q8 px: how far the page has moved left, easing */
} sh_staff_t;
typedef struct {                                      /* what the staff says, for hosts and tests (sh_staff_layout) */
    int32_t at;                                       /* eighths from the start of the page */
    uint8_t rest, len, tie;                           /* len in eighths: 1, 2 quarter, 3 dotted quarter, 4, 6, 8 whole */
    uint16_t ev;                                      /* her note (sh_staff_t.ev), or the song's note */
} sh_staff_item_t;

/* Games (sh_play.c). Free play is the default. Song: she plays a tune (the friend holding its chords underneath) or its
 * chords on the chord keys (the friend singing the tune, waiting for her at each change). Shapes: a ghost chord on the
 * ring to make; each next ghost is the last one turned or mirrored. Level: any key does the right thing (she sets the
 * pace), or follow: the right key glows and only it moves things on (other keys still sound). Chord keys: the lowest
 * twelve keys (F3..E4) each play a whole chord: the white keys C's own chords, the black keys major chords. */
enum { SH_GAME_FREE, SH_GAME_SONG, SH_GAME_SHAPES, SH_GAME_ALONG, SH_GAME_KEYS, SH_GAME_NIGHT };
/* Keys & feelings: a home note and a feeling. The ring shows that key's notes as its shape, home marked; the key LEDs
 * light them; any other key snaps to the nearest of them, so nothing she plays is wrong. Chord keys become the key's own
 * chords. A band plays the feeling's own chords (Playful: C Bb F C; Dreamy: C D...) while she plays, and the friend acts
 * the feeling out. Goodnight: the friend plays Brahms' lullaby, slower and softer each time round, while the ring dims
 * and the friend falls asleep; her keys fit (the five-note scale). */
enum { SH_MOOD_SUNNY, SH_MOOD_HAPPY, SH_MOOD_TENDER, SH_MOOD_DREAMY, SH_MOOD_PLAYFUL, SH_MOOD_COOL, SH_MOOD_MYSTERIOUS,
       SH_MOODS };
#define SH_SKY 8                                      /* songs in her sky: one constellation each */
enum { SH_FLOW_WAIT, SH_FLOW_GO };                    /* play along: the music waits for her, or keeps going */
#define SH_ALONG_MAX 64                               /* the longest song, in notes */
enum { SH_LEVEL_ANY, SH_LEVEL_FOLLOW };
enum { SH_PART_TUNE, SH_PART_CHORDS };
enum { SH_VOICE_HER, SH_VOICE_FRIEND, SH_VOICE_CHORDS,     /* who a polled note is for: her chords, its tune, its chords */
       SH_VOICE_BASS, SH_VOICE_COUNTER, SH_VOICE_ARP };      /* and the band's layers: bass, counter-melody, broken chords */
/* The band: in songs and play along, her right notes in a row add layers under her, and a miss takes one away.
 * 0: the friend's chords. 4 in a row: + a bass (root and fifth on beats 1 and 3). 8: + a counter-melody above her
 * tune (half notes, chord tones, moving against her line). 16: the held chords become broken chords (eighths). */
#define SH_BAND_LAYERS 3
#define SH_CHORD_KEYS 12
typedef struct {
    uint8_t game, level, part, chord_keys, song;
    uint16_t pos;                                     /* song: her next note (tune), or the friend's (chords) */
    uint8_t waiting, seg_first;                       /* chords part: the friend waits for her chord; then sings from it */
    uint8_t acc[3], acc_n, chord_now;                 /* the chord the friend is holding (tune part), the song's chord */
    uint8_t sing, sing_on;                            /* chords part: the note the friend is singing */
    uint32_t t, next_in, end_t;                       /* ms since her last move; till the friend's next note; since a song ended */
    uint8_t ghost, gone;                              /* shapes: where in the journey; made it, waiting for the next */
    sh_chordref_t target;
    uint16_t gang[3];                                 /* the ghost's three points, gliding (phase, as sh_t.ang) */
    uint8_t gpc[3];
    uint32_t won_t, wins, songs_done;
    /* play along: the song scrolls to a line and she plays each note as it gets there */
    uint8_t flow, started;
    int32_t pt;                                       /* where the song is: Q8 eighths, negative in the count-in */
    uint32_t pt_rem;                                  /* (what didn't make a whole step yet) */
    uint8_t hit[SH_ALONG_MAX];                        /* 0 still to come, 1 on time, 2 close, 3 missed */
    uint16_t on_time, close, missed;
    struct { uint8_t note; uint16_t age; } bloom[4];
    uint8_t bloom_next;
    /* the band */
    uint8_t layer, streak, bass, desc, arp;           /* how many layers; her right notes in a row; what each plays */
    uint8_t desc_line[SH_ALONG_MAX / 2];              /* the counter-melody, a note a half-bar (worked out per song) */
    /* keys & feelings */
    uint8_t home, mood, jam_on;
    int32_t jpos;                                     /* the jam's place: Q8 eighths */
    uint32_t jrem, jam_idle;
    int32_t scale_lv[12];                             /* Q15: the key's notes on the ring, easing in and out */
    /* goodnight */
    uint8_t night_pass, night_done;
    int32_t npos;
    uint32_t nrem;
    uint16_t loud;                                    /* 0..256 (0 means 256): how loud the friend sings */
    /* songs as shapes */
    uint8_t sky[SH_SKY];                              /* how often she has finished each song */
    int32_t sky_lv;                                   /* Q15: the sky showing */
    int32_t bpos;                                     /* the band's place in the song: Q8 eighths */
    uint32_t brate, brem, drop_t, thump_t;            /* its pace (ms an eighth: hers, as she plays); since a setback;
                                                       * since the last bass note (the ring feels it) */
} sh_play_t;

typedef struct {
    sh_fb_t fb;
    int32_t level[12];                                /* Q15: 32767 while sounding, then fading over SH_LINGER_MS */
    uint8_t held[12];                                 /* keys holding each pitch class */
    uint8_t note[12];                                 /* the MIDI note each pitch class last sounded at */
    uint16_t ang[12];                                 /* where each point is drawn (phase); it glides to pc / 12 */
    uint8_t key_pc[SH_KEYS][3];                       /* the pitch classes a held key is sounding (moved by turns) */
    uint8_t key_note[SH_KEYS][3], key_n[SH_KEYS];     /* what it sounded (sh_key_notes): a chord key, a song note */
    uint8_t key_held[SH_KEYS];
    int32_t key_glow[SH_KEYS];                        /* Q15 */
    sh_ripple_t rip[12];
    uint32_t rip_next, now, idle, decay_acc;
    uint16_t breath, liss;
    int32_t calm;                                     /* Q15: 32767 awake, down to 0 after a long quiet */
    int rows;                                         /* rows the last frame changed (what an SPI push would send) */
    sh_echo_t echo;
    sh_friend_t friend;
    int8_t chord_kind;                                /* the last chord made on the ring (sh_pcs.h kind), -1 none */
    uint8_t chord_root;
    uint16_t chord_set;                               /* its notes while it is still sounding or lingering, else 0 */
    uint32_t chord_t;                                 /* ms since it formed */
    int32_t chord_show;                               /* Q15: its symbol fading in and out */
    uint32_t chords;                                  /* how many have formed (for hosts and tests) */

    uint8_t chord_wait;                               /* ms: notes pressed together are judged together */
    uint8_t view, clef;                               /* SH_VIEW_*, SH_CLEF_* */
    uint16_t bpm;
    uint8_t click, click_out;                         /* the staff's click: on or off; what sh_click hands the host */
    uint32_t beat_t0, beat_n;                         /* the beat starts with her first note on a page */
    sh_staff_t staff;
    uint8_t names, map;                               /* grown-ups' settings: SH_NAMES_*, the faint 12-name map */
    uint8_t theme;                                    /* SH_THEME_*: how the indexed screen becomes colour */
    struct { uint8_t pc, note; } hist[8];             /* her last notes, newest last: chords strung or held */
    uint8_t hist_n;

    sh_chordref_t prog[SH_PROG_MAX];                  /* the chords since the ring was last quiet, in order */
    uint8_t prog_n, prog_closed, home_root, prog_name;   /* home: what the numerals count from; name: SH_PROG_* */
    int8_t home_kind;
    uint32_t quiet, home_t, homes;                    /* ms with nothing on the ring; ms since it came home; how often */
    struct { uint8_t note, vel, voice; } out[SH_OUT_MAX];   /* the friend's notes, waiting for sh_poll */
    uint8_t out_r, out_w;
    sh_play_t play;
} sh_t;

void sh_init(sh_t *s);
void sh_key(sh_t *s, int key, int vel);              /* key 0..26 (F3..G5); vel 1..127 down, 0 up */
void sh_all_up(sh_t *s);                             /* every held key up (the host lost track, or is going away) */
void sh_turn(sh_t *s, int steps);                    /* move the sounding shape round by half steps */
void sh_mirror(sh_t *s);                             /* flip it: a major triad becomes its minor, and back */
void sh_frame(sh_t *s, uint32_t dt_ms);              /* advance and draw into s->fb */

void sh_echo_set(sh_t *s, int on);                   /* the echo friend on (the default) or off */
int  sh_poll(sh_t *s, uint8_t *note, uint8_t *vel);  /* the friend's next note for the host to sound (vel 0: off) */
int  sh_poll_voice(sh_t *s, uint8_t *note, uint8_t *vel, uint8_t *voice);   /* the same, with SH_VOICE_* */
int  sh_key_notes(const sh_t *s, int key, uint8_t notes[3]);   /* what a key sounds: call after sh_key down, and to
                                                                  * stop the same notes when it comes up */
/* themes: the same screen in other colours. The core draws hue slots and intensities; a theme turns them into colour,
 * over a flat ground or a background painted from (x, y) (stars, a pond, a vaporwave sky): no images, no extra RAM */
enum { SH_THEME_SLATE, SH_THEME_SLEEK, SH_THEME_IMPRESSIONIST, SH_THEME_MINIMAL, SH_THEME_STARDUST, SH_THEME_VAPORWAVE,
       SH_THEME_COUNT };
void sh_set_theme(sh_t *s, int theme);              /* every row is pushed again on the next frame */
const char *sh_theme_name(int theme);
void sh_theme_ink(int theme, uint32_t slot, uint8_t rgb[3]);   /* a slot at full intensity (a note's LED, the page) */
void sh_theme_bg(int theme, int x, int y, uint32_t t_ms, uint8_t rgb[3]);   /* the ground at (x, y) */
void sh_theme_rgb(int theme, uint32_t idx, int x, int y, uint32_t t_ms, uint8_t rgb[3]);   /* one pixel */
void sh_theme_mix(int theme, uint32_t idx, const uint8_t bg[3], uint8_t rgb[3]);   /* a pixel over a known ground */
void sh_theme_row565(const sh_t *s, int y, uint16_t *out);   /* row y as the FM-1's panel takes it (RGB565) */
int  sh_theme_sparkle_rows(sh_t *s, uint32_t dt);  /* (internal: sh_frame) Stardust's twinkling rows marked dirty */

void sh_set_game(sh_t *s, int game);
void sh_set_level(sh_t *s, int level);
void sh_set_part(sh_t *s, int part);
void sh_set_song(sh_t *s, int song);
void sh_set_chord_keys(sh_t *s, int on);
void sh_set_flow(sh_t *s, int flow);                 /* play along: SH_FLOW_WAIT or SH_FLOW_GO */
void sh_along_score(const sh_t *s, int *on_time, int *close, int *missed);   /* for grown-ups */
int  sh_band(const sh_t *s, int *streak);            /* the band's layers now (0..SH_BAND_LAYERS), for grown-ups */
void sh_set_home(sh_t *s, int pc);                   /* keys & feelings: the home note */
void sh_set_mood(sh_t *s, int mood);                 /* keys & feelings: SH_MOOD_* */
const char *sh_mood_name(int mood);                  /* "happy"... (grown-up screens) */
const char *sh_mood_scale(int mood);                 /* "major", "Lydian"... */
int  sh_sky(const sh_t *s, int song);                /* how often she has finished a song (its star's brightness) */
void sh_sky_set(sh_t *s, int song, int times);       /* (the host keeps them between visits) */
int  sh_backlight(const sh_t *s);                    /* 0..255: goodnight dims the screen itself */
int  sh_song_count(void);
const char *sh_song_title(int song);

uint16_t sh_active(const sh_t *s);                   /* the pitch classes sounding or lingering, as a mask */
void sh_set_names(sh_t *s, int style);               /* SH_NAMES_LETTERS (C D E) or SH_NAMES_SOLFEGE (Do Re Mi) */
void sh_set_map(sh_t *s, int on);                    /* all twelve names, faintly, round the ring */
void sh_set_view(sh_t *s, int view);                 /* the ring, or the staff */
void sh_set_clef(sh_t *s, int clef);
void sh_set_tempo(sh_t *s, int bpm);                 /* 40..200 */
int  sh_staff_layout(const sh_t *s, sh_staff_item_t *it, int max);   /* the staff's notes and rests, in order */
void sh_set_click(sh_t *s, int on);                  /* a soft click on the beat while the staff is up and she plays */
int  sh_click(sh_t *s);                              /* after sh_frame: 0, or a click to sound: 1 a beat, 2 a bar's first */
const char *sh_prog_text(const sh_t *s, char *buf, int len);   /* the progression in numerals: "I IV V I" */
const char *sh_prog_name(const sh_t *s);             /* how it came home: "I-IV-V-I", "ii-V-I", "perfect cadence"... */
uint8_t  sh_led(const sh_t *s, int key);             /* key LED brightness 0..63: the key, and faintly its octaves */
int      sh_guide(const sh_t *s, int key);           /* 1: a game wants her to play this key now (the brightest LED) */

#define SH_LINGER_MS 3200u
#define SH_DECAY_MS 20u                               /* one afterglow step (x 3/4): a trail is gone in about 0.16 s */

#endif
