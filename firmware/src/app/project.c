/* SPDX-License-Identifier: GPL-3.0-only */
/* Shapes' settings: one flash object (OBJ_PROJ). Another format, or none, gives the defaults. Part of the unity
 * build, after app.h. (From FoMni's project.c.) */
project_t proj;

void project_defaults(void)
{
    memset(&proj, 0, sizeof proj);
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    proj.game = SH_GAME_FREE;
    proj.mood = SH_MOOD_HAPPY;
    proj.bpm = 80;
    proj.echo = 1;
    proj.theme = SH_THEME_SLATE;
    proj.vol_cap = 6;
    proj.material = MAT_STEEL;
    proj.band_lv = 1;
    proj.leds = 1;
}

static int project_valid(void)
{
    if (proj.magic != PROJ_MAGIC || proj.format != PROJ_FORMAT)
        return 0;
    if (proj.game > SH_GAME_NIGHT || proj.song >= (uint8_t)sh_song_count() || proj.mood >= SH_MOODS ||
        proj.home > 11u || proj.view > 1u || proj.names > 1u || proj.map > 1u || proj.clef > 2u ||
        proj.bpm < 40u || proj.bpm > 200u || proj.theme >= SH_THEME_COUNT || proj.vol_cap < 1u || proj.vol_cap > 8u ||
        proj.material >= MAT_N || proj.band_lv > 2u)
        return 0;
    return 1;
}

int project_load(void)
{
    int n;
    memset(&proj, 0, sizeof proj);
    n = plat_store_load(OBJ_PROJ, &proj, sizeof proj);
    if (n >= 8 && project_valid())
        return 0;
    project_defaults();
    return -1;
}

int project_save(void) { return plat_store_save(OBJ_PROJ, &proj, sizeof proj); }
