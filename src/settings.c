#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

const char *const settings_action_names[ACT_COUNT] = { "left", "right", "up", "down", "jump", "shoot", "confirm", "pause", "option", "menu" };

static const char *const default_keys[ACT_COUNT] = {
    "A, Left", "D, Right", "W, Up", "S, Down", "W, Up", "Space, Left Ctrl, Right Ctrl", "Return, Space", "P", "Tab", "Escape" };
static const char *const default_pad[ACT_COUNT] = {
    "dpleft", "dpright", "dpup", "dpdown", "a", "x, b", "a", "", "back", "start" };

void settings_default(Settings *s) {
    memset(s, 0, sizeof *s);
    for (int i = 0; i < ACT_COUNT; i++) {
        snprintf(s->keys[i], SETTINGS_LIST, "%s", default_keys[i]);
        snprintf(s->pad[i], SETTINGS_LIST, "%s", default_pad[i]);
    }
    s->stick_deadzone = 8000; s->up_jumps = 0; s->sid_model = 6581; s->volume = 100; s->fullscreen = 0; s->scale = 3;
    s->crt = 0; s->integer_scale = 0; s->show_timer = 1; s->show_progress = 1; s->achievements = 1; s->save_hiscores = 1;
    s->hint = 0; s->hint_delay = 60; s->intro = 1;
}

static char *trim(char *p) {
    while (isspace((unsigned char)*p)) p++;
    char *e = p + strlen(p);
    while (e > p && isspace((unsigned char)e[-1])) *--e = 0;
    return p;
}
static int clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }

int settings_load(const char *path, Settings *s, int *bad) {
    FILE *f = fopen(path, "r");
    if (bad) *bad = 0;
    if (!f) return -1;
    char line[512], section[32] = "";
    while (fgets(line, sizeof line, f)) {
        for (char *c = line; *c; c++) if (*c == ';' || *c == '#') { *c = 0; break; }
        char *p = trim(line);
        if (!*p) continue;
        if (*p == '[') {
            char *e = strchr(p, ']');
            if (!e) { if (bad) (*bad)++; continue; }
            *e = 0; snprintf(section, sizeof section, "%s", trim(p + 1));
            for (char *c = section; *c; c++) *c = (char)tolower((unsigned char)*c);
            continue;
        }
        char *eq = strchr(p, '=');
        if (!eq) { if (bad) (*bad)++; continue; }
        *eq = 0;
        char *k = trim(p), *v = trim(eq + 1);
        for (char *c = k; *c; c++) *c = (char)tolower((unsigned char)*c);
        int known = 0;
        if (!strcmp(section, "keyboard") || !strcmp(section, "controller")) {
            for (int i = 0; i < ACT_COUNT; i++) if (!strcmp(k, settings_action_names[i])) {
                snprintf(section[0] == 'k' ? s->keys[i] : s->pad[i], SETTINGS_LIST, "%s", v); known = 1; }
            if (!strcmp(section, "controller") && !strcmp(k, "stick_deadzone")) { s->stick_deadzone = clampi(strtol(v, 0, 10), 0, 32767); known = 1; }
        } else if (!strcmp(section, "game")) {
            if (!strcmp(k, "up_jumps")) { s->up_jumps = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "unlimited_lives")) known = 1;   /* older files: ignored, help is off at every start */
        } else if (!strcmp(section, "sound")) {
            if (!strcmp(k, "sid_model")) { s->sid_model = atoi(v) == 8580 ? 8580 : 6581; known = 1; }
            if (!strcmp(k, "volume")) { s->volume = clampi(strtol(v, 0, 10), 0, 100); known = 1; }
        } else if (!strcmp(section, "extras")) {
            if (!strcmp(k, "timer")) { s->show_timer = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "progress")) { s->show_progress = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "achievements")) { s->achievements = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "save_hiscores")) { s->save_hiscores = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "intro")) { s->intro = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "hint")) known = 1;               /* older files: ignored, help is off at every start */
            if (!strcmp(k, "hint_delay")) { s->hint_delay = clampi(strtol(v, 0, 10), 0, 3600); known = 1; }
        } else if (!strcmp(section, "window")) {
            if (!strcmp(k, "fullscreen")) { s->fullscreen = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "scale")) { s->scale = clampi(strtol(v, 0, 10), 1, 8); known = 1; }
            if (!strcmp(k, "crt")) { s->crt = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "integer_scale")) { s->integer_scale = atoi(v) != 0; known = 1; }
            if (!strcmp(k, "widescreen")) {
                for (char *c = v; *c; c++) *c = (char)tolower((unsigned char)*c);
                if (!strcmp(v, "off") || !strcmp(v, "0")) { s->widescreen = WS_OFF; known = 1; }
                /* "scenery" was a second widescreen mode in 0.1; old settings files get the one that remains */
                else if (!strcmp(v, "on") || !strcmp(v, "full") || !strcmp(v, "scenery") || !strcmp(v, "1")) { s->widescreen = WS_FULL; known = 1; }
            }
        }
        if (!known && bad) (*bad)++;
    }
    fclose(f);
    return 0;
}

int settings_save_default(const char *path) { Settings d; settings_default(&d); return settings_save(path, &d); }

static const char *ws_name(int w) { return w == WS_FULL ? "on" : "off"; }

int settings_save(const char *path, const Settings *d) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f,
        "; Flimbo's Quest - settings. Delete this file to get the defaults back.\n"
        "; The pause menu (Esc / Start) changes most of these while playing.\n"
        ";\n"
        "; Keyboard: SDL key names (Shift, Ctrl, Alt, Enter also work), several separated by commas, e.g. \"Left Shift\", \"Keypad 8\", \"Right Alt\".\n"
        ";   Full list: https://wiki.libsdl.org/SDL2/SDL_Scancode (names as in SDL_GetScancodeName)\n"
        "; Controller: a b x y back start guide leftshoulder rightshoulder leftstick rightstick\n"
        ";   dpup dpdown dpleft dpright, lt rt (also Cross Circle Square Triangle LB RB LT RT). Buttons are named by position on an Xbox pad:\n"
        ";   a = bottom (Cross), b = right (Circle), x = left (Square), y = top (Triangle).\n"
        "; The left stick always moves; up/down on it navigate menus.\n"
        ";\n"
        "; up/down are for menus and the shop. In play only 'jump' jumps (unless up_jumps = 1).\n"
        "; pause = the game's own pause (was RUN/STOP); menu = the port's pause menu.\n\n"
        "[keyboard]\n");
    for (int i = 0; i < ACT_COUNT; i++) fprintf(f, "%-8s = %s\n", settings_action_names[i], d->keys[i]);
    fprintf(f, "\n[controller]\n");
    for (int i = 0; i < ACT_COUNT; i++) fprintf(f, "%-8s = %s\n", settings_action_names[i], d->pad[i]);
    /* comments sit on their own lines, never after a value, so launchers that edit single lines read values cleanly */
    fprintf(f, "; 0..32767\nstick_deadzone = %d\n\n", d->stick_deadzone);
    fprintf(f, "[game]\n"
               "; 1 = the original joystick control: pushing up also jumps\nup_jumps = %d\n"
               "; Cheats (unlimited lives, disable timer, invincible, one-hit kills, scroll hint) are set in the pause menu\n; and are off at every start.\n\n",
               d->up_jumps);
    fprintf(f, "[sound]\n"
               "; 6581 (original C64, what the music was written for) or 8580 (C64C). F10 switches.\nsid_model = %d\n"
               "; 0..100\nvolume = %d\n\n", d->sid_model, d->volume);
    fprintf(f, "[window]\n"
               "; F11 or Alt+Enter switches\nfullscreen = %d\n"
               "; window size at start\nscale = %d\n"
               "; off = original 4:3\n"
               "; on = 16:9: more of the level at the sides, enemies shown wherever they are\n"
               "; The game itself runs exactly as the original either way. F9 switches.\n"
               "widescreen = %s\n"
               "; 1 = scanlines and a soft glow, like a TV of the time\ncrt = %d\n"
               "; 1 = only whole-number scaling (sharpest pixels, black edges)\ninteger_scale = %d\n\n",
               d->fullscreen, d->scale, ws_name(d->widescreen), d->crt, d->integer_scale);
    fprintf(f, "; additions of this port; the game itself is not changed by them\n[extras]\n"
               "; the cassette's loading screen and music when the game starts\nintro = %d\n"
               "; run timer and level split above the playfield\ntimer = %d\n"
               "; how far through the level you are, and mystery-code letters found\nprogress = %d\n"
               "; achievements (list in the pause menu), kept in flimbo_save.txt\nachievements = %d\n"
               "; keep the high-score table between sessions (flimbo_save.txt)\nsave_hiscores = %d\n"
               "; scroll hint (switched on in the pause menu): seconds without finding a scroll before the arrow\n"
               "; points to the creature carrying one (0 = at once)\nhint_delay = %d\n",
               d->intro, d->show_timer, d->show_progress, d->achievements, d->save_hiscores, d->hint_delay);
    fclose(f);
    return 0;
}
