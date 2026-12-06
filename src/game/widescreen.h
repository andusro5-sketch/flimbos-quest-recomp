/* widescreen.h - extra level columns either side of the original 4:3 playfield. */
#ifndef FLIMBO_WIDESCREEN_H
#define FLIMBO_WIDESCREEN_H
#include "settings.h"
#include "c64/machine.h"
void widescreen_set(int mode);   /* WS_OFF or WS_FULL */
int  widescreen_mode(void);
void widescreen_frame(void);
void widescreen_observe_write(u16 a, u8 v);   /* full mode watches the sprite multiplexer */
int  widescreen_level_on_screen(void);       /* the playfield of a level is on screen (either buffer) */   /* call once per frame (keeps full mode's multiplexer change in place) */
#endif
