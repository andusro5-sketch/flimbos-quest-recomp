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
    press(&m, &s, down); press(&m, &s, ok); CHECK(m.page == 4 && m.sel == 0);   /* CHEATS page */
    press(&m, &s, ok); CHECK(s.unlimited_lives == 1);                           /* unlimited lives */
    press(&m, &s, down); CHECK(!s.stop_clock); press(&m, &s, ok); CHECK(s.stop_clock == 1);   /* disable timer */
    press(&m, &s, down); press(&m, &s, right); CHECK(s.invincible == 1);                       /* invincible */
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.one_hit == 1);                             /* one-hit kills */
    press(&m, &s, down); CHECK(!s.hint); press(&m, &s, right); CHECK(s.hint && s.hint_delay == 0);   /* hint: right = at once */
    press(&m, &s, down); press(&m, &s, ok); CHECK(m.page == 0 && m.sel == 1 && m.open);      /* BACK */
    press(&m, &s, ok); press(&m, &s, back); CHECK(m.page == 0 && m.open);                    /* Esc on the page goes back */
    press(&m, &s, down);                                      /* -> widescreen */
    CHECK(press(&m, &s, right) & MENU_CHANGED); CHECK(s.widescreen == WS_FULL);
    press(&m, &s, right); CHECK(s.widescreen == WS_OFF);
    press(&m, &s, down); press(&m, &s, ok); CHECK(s.crt == 1);  /* crt */
    for (int i = 0; i < 4; i++) press(&m, &s, down);          /* -> volume */
    InputDevice left = {0}; left.dpad_left = 1; press(&m, &s, left); CHECK(s.volume == 90);
    for (int i = 0; i < 3; i++) press(&m, &s, down);          /* -> loading screen */
    press(&m, &s, ok); CHECK(s.intro == 0);
    press(&m, &s, down);                                      /* -> achievements */
    press(&m, &s, ok); CHECK(m.page == 1); press(&m, &s, back); CHECK(m.page == 0 && m.open);
    CHECK(press(&m, &s, back) & MENU_CLOSED); CHECK(!m.open);
    /* bug report: Esc then keyboard Up (bound to both up and jump) wrapped round to QUIT and chose it */
    { menu_open(&m); InputDevice kup = {0}; kup.dpad_up = 1; kup.btn_jump = 1;
      int r = press(&m, &s, kup); CHECK(m.sel != 0 && !(r & MENU_QUIT)); CHECK(m.open);
      r = press(&m, &s, kup); CHECK(!(r & MENU_QUIT)); }
    /* QUIT and RESTART need a second press; moving away cancels */
    { menu_open(&m); InputDevice up = {0}; up.dpad_up = 1; press(&m, &s, up);     /* RESUME -> QUIT */
      CHECK(!(press(&m, &s, ok) & MENU_QUIT)); CHECK(m.open);
      CHECK(press(&m, &s, ok) & MENU_QUIT);
      menu_open(&m); press(&m, &s, up); press(&m, &s, ok); press(&m, &s, up); press(&m, &s, down);
      CHECK(!(press(&m, &s, ok) & MENU_QUIT));                                     /* armed again, not quit */
      menu_open(&m); press(&m, &s, up); press(&m, &s, up);                         /* -> RESTART GAME */
      CHECK(!(press(&m, &s, ok) & MENU_RESET)); CHECK(press(&m, &s, ok) & MENU_RESET); }
    /* Space is both confirm and shoot: it changes the option and does not close the menu */
    { menu_open(&m); InputDevice sp = {0}; sp.btn_confirm = 1; sp.btn_shoot = 1; press(&m, &s, down);
      press(&m, &s, sp); CHECK(m.page == 4 && m.open); int was = s.unlimited_lives; press(&m, &s, sp); CHECK(s.unlimited_lives != was); CHECK(m.open);
      InputDevice b = {0}; b.btn_shoot = 1; press(&m, &s, b); CHECK(m.page == 0 && m.open); CHECK(press(&m, &s, b) & MENU_CLOSED); }
    { menu_open_page(&m, 2); for (int i = 0; i < 3; i++) press(&m, &s, down);
      CHECK(press(&m, &s, ok) & MENU_PICKED); CHECK(m.picked == 4 && !m.open);
      menu_open_page(&m, 2); InputDevice up = {0}; up.dpad_up = 1; press(&m, &s, up);   /* wraps to BACK */
      int r = press(&m, &s, ok); CHECK(!(r & MENU_PICKED) && (r & MENU_CLOSED)); }
    { menu_open_page(&m, 3); m.info = 1;                                   /* a saved game: CONTINUE / NEW GAME */
      CHECK(press(&m, &s, ok) & MENU_PICKED); CHECK(m.picked == 1);
      menu_open_page(&m, 3); press(&m, &s, down); CHECK(press(&m, &s, ok) & MENU_PICKED); CHECK(m.picked == 2);
      menu_open_page(&m, 3); CHECK(!(press(&m, &s, back) & MENU_PICKED) && !m.open); }
    {   /* SAVE AND QUIT does nothing when no game is in progress */
      menu_open(&m); InputDevice up = {0}; up.dpad_up = 1; press(&m, &s, up); press(&m, &s, up); press(&m, &s, up);
      int r = press(&m, &s, ok); r |= press(&m, &s, ok); CHECK(!(r & MENU_SAVE_QUIT)); }
    if (argc > 1) {   /* picture for a visual check */
        static uint8_t fb[272][512]; memset(fb, 6, sizeof fb); menu_open(&m); m.sel = 2;
        menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
        FILE *f = fopen(argv[1], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f);
        m.page = 1; S.unlocked[0] = S.unlocked[8] = 1; memset(fb, 6, sizeof fb); menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
        f = fopen(argv[2], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f);
        if (argc > 5) { menu_open_page(&m, 4); m.sel = 2; memset(fb, 6, sizeof fb); menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
            f = fopen(argv[5], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f); }
        if (argc > 3) { menu_open_page(&m, 2); m.sel = 3; memset(fb, 6, sizeof fb); menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
            f = fopen(argv[3], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f); }
        if (argc > 4) { menu_open_page(&m, 3); m.info = 1; memset(fb, 6, sizeof fb); menu_draw(&m, &s, &fb[0][0], 512, 512, 272, 64);
            f = fopen(argv[4], "wb"); fprintf(f, "P5 512 272 15\n"); fwrite(fb, 1, sizeof fb, f); fclose(f); }
    }
    printf("%d failures\n", fails);
    return fails != 0;
}
