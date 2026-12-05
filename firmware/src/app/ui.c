/* SPDX-License-Identifier: GPL-3.0-only */
/* Shapes on the FM-1: the glue between the toy (shapes/, the portable core, MIT) and the FM-1.
 *
 *   keys     every key always sounds: the core says which notes (a chord key's triad, a song's note, a note
 *            slid into the key), the kalimba plucks them. They ring on after the key is let go, as tines do.
 *   friend   the core's other voices go to the band (dsp/band.c): the friend's tune, the counter-melody and the
 *            broken chords on harp strings, its held chords on the organ, the bass.
 *   screen   the core draws into its own indexed framebuffer; the rows a frame changed go to the panel through the
 *            theme (sh_theme_row565), in two halves of the canvas (one being sent while the next is made).
 *   lights   each key's light is the core's sh_led: lit (the key, the guide), dim (the key's scale, its octave), off.
 *   grown-ups  HOME held a moment opens the settings: every knob and button then sets something, shown in a band
 *            at the bottom. Let HOME go and the band goes, the settings are saved. Nothing else a small hand can
 *            reach changes a setting: KNOB 1 turns the shape, EDIT mirrors it (in free play).
 *
 * Part of the unity build (main.c), after the platform; the host simulator includes it the same way. */

static sh_t S OM_POOL;                         /* the toy: 63 KB, most of it the framebuffer */

#define HOME_MS 600u                           /* HOME held this long: the settings */
#define OVL_Y 196                              /* the settings band: rows OVL_Y .. 239 */
#define PUSH_HALF (CV_MAX / 2u / 240u)         /* rows a canvas half holds */
#define SAVE_SKY_QUIET_MS 20000u               /* her sky is written when the keys have rested this long */

static const char *const GAME_NAME[] = {"FREE PLAY", "SONGS", "SHAPES", "PLAY ALONG", "KEYS", "GOODNIGHT"};
static const char *const MAT_NAME[MAT_N] = {"STEEL", "BRASS", "BRONZE", "ALUMINIUM", "BAMBOO", "GLASS"};
static const char *const BAND_NAME[3] = {"SOFT", "MEDIUM", "FULL"};
static const uint16_t BAND_VEL_Q8[3] = {140, 196, 256};   /* the band's bass, counter-melody and arpeggio */
static const uint8_t FIFTHS[12] = {0, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10, 5};

static struct {
    uint32_t last_ms, keys, btns;              /* the last frame; keys and buttons as last seen */
    uint8_t key_notes[NKEYS][3], key_n[NKEYS];
    uint32_t home_ms;                          /* HOME went down (0: up) */
    uint8_t open, used;                        /* the settings band is up; something was changed in it */
    uint8_t dirty;                             /* settings to save */
    uint8_t sky_dirty;
    uint32_t quiet_ms;                         /* the last key */
    char line[2][28];                          /* the settings band's two lines */
    uint32_t msg_until;                        /* a message (ui_say) shows until then */
    uint8_t shown;                             /* the band is on the screen */
    int bl;                                    /* the backlight the screen was last pushed at, 16..255 */
    uint8_t half;                              /* the canvas half to fill next */
    uint32_t cap_q12;                          /* MASTER's ceiling */
    uint32_t frames, frame_us, push_rows;
} ui;

int ui_dirty(void) { return ui.dirty; }

static void itoa_u(uint32_t v, char *b)
{
    char t[12];
    int n = 0, i;
    do
        t[n++] = (char)('0' + v % 10u);
    while ((v /= 10u) && n < 11);
    for (i = 0; i < n; i++)
        b[i] = t[n - 1 - i];
    b[n] = 0;
}

static void upper(char *d, const char *s, int max)
{
    int i;
    for (i = 0; i < max - 1 && s[i]; i++)
        d[i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
    d[i] = 0;
}

static void show(const char *a, const char *b)  /* the settings band's lines (and a screen reader's) */
{
    char t[60];
    int i, k = 0;
    upper(ui.line[0], a ? a : "", (int)sizeof ui.line[0]);
    upper(ui.line[1], b ? b : "", (int)sizeof ui.line[1]);
    ui.shown = 0;                              /* draw it again */
    if (ann_on()) {
        for (i = 0; a && a[i] && k < 28; i++)
            t[k++] = a[i];
        if (b && b[0])
            t[k++] = ' ';
        for (i = 0; b && b[i] && k < 58; i++)
            t[k++] = b[i];
        t[k] = 0;
        ann_say(t, 0, ANN_NOW);
    }
}
void ui_say(const char *a, const char *b)
{
    show(a, b);
    ui.msg_until = plat_ms() + 1300u;
}

/* ------------------------------------------------------------- sound --- */
static uint32_t cap_q12 = 3072;

void shapes_sound_init(void)
{
    km_init();
    band_init();
    km_mix_in = band_mix_in;
    km_set(P_REVERB, 26);
    km_set(P_SIZE, 55);
    km_set(P_DECAY, 45);
    km_set(P_HARD, 35);                        /* a soft thumb */
    km_set(P_CHORUS, 10);
    km_set(P_WIDTH, 60);
    band_reverb(40);
}

void shapes_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    km_render(out, n, gain_q12 < cap_q12 ? gain_q12 : cap_q12);
}

void shapes_panic(void)
{
    km_panic();
    band_panic();
}

static int pan_of(int key) { return (key - 13) * 6; }

static void sound_key(int k)                   /* what key k sounds, plucked: a chord a little strummed */
{
    int i, n = ui.key_n[k];
    for (i = 0; i < n; i++)
        km_pluck(ui.key_notes[k][i] * 100, 100, pan_of(k), i * 18);
}

static void voices(void)                       /* the core's other voices, to the band */
{
    uint8_t n, v, vo;
    while (sh_poll_voice(&S, &n, &v, &vo)) {
        uint32_t bv = v ? ((uint32_t)v * BAND_VEL_Q8[proj.band_lv % 3u] + 255u) >> 8 : 0u;
        switch (vo) {
        case SH_VOICE_HER:
            if (v)
                km_pluck(n * 100, v, 0, 0);
            break;
        case SH_VOICE_FRIEND:
            if (v)
                band_pluck(BK_FRIEND, n, v);
            else
                band_release(n);
            break;
        case SH_VOICE_CHORDS:
            if (v)
                band_chord_on(n, v);
            else
                band_chord_off(n);
            break;
        case SH_VOICE_BASS:
            if (v)
                band_bass_on(n, (int)bv);
            else
                band_bass_off(n);
            break;
        case SH_VOICE_COUNTER:
            if (v)
                band_pluck(BK_COUNTER, n, (int)bv);
            break;
        case SH_VOICE_ARP:
            if (v)
                band_pluck(BK_ARP, n, (int)bv);
            break;
        default:
            break;
        }
    }
    {
        int c = sh_click(&S);
        if (c)
            band_click(c == 2);
    }
}

/* -------------------------------------------------------------- keys --- */
static void keys_poll(void)
{
    uint32_t k = plat_keys(), ch = k ^ ui.keys;
    int i;
    if (!ch)
        return;
    for (i = 0; i < NKEYS; i++) {
        if (!((ch >> i) & 1u))
            continue;
        if ((k >> i) & 1u) {
            sh_key(&S, i, 100);
            ui.key_n[i] = (uint8_t)sh_key_notes(&S, i, ui.key_notes[i]);
            sound_key(i);
            ui.quiet_ms = plat_ms();
        } else {
            sh_key(&S, i, 0);                  /* (tines ring on: nothing to stop) */
        }
    }
    ui.keys = k;
}

/* ------------------------------------------------------------ settings --- */
static void apply_bands(void)
{
    band_level(BL_STRINGS, 60);
    band_level(BL_CHORD, 50);
    band_level(BL_BASS, 70);
    band_level(BL_CLICK, 45);
}

void project_apply(void)
{
    int i;
    sh_set_theme(&S, proj.theme);
    sh_set_names(&S, proj.names ? SH_NAMES_SOLFEGE : SH_NAMES_LETTERS);
    sh_set_map(&S, proj.map);
    sh_set_view(&S, proj.view ? SH_VIEW_STAFF : SH_VIEW_RING);
    sh_set_clef(&S, proj.clef);
    sh_set_tempo(&S, proj.bpm);
    sh_set_click(&S, proj.click);
    sh_set_chord_keys(&S, proj.chord_keys);
    sh_set_level(&S, proj.level);
    sh_set_part(&S, proj.part);
    sh_set_flow(&S, proj.flow);
    sh_echo_set(&S, proj.echo);
    sh_set_home(&S, proj.home);
    sh_set_mood(&S, proj.mood);
    sh_set_song(&S, proj.song);
    sh_set_game(&S, proj.game);
    for (i = 0; i < SH_SKY; i++)
        sh_sky_set(&S, i, proj.sky[i]);
    km_set(P_MATERIAL, proj.material);
    apply_bands();
    cap_q12 = proj.vol_cap * 512u;
}

static void changed(void)
{
    ui.dirty = 1;
    ui.used = 1;
}

static int wrap(int v, int d, int n) { return ((v + d) % n + n) % n; }
static int step(int32_t s) { return s > 0 ? 1 : s < 0 ? -1 : 0; }

static void say_game(void)
{
    char b[28];
    if (proj.game == SH_GAME_SONG || proj.game == SH_GAME_ALONG)
        upper(b, sh_song_title(proj.song), (int)sizeof b);
    else if (proj.game == SH_GAME_KEYS) {
        static const char *const N[12] = {"C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
        int i = 0;
        const char *m = sh_mood_name(proj.mood);
        for (; N[proj.home][i]; i++)
            b[i] = N[proj.home][i];
        b[i++] = ' ';
        for (; *m && i < 27; m++)
            b[i++] = *m >= 'a' && *m <= 'z' ? (char)(*m - 32) : *m;
        b[i] = 0;
    } else
        b[0] = 0;
    show(GAME_NAME[proj.game], b);
}

static void grownup_turn(int role, int32_t s)
{
    char b[16];
    int d = step(s);
    switch (role) {
    case EN_ALGO:
        proj.game = (uint8_t)wrap(proj.game, d, SH_GAME_NIGHT + 1);
        sh_set_song(&S, proj.song);
        sh_set_game(&S, proj.game);
        say_game();
        break;
    case EN_PRESET:
        if (proj.game == SH_GAME_KEYS) {
            proj.mood = (uint8_t)wrap(proj.mood, d, SH_MOODS);
            sh_set_mood(&S, proj.mood);
        } else {
            proj.song = (uint8_t)wrap(proj.song, d, sh_song_count());
            sh_set_song(&S, proj.song);
        }
        say_game();
        break;
    case EN_SELECT:
        if (proj.game == SH_GAME_KEYS) {      /* home steps round the circle of fifths: one note changes */
            int i;
            for (i = 0; i < 12 && FIFTHS[i] != proj.home; i++)
                ;
            proj.home = FIFTHS[wrap(i, d, 12)];
            sh_set_home(&S, proj.home);
            say_game();
        } else {
            proj.bpm = (uint8_t)(proj.bpm + d * 5 < 40 ? 40 : proj.bpm + d * 5 > 200 ? 200 : proj.bpm + d * 5);
            sh_set_tempo(&S, proj.bpm);
            itoa_u(proj.bpm, b);
            show("TEMPO", b);
        }
        break;
    case EN_K1:
        proj.view = (uint8_t)(d > 0);
        sh_set_view(&S, proj.view ? SH_VIEW_STAFF : SH_VIEW_RING);
        show("VIEW", proj.view ? "STAFF" : "RING");
        break;
    case EN_K2:
        proj.theme = (uint8_t)wrap(proj.theme, d, SH_THEME_COUNT);
        sh_set_theme(&S, proj.theme);
        show("THEME", sh_theme_name(proj.theme));
        break;
    case EN_K3:
        proj.material = (uint8_t)wrap(proj.material, d, MAT_N);
        km_set(P_MATERIAL, proj.material);
        show("KALIMBA", MAT_NAME[proj.material]);
        break;
    case EN_K4:
        proj.band_lv = (uint8_t)(d > 0 ? (proj.band_lv < 2 ? proj.band_lv + 1 : 2) : (proj.band_lv ? proj.band_lv - 1 : 0));
        show("BAND", BAND_NAME[proj.band_lv]);
        break;
    default:
        return;
    }
    changed();
}

static void grownup_button(int bt)
{
    switch (bt) {
    case B_ARP:
        proj.chord_keys ^= 1u;
        sh_set_chord_keys(&S, proj.chord_keys);
        show("CHORD KEYS", proj.chord_keys ? "ON" : "OFF");
        break;
    case B_SEQ:
        proj.part ^= 1u;
        sh_set_part(&S, proj.part);
        show("SONGS", proj.part ? "SHE PLAYS THE CHORDS" : "SHE PLAYS THE TUNE");
        break;
    case B_SEL:
        proj.level ^= 1u;
        sh_set_level(&S, proj.level);
        show("KEYS", proj.level ? "FOLLOW THE LIGHTS" : "ANY KEY");
        break;
    case B_REC:
        proj.flow ^= 1u;
        sh_set_flow(&S, proj.flow);
        show("PLAY ALONG", proj.flow ? "KEEPS GOING" : "WAITS FOR HER");
        break;
    case B_PLAY:
        proj.click ^= 1u;
        sh_set_click(&S, proj.click);
        show("CLICK", proj.click ? "ON" : "OFF");
        break;
    case B_EDIT:
        proj.names ^= 1u;
        sh_set_names(&S, proj.names ? SH_NAMES_SOLFEGE : SH_NAMES_LETTERS);
        show("NOTE NAMES", proj.names ? "DO RE MI" : "C D E");
        break;
    case B_GLO:
        proj.map ^= 1u;
        sh_set_map(&S, proj.map);
        show(proj.view ? "LABELS" : "MAP", proj.map ? "ON" : "OFF");
        break;
    case B_FX:
        proj.echo ^= 1u;
        sh_echo_set(&S, proj.echo);
        show("FRIEND ANSWERS", proj.echo ? "ON" : "OFF");
        break;
    case B_ENV:
        proj.leds ^= 1u;
        show("KEY LIGHTS", proj.leds ? "ON" : "OFF");
        break;
    case B_LFO:
        proj.clef = (uint8_t)wrap(proj.clef, 1, 3);
        sh_set_clef(&S, proj.clef);
        show("CLEF", proj.clef == 0 ? "TREBLE" : proj.clef == 1 ? "BASS" : "BOTH");
        break;
    case B_OCTDN:
    case B_OCTUP: {
        char b[16];
        int v = proj.vol_cap + (bt == B_OCTUP ? 1 : -1);
        proj.vol_cap = (uint8_t)(v < 1 ? 1 : v > 8 ? 8 : v);
        cap_q12 = proj.vol_cap * 512u;
        itoa_u(proj.vol_cap * 100u / 8u, b);
        b[3] = 0;
        show("LOUDEST", b);
        break;
    }
    default:
        return;
    }
    changed();
}

static void input(void)
{
    uint32_t b = plat_buttons(), pressed = b & ~ui.btns, now = plat_ms();
    int i;
    keys_poll();
    if ((b >> B_HOME) & 1u) {
        if (!ui.home_ms)
            ui.home_ms = now | 1u;
        if (!ui.open && now - ui.home_ms >= HOME_MS) {
            ui.open = 1;
            ui.used = 0;
            say_game();
            if (!ui.line[1][0]) {                  /* free play: the version and how busy the sound is */
                char t[28], c[12];
                int k = 0;
                const char *v = "SHAPES " OM_VERSION " CPU ";
                itoa_u(plat_cpu_pct(), c);
                for (; *v && k < 18; v++)
                    t[k++] = *v;
                for (i = 0; c[i] && k < 25; i++)
                    t[k++] = c[i];
                t[k++] = '%';
                t[k] = 0;
                upper(ui.line[1], t, (int)sizeof ui.line[1]);
            }
        }
    } else if (ui.home_ms) {
        ui.home_ms = 0;
        if (ui.open) {
            ui.open = 0;
            if (ui.dirty) {
                for (i = 0; i < SH_SKY; i++)
                    proj.sky[i] = (uint8_t)sh_sky(&S, i);
                if (project_save() == 0)
                    ui.dirty = 0;
                ui.sky_dirty = 0;
            }
        }
    }
    for (i = 0; i < NB; i++) {
        if (!((pressed >> i) & 1u) || i == B_HOME)
            continue;
        if (ui.open)
            grownup_button(i);
        else if (i == B_EDIT && proj.game == SH_GAME_FREE)
            sh_mirror(&S);                     /* the child's: the shape flips, major to minor */
    }
    ui.btns = b;
    for (i = 0; i < NE; i++) {
        int32_t s = plat_enc(i);
        if (!s)
            continue;
        if (ui.open)
            grownup_turn(i, s);
        else if (i == EN_K1 && proj.game == SH_GAME_FREE)
            sh_turn(&S, s > 0 ? 1 : -1);     /* the child's: the shape turns, a half step a click */
    }
}

/* ------------------------------------------------------------- screen --- */
static void band_draw(void)                    /* the settings band over rows OVL_Y .. 239 */
{
    uint16_t bg = RGB(14, 16, 22);
    cv_begin(240, 240 - OVL_Y, bg);
    cv_rect(0, 0, 240, 1, RGB(70, 74, 86));
    cv_text((240 - text_w(&FONT_S, ui.line[0])) / 2, 4, &FONT_S, ui.line[0], RGB(150, 156, 170));
    cv_text((240 - text_w(&FONT_B, ui.line[1])) / 2, 22, &FONT_B, ui.line[1], RGB(236, 238, 244));
    cv_blit(0, OVL_Y);
    lcd_sync();
    ui.shown = 1;
}

/* the rows the core changed, through the theme; at the backlight goodnight asks for (the FM-1's backlight is on or
 * off, so dimming is done in the colours) */
static void push(int all, int ymax)
{
    const int bl = ui.bl;
    int y = 0;
    uint32_t rows = 0;
    while (y < ymax) {
        uint16_t *buf;
        int y0, n = 0, i;
        if (!all && !S.fb.dirty[y]) {
            y++;
            continue;
        }
        y0 = y;
        lcd_sync();                            /* (the half about to be written may still be sending) */
        buf = cv_px + ui.half * PUSH_HALF * 240u;
        while (y < ymax && (all || S.fb.dirty[y]) && n < (int)PUSH_HALF) {
            sh_theme_row565(&S, y, buf + n * 240);
            y++;
            n++;
        }
        for (i = 0; i < n * 240; i++) {
            uint32_t c = buf[i];
            if (bl < 255) {
                uint32_t r = (c >> 11) * (uint32_t)bl >> 8, g = ((c >> 5) & 63u) * (uint32_t)bl >> 8,
                         b = (c & 31u) * (uint32_t)bl >> 8;
                c = r << 11 | g << 5 | b;
            }
            buf[i] = swap16(c);
        }
        lcd_blit(0, (uint32_t)y0, 240, (uint32_t)n, buf);
        ui.half ^= 1u;
        rows += (uint32_t)n;
    }
    ui.push_rows = rows;
}

static void screen(void)
{
    int want = ui.open || (ui.msg_until && plat_ms() < ui.msg_until), all = 0;
    int bl = sh_backlight(&S);
    bl = bl < 16 ? 16 : bl;
    bl = (bl + 8) & ~15;                       /* steps of 16: each a whole screen again */
    if (bl > 255)
        bl = 255;
    if (bl != ui.bl) {
        ui.bl = bl;
        all = 1;
    }
    if (!want && ui.msg_until)
        ui.msg_until = 0;
    if (!want && ui.shown) {                   /* the band went: what was under it, again */
        ui.shown = 0;
        all = 1;
    }
    push(all, want ? OVL_Y : SH_H);
    if (want && !ui.shown)
        band_draw();
}

/* ------------------------------------------------------------- lights --- */
static void lights(void)
{
    uint32_t lit = 0, dim = 0, bl = 0;
    int k;
    if (proj.leds || ui.open)
        for (k = 0; k < NKEYS; k++) {
            uint32_t v = sh_led(&S, k);
            if (v >= 40u || sh_guide(&S, k))
                lit |= 1u << k;
            else if (v >= 6u)
                dim |= 1u << k;
        }
    if (ui.open) {
        bl |= 1u << B_HOME;
        bl |= (uint32_t)proj.chord_keys << B_ARP | (uint32_t)proj.part << B_SEQ | (uint32_t)proj.level << B_SEL;
        bl |= (uint32_t)proj.flow << B_REC | (uint32_t)proj.click << B_PLAY | (uint32_t)proj.names << B_EDIT;
        bl |= (uint32_t)proj.map << B_GLO | (uint32_t)proj.echo << B_FX | (uint32_t)proj.leds << B_ENV;
    }
    plat_glow(ui.open);
    plat_keys_dim(dim);
    plat_leds(bl, lit);
}

/* ---------------------------------------------------------------- app --- */
void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    sh_init(&S);
    project_apply();
    ui.last_ms = plat_ms();
    ui.quiet_ms = ui.last_ms;
    ui.bl = 255;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    S.fb.force = 1;
}

void ui_frame(void)
{
    uint32_t now = plat_ms(), dt = now - ui.last_ms, t0 = plat_us();
    int i;
    ui.last_ms = now;
    if (dt > 100u)
        dt = 100u;
    input();
    sh_frame(&S, dt);
    voices();
    screen();
    lights();
    for (i = 0; i < SH_SKY; i++)               /* a song finished: its star, kept when the keys have rested */
        if ((uint8_t)sh_sky(&S, i) != proj.sky[i]) {
            proj.sky[i] = (uint8_t)sh_sky(&S, i);
            ui.sky_dirty = 1;
        }
    if (ui.sky_dirty && !ui.open && !plat_keys() && now - ui.quiet_ms > SAVE_SKY_QUIET_MS) {
        ui.sky_dirty = 0;
        project_save();
    }
    ann_tick(now);
    ui.frames++;
    ui.frame_us = plat_us() - t0;
}

void ui_input_only(void) { keys_poll(); }
