#ifndef FLIMBO_HOSTIO_H
#define FLIMBO_HOSTIO_H
enum { BUILD_DISK = 0, BUILD_TAPE = 1 };
void hostio_install(void);
void hostio_set_build(int build);
/* Call once per frame, before the frame runs: repairs a state the original game can get stuck in (see hostio.c).
 * Returns 1 when it repaired something. */
int  hostio_frame_fixes(void);
int  hostio_at_shop_door(void);   /* Flimbo stands at the shop's door */
int  hostio_at_door(void);        /* Flimbo is standing in a doorway (tape build) */
/* Around each frame: the jump button always jumps, even in a doorway (see hostio.c) */
void hostio_door_guard_begin(void);
void hostio_door_guard_end(void);
#endif
