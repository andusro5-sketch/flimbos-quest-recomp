#ifndef FLIMBO_VIC_H
#define FLIMBO_VIC_H
#include <stdint.h>

/* Framebuffer covers raster lines 16..287 and 32 px of side border each side of the
 * 320 px display window: 384 x 272 palette indices (0-15). */
#define VIC_FB_W 384
#define VIC_FB_H 272
#define VIC_FB_FIRST_LINE 16
#define VIC_FB_X0 32          /* fb x of display pixel 0 */
#define VIC_DISPLAY_FIRST_LINE 51

extern uint8_t vic_fb[VIC_FB_H][VIC_FB_W];
extern const uint32_t vic_palette[16];   /* 0x00RRGGBB */

/* Widescreen: an optional wider picture with VIC_WIDE_EXT extra pixels each side (16:9 with PAL pixels).
 * Outside the 40 columns, character cells come from vic_ext_cell (the game supplies them from its level map);
 * where it returns 0 the sides show the border colour. Sprites are drawn across the whole width. */
#define VIC_WIDE_EXT 64
#define VIC_WFB_W (VIC_FB_W + 2 * VIC_WIDE_EXT)
/* the widescreen playfield runs to the picture's edges: the extension plus the 4:3 picture's side border */
#define VIC_WIDE_OPEN (VIC_WIDE_EXT + VIC_FB_X0)
extern int vic_wide;                               /* 1 = also render vic_wfb */
extern uint8_t vic_wfb[VIC_FB_H][VIC_WFB_W];
extern int (*vic_ext_cell)(int row, int col, uint8_t *code, uint8_t *colour);   /* col < 0 or >= 40 */
extern int (*vic_ext_row_ok)(int row);
extern int vic_ext_cols;
extern void (*vic_wide_line_fix)(int raster, uint8_t *line, int width);   /* last change to a wide line */
/* full widescreen: the game's real (unwrapped) sprite x, recorded when the sprite x register was written;
 * used while the register still holds the value written then */
extern int vic_spr_xfull[8]; extern int vic_spr_xreg[8]; extern int vic_spr_inner[8];   /* xreg -1 = none */                            /* columns the game itself fills (40; Flimbo: 39) */              /* nonzero: this text row is extended (playfield) */

void vic_reset(void);
void vic_end_of_line(int raster);   /* hook into MachineHost.end_of_line */
#endif
