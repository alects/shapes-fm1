/* SPDX-License-Identifier: MIT */
/* Note letters, solfège, chord symbols and Roman numerals, in single strokes. Characters: A-G, R M S L T, I V (numerals),
 * # (sharp), b (flat), m a j s u o e i l v, 0-9, = (the tempo mark), + (augmented), ^ (diminished: a raised circle), % (half-diminished: the
 * circle with a slash). cap: the letters' height, Q8. */
#ifndef SH_FONT_H
#define SH_FONT_H
#include "sh_gfx.h"

void    sh_text(sh_fb_t *fb, const char *t, int32_t cx, int32_t cy, int32_t cap, uint32_t slot, uint32_t inten);
int32_t sh_text_width(const char *t, int32_t cap);
int     sh_font_has(char c);

#endif
