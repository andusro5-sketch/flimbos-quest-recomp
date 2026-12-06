/* hint.h - optional arrow pointing to the creature carrying a scroll, after a while without finding it. */
#ifndef FLIMBO_HINT_H
#define FLIMBO_HINT_H
#include <stdint.h>
typedef struct { int enabled; int delay_seconds; } HintOptions;
extern HintOptions hint_opt;
void hint_frame(void);   /* after each emulated frame (after session_frame) */
void hint_reset(void);
extern int hint_used_this_level;   /* the arrow came up on the current level */
/* draws into the palette-index picture; x0 = where the 4:3 picture starts, ext_cols = widescreen columns each side */
void hint_draw(uint8_t *fb, int pitch, int w, int h, int x0, int ext_cols);
#endif
