#include "settings.h"
#include <stdio.h>
#include <string.h>
static int fails;
static int same(const Settings *a, const Settings *b) {
    for (int i = 0; i < ACT_COUNT; i++) if (strcmp(a->keys[i], b->keys[i]) || strcmp(a->pad[i], b->pad[i])) return 0;
    return a->stick_deadzone == b->stick_deadzone && a->up_jumps == b->up_jumps && a->sid_model == b->sid_model && a->volume == b->volume &&
           a->fullscreen == b->fullscreen && a->scale == b->scale && a->widescreen == b->widescreen && a->crt == b->crt &&
           a->integer_scale == b->integer_scale && a->show_timer == b->show_timer && a->show_progress == b->show_progress &&
           a->achievements == b->achievements && a->save_hiscores == b->save_hiscores && a->intro == b->intro && a->unlimited_lives == b->unlimited_lives && a->stop_clock == b->stop_clock && a->hint == b->hint && a->hint_delay == b->hint_delay;
}
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
int main(void) {
    const char *p = "test_settings.ini"; FILE *f0;
    CHECK(settings_save_default(p) == 0);
    Settings a, b; settings_default(&a); memset(&b, 0x55, sizeof b); settings_default(&b);
    for (int i = 0; i < ACT_COUNT; i++) { strcpy(b.keys[i], "zz"); strcpy(b.pad[i], "zz"); }
    b.stick_deadzone = 1; b.sid_model = 8580; b.volume = 3; b.scale = 1; b.fullscreen = 1; b.up_jumps = 1;
    int bad = -1;
    CHECK(settings_load(p, &b, &bad) == 0 && bad == 0);
    CHECK(same(&a, &b));                                 /* default file round-trips to the defaults */
    a.crt = 1; a.unlimited_lives = 1; a.intro = 0; a.hint = 0; a.hint_delay = 90; a.widescreen = WS_FULL; a.volume = 40; a.show_timer = 0; strcpy(a.keys[ACT_JUMP], "Left Shift");
    CHECK(settings_save(p, &a) == 0); settings_default(&b); CHECK(settings_load(p, &b, &bad) == 0 && bad == 0);
    CHECK(!b.unlimited_lives); a.unlimited_lives = 0; CHECK(same(&a, &b));   /* help options are not kept: off at every start */
    a.hint = 1; a.stop_clock = 1; a.unlimited_lives = 1; CHECK(settings_save(p, &a) == 0); settings_default(&b);
    CHECK(settings_load(p, &b, &bad) == 0 && bad == 0 && !b.hint && !b.stop_clock && !b.unlimited_lives && b.hint_delay == 90);
    f0 = fopen(p, "w"); fprintf(f0, "[game]\nunlimited_lives = 1\n[extras]\nhint = 1\n"); fclose(f0);   /* files from older versions */
    settings_default(&b); CHECK(settings_load(p, &b, &bad) == 0 && bad == 0 && !b.unlimited_lives && !b.hint);
    FILE *f = fopen(p, "w");
    fprintf(f, "[window]\nwidescreen = Scenery\n  [Keyboard]\nJUMP = Left Shift ; comment\nshoot=  Keypad 0 , Right Alt\nnonsense\n[controller]\njump = b\nstick_deadzone = 99999\n"
               "[sound]\nsid_model=8580\nvolume = -5\n[window]\nscale = 12\nfullscreen=1\n[game]\nup_jumps = 1\nfoo = 1\n");
    fclose(f);
    settings_default(&b);
    CHECK(settings_load(p, &b, &bad) == 0);
    CHECK(bad == 2);                                     /* "nonsense" and "foo" */
    CHECK(!strcmp(b.keys[ACT_JUMP], "Left Shift"));
    CHECK(!strcmp(b.keys[ACT_SHOOT], "Keypad 0 , Right Alt"));
    CHECK(!strcmp(b.keys[ACT_LEFT], "A, Left"));         /* untouched keys keep defaults */
    CHECK(!strcmp(b.pad[ACT_JUMP], "b"));
    CHECK(b.widescreen == WS_FULL);    /* old "scenery" setting -> widescreen on */
    CHECK(b.stick_deadzone == 32767 && b.sid_model == 8580 && b.volume == 0 && b.scale == 8 && b.fullscreen == 1 && b.up_jumps == 1);
    CHECK(settings_load("does_not_exist.ini", &b, &bad) == -1);
    remove(p);
    printf("%d failures\n", fails);
    return fails != 0;
}
