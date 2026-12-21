/* settings.h - flimbo.ini next to the executable: controls, sound and window options.
 * The file is plain "key = value" lines in [sections]; ';' or '#' start a comment.
 * A commented default file is written on first run. Unknown keys are ignored. */
#ifndef FLIMBO_SETTINGS_H
#define FLIMBO_SETTINGS_H

enum { WS_OFF, WS_FULL };
enum { ACT_LEFT, ACT_RIGHT, ACT_UP, ACT_DOWN, ACT_JUMP, ACT_SHOOT, ACT_CONFIRM, ACT_PAUSE, ACT_OPTION, ACT_MENU, ACT_COUNT };
#define SETTINGS_LIST 96   /* "W, Up" style list of names */

typedef struct {
    char keys[ACT_COUNT][SETTINGS_LIST];   /* keyboard: SDL key names, comma separated */
    char pad[ACT_COUNT][SETTINGS_LIST];    /* controller: SDL button names (a, b, x, y, back, start, dpup...) */
    int stick_deadzone;                    /* 0..32767 */
    int up_jumps;                          /* 1 = original control: up also jumps */
    int unlimited_lives;                   /* the game's own hidden switch (zero page $7F); pause menu only, off at every start */
    int stop_clock;                        /* disable timer: the level clock stands still; pause menu only, off at every start */
    int invincible;                        /* creatures can't hurt Flimbo; pause menu only, off at every start */
    int one_hit;                           /* the first shot kills any creature; pause menu only, off at every start */
    int sid_model;                         /* 6581 or 8580 */
    int volume;                            /* 0..100 % */
    int fullscreen;                        /* 0/1 */
    int scale;                             /* initial window size, multiples of 272 lines */
    int widescreen;
    int crt, integer_scale;                /* [window] picture options */
    int show_timer, show_progress, achievements, save_hiscores;   /* [extras] */
    int hint, hint_delay;
    int intro;                             /* [extras] show the cassette's loading screen and music at start */                  /* [extras] scroll-carrier arrow, seconds before it appears */                        /* WS_OFF (4:3) or WS_FULL (16:9, everything shown in the wider view) */
} Settings;

extern const char *const settings_action_names[ACT_COUNT];   /* "left", "right", ... as used in the file */
void settings_default(Settings *s);
/* returns 0 if the file was read, -1 if it does not exist; malformed lines are skipped (count in *bad if given) */
int  settings_load(const char *path, Settings *s, int *bad);
int  settings_save_default(const char *path);   /* writes the commented default file */
int  settings_save(const char *path, const Settings *s);   /* writes all settings (same commented layout) */
#endif
