/* menu.h - the port's pause menu: settings, extras and the achievements list. Drawn with the port's font
 * into the palette-index picture, so it looks the same in every window size. */
#ifndef FLIMBO_MENU_H
#define FLIMBO_MENU_H
#include <stdint.h>
#include "settings.h"
#include "input.h"

enum { MENU_NONE = 0, MENU_CLOSED = 1, MENU_CHANGED = 2, MENU_QUIT = 4, MENU_RESET = 8, MENU_PICKED = 16, MENU_SAVE_QUIT = 32 };
typedef struct { int open, sel, page, top; InputDevice prev; int repeat; int armed; int picked; int info; } Menu;   /* armed: QUIT/RESTART pressed once */

void menu_open(Menu *m);
void menu_open_page(Menu *m, int page);   /* page 2: a list of 7 (+ back); page 3: CONTINUE (level in info) or
                                             NEW GAME. The choice comes back in picked */
/* one frame of menu input; returns MENU_* flags. Changes are made to *s directly. */
int  menu_update(Menu *m, Settings *s, const InputDevice *d);
void menu_draw(const Menu *m, const Settings *s, uint8_t *fb, int pitch, int w, int h, int x0);
#endif
