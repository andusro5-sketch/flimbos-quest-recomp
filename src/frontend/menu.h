/* menu.h - the port's pause menu: settings, extras and the achievements list. Drawn with the port's font
 * into the palette-index picture, so it looks the same in every window size. */
#ifndef FLIMBO_MENU_H
#define FLIMBO_MENU_H
#include <stdint.h>
#include "settings.h"
#include "input.h"

enum { MENU_NONE = 0, MENU_CLOSED = 1, MENU_CHANGED = 2, MENU_QUIT = 4, MENU_RESET = 8 };
typedef struct { int open, sel, page, top; InputDevice prev; int repeat; int armed; } Menu;   /* armed: QUIT/RESTART pressed once */

void menu_open(Menu *m);
/* one frame of menu input; returns MENU_* flags. Changes are made to *s directly. */
int  menu_update(Menu *m, Settings *s, const InputDevice *d);
void menu_draw(const Menu *m, const Settings *s, uint8_t *fb, int pitch, int w, int h, int x0);
#endif
