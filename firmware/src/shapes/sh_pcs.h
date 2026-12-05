/* SPDX-License-Identifier: MIT */
/* Pitch-class sets as 12-bit masks (bit pc set: that note is in the set; C = 0). The music theory the ring draws. */
#ifndef SH_PCS_H
#define SH_PCS_H
#include <stdint.h>

static inline uint32_t sh_pc(int midi) { return (uint32_t)(((midi % 12) + 12) % 12); }

/* the hue slot of a pitch class: its place on the circle of fifths (C 0, G 1, D 2 ...), so notes that sound well
 * together get neighbouring colours and the pentatonic C D E G A is one unbroken arc */
static inline uint32_t sh_hue(uint32_t pc) { return (pc * 7u) % 12u; }

uint16_t sh_pcs_rotate(uint16_t set, int steps);          /* transpose: the same shape turned */
uint16_t sh_pcs_mirror(uint16_t set, uint32_t axis2);     /* reflect: pc -> (axis2 - pc) mod 12 */
uint32_t sh_pcs_mirror_axis(uint16_t set, uint32_t root); /* the axis2 that swaps a triad's major and minor */
int      sh_pcs_count(uint16_t set);
int      sh_pcs_plr(uint16_t triad, char op, uint16_t *out); /* neo-Riemannian P, L or R; 0 if not a major/minor triad */
const char *sh_pcs_name(uint16_t set, char *buf, int len); /* "C major", "a fifth" ... for grown-ups' screens only */

/* Chords as the toy shows them: exactly these notes (any octaves) make one of these kinds. The bass note's pitch
 * class is tried first as the root, so C E G A over a C... is still found (as A m7: no sixth chords here), and C F G
 * with C in the bass is Csus4, with F in the bass Fsus2. */
enum { SH_CH_MAJ, SH_CH_MIN, SH_CH_DIM, SH_CH_AUG, SH_CH_SUS2, SH_CH_SUS4,
       SH_CH_7, SH_CH_MAJ7, SH_CH_M7, SH_CH_DIM7, SH_CH_HDIM7, SH_CH_KINDS };
int sh_chord(uint16_t set, int bass_pc, uint32_t *root);  /* the kind, or -1 */
const char *sh_chord_symbol(uint32_t root, int kind, char *buf, int len);   /* "C", "Am", "Bo", "G7" (sh_font's characters) */
const char *sh_note_name(uint32_t pc);                     /* C C# D Eb E F F# G Ab A Bb B, as sh_font writes them */

enum { SH_NAMES_LETTERS, SH_NAMES_SOLFEGE };                /* fixed do: C is Do */
const char *sh_note_label(uint32_t pc, int style);         /* "Eb" or "Me" */
const char *sh_chord_label(uint32_t root, int kind, int style, char *buf, int len);   /* "Am" or "Lam" */
int sh_chord_minorish(int kind);                           /* minor, diminished, m7, dim7, half-dim: a lower-case numeral */
/* the chord as a Roman numeral from a home chord: in C, G7 is "V7" and A minor "vi"; from A minor, C is "III" */
const char *sh_roman(uint32_t home_root, int home_kind, uint32_t root, int kind, char *buf, int len);

#endif
