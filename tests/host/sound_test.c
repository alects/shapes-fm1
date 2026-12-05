/* SPDX-License-Identifier: GPL-3.0-only */
/* The sound on the host: the kalimba (dsp/kalimba.c, KM_LEAN) with the band mixed in (dsp/band.c), as the firmware
 * renders it. Each part sounds, nothing clips or goes NaN, panic is silence, the command queues hold a busy song. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "kalimba.h"
#include "band.h"

static int fails, checks;
#define CHECK(name, cond) do { checks++; if (!(cond)) { fails++; printf("FAIL %s (line %d)\n", name, __LINE__); } } while (0)

static int32_t blk[2 * 256];
static float peak, rms;
static int bad;

static void render(int ms)
{
    int blocks = (int)((float)ms * 44.1f / 256.0f) + 1;
    double acc = 0.0;
    long n = 0;
    peak = 0.0f;
    for (int b = 0; b < blocks; b++) {
        km_render(blk, 256, 2048);
        for (int i = 0; i < 512; i++) {
            float v = (float)blk[i] / 8388608.0f;
            if (v != v)
                bad = 1;
            if (fabsf(v) > peak)
                peak = fabsf(v);
            acc += (double)v * (double)v;
            n++;
        }
    }
    rms = (float)sqrt(acc / (double)n);
}

int main(void)
{
    km_init();
    band_init();
    km_mix_in = band_mix_in;
    render(200);
    CHECK("silent at rest", peak < 1e-4f);

    km_pluck(6000, 100, 0, 0);                                     /* middle C, a tine */
    render(300);
    CHECK("a tine sounds", peak > 0.02f);
    float tine = peak;
    render(4000);
    render(300);
    CHECK("and dies away", peak < tine * 0.25f);

    band_pluck(BK_FRIEND, 72, 100);                                /* the friend's harp string */
    render(300);
    CHECK("a harp string sounds", peak > 0.02f);
    band_chord_on(48, 90);
    band_chord_on(52, 90);
    band_chord_on(55, 90);
    band_bass_on(36, 100);
    render(1000);
    CHECK("the chord and the bass hold", rms > 0.01f && band_sounding >= 4);
    band_chord_off(48);
    band_chord_off(52);
    band_chord_off(55);
    band_bass_off(36);
    render(3000);
    render(500);
    CHECK("and let go", rms < 0.002f);

    for (int i = 0; i < 40; i++) {                                 /* a busy bar: everything at once */
        km_pluck(5300 + i * 100, 110, (i % 9) * 20 - 80, 0);
        band_pluck(i % 3, 60 + i % 24, 100);
        if (i % 4 == 0) {
            band_chord_on(48 + i % 12, 100);
            band_bass_on(36 + i % 12, 110);
        }
        render(20);
    }
    render(500);
    CHECK("no NaN", !bad);
    CHECK("loud but not clipped", peak > 0.05f && peak < 0.999f);
    CHECK("no command lost", km_dropped == 0 && band_dropped == 0);
    band_click(1);
    render(50);
    CHECK("the click sounds", peak > 0.01f);

    km_panic();
    band_panic();
    render(100);
    render(300);
    CHECK("panic is silence (the reverb's tail aside)", peak < 0.02f);

    printf(fails ? "%d of %d checks FAILED\n" : "all %d checks ok\n", fails ? fails : checks, checks);
    return fails != 0;
}
