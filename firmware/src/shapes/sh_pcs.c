/* SPDX-License-Identifier: MIT */
#include "sh_pcs.h"

uint16_t sh_pcs_rotate(uint16_t set, int steps)
{
    uint32_t s = (uint32_t)(((steps % 12) + 12) % 12), m = set & 0xFFFu;
    return (uint16_t)(((m << s) | (m >> (12u - s))) & 0xFFFu);
}

uint16_t sh_pcs_mirror(uint16_t set, uint32_t axis2)
{
    uint16_t out = 0;
    for (uint32_t pc = 0; pc < 12u; pc++)
        if (set & (1u << pc))
            out |= (uint16_t)(1u << ((axis2 + 24u - pc) % 12u));
    return out;
}

uint32_t sh_pcs_mirror_axis(uint16_t set, uint32_t root)
{
    root %= 12u;                                      /* with a fifth over the root: the axis between them, so a major */
    return (set & (1u << ((root + 7u) % 12u))) ? 2u * root + 7u : 2u * root;   /* triad and its minor share root and fifth */
}

int sh_pcs_count(uint16_t set)
{
    int n = 0;
    for (uint32_t m = set & 0xFFFu; m; m &= m - 1u)
        n++;
    return n;
}

static uint16_t tri(uint32_t a, uint32_t b, uint32_t c) { return (uint16_t)((1u << (a % 12u)) | (1u << (b % 12u)) | (1u << (c % 12u))); }

int sh_pcs_plr(uint16_t t, char op, uint16_t *out)
{
    for (uint32_t r = 0; r < 12u; r++) {
        if (t == tri(r, r + 4u, r + 7u)) {            /* major on r */
            *out = op == 'P' ? tri(r, r + 3u, r + 7u) : op == 'L' ? tri(r + 4u, r + 7u, r + 11u) : tri(r + 9u, r, r + 4u);
            return op == 'P' || op == 'L' || op == 'R';
        }
        if (t == tri(r, r + 3u, r + 7u)) {            /* minor on r */
            *out = op == 'P' ? tri(r, r + 4u, r + 7u) : op == 'L' ? tri(r + 8u, r, r + 3u) : tri(r + 3u, r + 7u, r + 10u);
            return op == 'P' || op == 'L' || op == 'R';
        }
    }
    return 0;
}

static const char *const NOTE[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static const char *const IV[12] = { "unison", "half step", "whole step", "minor third", "major third", "fourth",
                                    "tritone", "fifth", "minor sixth", "major sixth", "minor seventh", "major seventh" };
static const struct { uint16_t shape; const char *name; } KIND[] = {   /* shapes with their root on C */
    { 0x091, "major" }, { 0x089, "minor" }, { 0x111, "augmented" }, { 0x049, "diminished" },
    { 0x0A1, "sus4" }, { 0x085, "sus2" }, { 0x491, "seventh" }, { 0x891, "major seventh" },
    { 0x489, "minor seventh" }, { 0x249, "diminished seventh" }, { 0x449, "half-diminished" },
    { 0x295, "pentatonic" }, { 0x555, "whole-tone scale" }, { 0xAB5, "major scale" },
};

static int put(char *b, int at, int len, const char *s)
{
    while (*s && at < len - 1)
        b[at++] = *s++;
    b[at] = 0;
    return at;
}

const char *sh_pcs_name(uint16_t set, char *b, int len)
{
    int n = sh_pcs_count(set), at = 0;
    b[0] = 0;
    if (n == 0)
        return b;
    uint32_t lo = 0;
    while (!(set & (1u << lo)))
        lo++;
    if (n == 1)
        return put(b, 0, len, NOTE[lo]), b;
    if (n == 2) {
        uint32_t hi = lo + 1u;
        while (!(set & (1u << hi)))
            hi++;
        uint32_t d = hi - lo;                         /* upward from the lower pitch class: C and G is a fifth */
        at = put(b, at, len, NOTE[lo]); at = put(b, at, len, " and "); at = put(b, at, len, NOTE[hi]);
        at = put(b, at, len, ": "); put(b, at, len, IV[d]);
        return b;
    }
    for (uint32_t r = 0; r < 12u; r++)
        for (unsigned k = 0; k < sizeof KIND / sizeof KIND[0]; k++)
            if (sh_pcs_rotate(KIND[k].shape, (int)r) == set) {
                at = put(b, at, len, NOTE[r]); at = put(b, at, len, " "); put(b, at, len, KIND[k].name);
                return b;
            }
    char num[3] = { (char)('0' + n / 10), (char)('0' + n % 10), 0 };
    at = put(b, at, len, n >= 10 ? num : num + 1);
    put(b, at, len, " notes");
    return b;
}

static const uint16_t CHORD[SH_CH_KINDS] = { 0x091, 0x089, 0x049, 0x111, 0x085, 0x0A1, 0x491, 0x891, 0x489, 0x249, 0x449 };
static const char *const SUFFIX[SH_CH_KINDS] = { "", "m", "^", "+", "sus2", "sus4", "7", "maj7", "m7", "^7", "%7" };
static const char *const SPELL[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

int sh_chord(uint16_t set, int bass_pc, uint32_t *root)
{
    for (int i = -1; i < 12; i++) {
        int r = i < 0 ? bass_pc : i;
        if (r < 0 || r > 11)
            continue;
        for (int k = 0; k < SH_CH_KINDS; k++)
            if (sh_pcs_rotate(CHORD[k], r) == set) {
                *root = (uint32_t)r;
                return k;
            }
    }
    return -1;
}

const char *sh_note_name(uint32_t pc) { return SPELL[pc % 12u]; }

const char *sh_chord_symbol(uint32_t root, int kind, char *b, int len)
{
    b[0] = 0;
    if (kind < 0 || kind >= SH_CH_KINDS)
        return b;
    put(b, put(b, 0, len, SPELL[root % 12u]), len, SUFFIX[kind]);
    return b;
}

static const char *const SOLFEGE[12] = { "Do", "Di", "Re", "Me", "Mi", "Fa", "Fi", "Sol", "Le", "La", "Te", "Ti" };

const char *sh_note_label(uint32_t pc, int style) { return style == SH_NAMES_SOLFEGE ? SOLFEGE[pc % 12u] : SPELL[pc % 12u]; }

const char *sh_chord_label(uint32_t root, int kind, int style, char *b, int len)
{
    b[0] = 0;
    if (kind < 0 || kind >= SH_CH_KINDS)
        return b;
    put(b, put(b, 0, len, sh_note_label(root, style)), len, SUFFIX[kind]);
    return b;
}

int sh_chord_minorish(int kind)
{
    return kind == SH_CH_MIN || kind == SH_CH_DIM || kind == SH_CH_M7 || kind == SH_CH_DIM7 || kind == SH_CH_HDIM7;
}

static const char *const ROMAN_MAJ[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
static const char *const ROMAN_MIN[12] = { "I", "bII", "II", "III", "#III", "IV", "#IV", "V", "VI", "#VI", "VII", "#VII" };
static const char *const ROMAN_SUFFIX[SH_CH_KINDS] = { "", "", "^", "+", "sus2", "sus4", "7", "maj7", "7", "^7", "%7" };

const char *sh_roman(uint32_t home_root, int home_kind, uint32_t root, int kind, char *b, int len)
{
    b[0] = 0;
    if (kind < 0 || kind >= SH_CH_KINDS)
        return b;
    uint32_t d = (root + 12u - home_root % 12u) % 12u;
    int at = put(b, 0, len, (sh_chord_minorish(home_kind) ? ROMAN_MIN : ROMAN_MAJ)[d]);
    if (sh_chord_minorish(kind))                      /* minor and diminished chords: lower case */
        for (int i = 0; i < at; i++)
            b[i] = b[i] == 'I' ? 'i' : b[i] == 'V' ? 'v' : b[i];
    put(b, at, len, ROMAN_SUFFIX[kind]);
    return b;
}
