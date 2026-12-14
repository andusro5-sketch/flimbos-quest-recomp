/* session.h - things the port adds around the game, without changing it: run timer and splits, level progress
 * and mystery-code letters, achievements, and the high-score table kept on disk. Everything is worked out by
 * watching the game's memory and writes; the only write into the game is loading the saved high-score table. */
#ifndef FLIMBO_SESSION_H
#define FLIMBO_SESSION_H
#include <stdint.h>

#define SESSION_FPS 50.1245   /* PAL C64 frame rate: times are counted in emulated frames */

enum {
    ACH_LEVEL1, ACH_LEVEL2, ACH_LEVEL3, ACH_LEVEL4, ACH_LEVEL5, ACH_LEVEL6, ACH_LEVEL7,
    ACH_QUEST, ACH_FLAWLESS, ACH_SHOPPER, ACH_SAVINGS, ACH_HIGH_ROLLER, ACH_HALL_OF_FAME, ACH_SPEED,
    ACH_NO_HELP, ACH_SHARP_EYES, ACH_CODE_BREAKER, ACH_FULL_SET, ACH_AGAINST_CLOCK, ACH_PHOTO_FINISH,
    ACH_IRON, ACH_PURIST, ACH_WINDOW_SHOPPER, ACH_BIG_SPENDER, ACH_MISER, ACH_RICH_PICKINGS,
    ACH_SECOND_WIND, ACH_PERSISTENCE, ACH_NIGHT_OWL,
    ACH_COUNT
};
typedef struct { const char *id, *name, *how; } AchievementInfo;
extern const AchievementInfo achievement_info[ACH_COUNT];

typedef struct {
    int show_timer, show_progress, achievements, save_hiscores;   /* options (flimbo.ini [extras]) */
    /* run */
    int running;                 /* a game is in progress */
    long run_frames;             /* since the game started */
    long level_start;            /* run_frames when the current level started */
    long splits[8];              /* run_frames when each level was completed (0 = not yet) */
    int level;                   /* 0..6 */
    int finished;                /* reached the ending */
    int cheated;                 /* unlimited lives was on in this game: no records or achievements */
    int continued;               /* this game was continued from a save: no whole-game records */
    /* records */
    long best_run;               /* frames, 0 = none */
    long best_level[7];
    unsigned char unlocked[ACH_COUNT];
    long games_played;
    /* on-screen message (achievement unlocked, new record) */
    char toast[48]; int toast_frames;
} Session;
extern Session S;

void session_init(const char *save_path);       /* loads the save file */
void session_after_boot(void);                  /* puts the saved high scores into the game */
void session_frame(void);                       /* after each emulated frame */
void session_mark_next_game(void);              /* the next game counts like one with unlimited lives */
#include "checkpoint.h"
void session_continue(const CheckpointInfo *c);   /* M has just been restored to a saved level start */
void session_mark_this_game(void);              /* this game does */
void session_set_unlimited_lives(int on);       /* the game's own switch (zero page $7F) */
/* each frame: whether the port's extras that change what you see or get are on (widescreen, hint arrow) */
void session_set_extras_on(int on);
/* draws the extras into a palette-index picture whose 4:3 part starts at x0 (0, or VIC_WIDE_EXT) */
void session_draw(uint8_t *fb, int pitch, int w, int h, int x0);
int  session_save(void);
void session_format_time(long frames, char *out, int n);   /* m:ss.cc */
#endif
