/* SPDX-License-Identifier: MIT */
/* Between sh_ring.c and sh_staff.c only. */
#ifndef SH_STAFF_H
#define SH_STAFF_H
#include "shapes.h"

void sh_staff_key(sh_t *s, int key, int note, int down);   /* her keys, from sh_key */
void sh_staff_chord(sh_t *s, int root, int kind);    /* a chord just formed: it belongs to her latest notes */
void sh_staff_frame(sh_t *s, uint32_t dt);           /* the staff view's frame, after the fade */
void sh_staff_tempo(sh_t *s, int bpm);               /* sets it, keeping the beat's count and phase */

#endif
