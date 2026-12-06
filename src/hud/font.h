#ifndef FLIMBO_FONT_H
#define FLIMBO_FONT_H
#include <stdint.h>
#define FONT_W 5
#define FONT_H 7
int  font_glyph(char c, unsigned char rows[FONT_H]);
int  font_text_width(const char *s);
/* draws into a palette-index framebuffer; shadow = palette index, or -1 for none */
/* like font_draw, each pixel drawn sx wide and sy high (sx 2 = the C64's double-width sprites) */
void font_draw_scaled(uint8_t *fb, int pitch, int fbw, int fbh, int x, int y, const char *s, uint8_t colour, int sx, int sy);
void font_draw(uint8_t *fb, int pitch, int fbw, int fbh, int x, int y, const char *s, uint8_t colour, int shadow);
/* 3x5 capitals for small print; a letter every 4 pixels */
int  font_small_width(const char *s);
void font_draw_small(uint8_t *fb, int pitch, int fbw, int fbh, int x, int y, const char *s, uint8_t colour);
#endif
