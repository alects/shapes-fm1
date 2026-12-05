/* SPDX-License-Identifier: GPL-3.0-only */
/* Shapes on the FM-1: what is saved, and the app's entry points. Included by the unity build after gfx.c (drawing
 * helpers in scope) and by the host simulator. The toy itself is the portable core in shapes/ (MIT): this app is the
 * glue between it and the FM-1 (keys, lights, screen, sound), on FoMni's platform. */
#pragma once
#include <stdint.h>
#include "plat.h"
#include "../dsp/kalimba.h"
#include "../dsp/band.h"
#include "../shapes/shapes.h"
#include "../shapes/sh_pcs.h"

#ifndef OM_VERSION                       /* a release build passes its own (tools/build.py --release) */
#define OM_VERSION "DEV"
#endif
#define PROJ_MAGIC 0x50414853u           /* "SHAP" */
#define PROJ_FORMAT 1u

/* the grown-ups' settings (HOME held), and her sky */
typedef struct {
    uint32_t magic, format;
    uint8_t game, song, mood, home;      /* SH_GAME_*, the song, keys & feelings */
    uint8_t view, names, map, clef;      /* the ring or the staff; ABC / Do Re Mi; the faint map; the clef */
    uint8_t bpm, click, chord_keys, level;
    uint8_t part, flow, echo, theme;
    uint8_t vol_cap;                     /* the loudest MASTER may go: 1..8 eighths (6 by default) */
    uint8_t material;                    /* the kalimba's tines: MAT_* */
    uint8_t band_lv;                     /* the band: 0 soft, 1 medium, 2 full */
    uint8_t leds;                        /* 0 the keys' lights off (a grown-up's choice) */
    uint8_t sky[SH_SKY];                 /* how often she has finished each song */
    uint8_t rsv[16];                     /* room to grow: an older, shorter project loads (zeros here) */
} project_t;

extern project_t proj;

void project_defaults(void);
int project_load(void);                  /* 0 = loaded; else defaults are in place */
int project_save(void);                  /* 0 = saved and verified */
void project_apply(void);                /* every value to the core and the sound (boot, load) */

void shapes_sound_init(void);            /* the kalimba and the band (boot, before the audio starts) */
void shapes_render(int32_t *out, uint32_t n, uint32_t gain_q12);   /* the audio ISR */
void shapes_panic(void);

void ui_init(void);
void ui_frame(void);
void ui_input_only(void);
int ui_dirty(void);
void ui_say(const char *a, const char *b);
