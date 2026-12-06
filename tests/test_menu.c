/* pause menu: navigation and value changes (no SDL needed) */
#include "frontend/menu.h"
#include "game/session.h"
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static int press(Menu *m, Settings *s, InputDevice d) { InputDevice none = {0}; int r = menu_update(m, s, &d); r |= menu_update(m, s, &none); return r; }
int main(int argc, char **argv) {
    Settings s; settings_default(&s); Menu m = {0}; menu_open(&m);
    InputDevice down = {0}, right = {0}, ok = {0}, back = {0}; down.dpad_down = 1; right.dpad_right = 1; ok.btn_confirm = 1; back.btn_menu = 1;
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.unlimited_lives == 1);   /* unlimited lives */
    press(&m, &s, down);                                      /* -> widescreen */
    CHECK(press(&m, &s, right) & MENU_CHANGED); CHECK(s.widescreen == WS_FULL);
    press(&m, &s, right); CHECK(s.widescreen == WS_OFF);
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.crt == 1);  /* crt */
    for (int i = 0; i < 4; i++) press(&m, &s, down);          /* -> volume */
    InputDevice left = {0}; left.dpad_left = 1; press(&m, &s, left); CHECK(s.volume == 90);
    for (int i = 0; i < 3; i++) press(&m, &s, down);          /* -> hint */
    press(&m, &s, right); CHECK(s.hint && s.hint_delay == 120);
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.intro == 0);  /* loading screen */
    press(&m, &s, down);                                      /* -> achievements */
    press(&m, &s, ok); CHECK(m.page == 1); press(&m, &s, back); CHECK(m.page == 0 && m.open);
    CHECK(press(&m, &s, back) & MENU_CLOSED); CHECK(!m.open);
    if (argc > 1) {   /* picture for a visual check */
        static uint8_t fb[272][512]; memset(fb, 6, sizeof fb); menu_open(&m); m.sel = 2;
        menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
        FILE *f = fopen(argv[1], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f);
        m.page = 1; S.unlocked[0] = S.unlocked[8] = 1; memset(fb, 6, sizeof fb); menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
        f = fopen(argv[2], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f);
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
