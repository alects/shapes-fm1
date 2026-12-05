/* SPDX-License-Identifier: MIT */
/* Between sh_ring.c and sh_echo.c only. */
#ifndef SH_ECHO_H
#define SH_ECHO_H
#include "shapes.h"

void sh_echo_init(sh_t *s);
void sh_echo_key(sh_t *s, int key, int down);         /* her keys, from sh_key */
void sh_echo_frame(sh_t *s, uint32_t dt);             /* from sh_frame, before drawing */
void sh_ripple_at(sh_t *s, int32_t radius, uint32_t pc, int note, uint32_t inten, int small);   /* in sh_ring.c */
void sh_echo_sing(sh_t *s, int note, int on, int voice);
void sh_echo_out(sh_t *s, int note, int vel, int voice);   /* just heard, not drawn: the band's bass and broken chords */   /* the friend sounds a note for a game: heard, and drawn on its ring */

void sh_friend_init(sh_t *s);                         /* sh_friend.c */
void sh_friend_note(sh_t *s, int note, int sung, int on);   /* her note (sung 0) or its own (sung 1) */
void sh_friend_go(sh_t *s, int note, uint32_t ms);    /* hop to a note's point on the inner ring, arriving in ms */
void sh_friend_cheer(sh_t *s);                        /* a chord: ^ ^ eyes and a double hop */
void sh_friend_cheer_big(sh_t *s);
void sh_friend_beat(sh_t *s, int beat);               /* keys & feelings: the band's beat, as the feeling moves it */
void sh_friend_yawn(sh_t *s);                    /* home: longer, three hops, the first a big one */
void sh_friend_frame(sh_t *s, uint32_t dt);
void sh_friend_draw(sh_t *s);
void sh_friend_undraw(sh_t *s);                       /* at the start of a frame */

#endif
