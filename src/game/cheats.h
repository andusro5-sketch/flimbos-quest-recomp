/* Cheats from the pause menu's CHEATS page: applied to the game's own memory once a frame, before it runs.
 * Any of them on makes the game "cheated" (no achievements, records or leaderboards). */
#ifndef FLIMBO_CHEATS_H
#define FLIMBO_CHEATS_H

typedef struct {
    int unlimited_lives;   /* the game's own hidden switch, zero page $7F */
    int stop_clock;        /* disable timer: the clock's tick counter (zp $2A) is kept full */
    int invincible;        /* the shop's protection (zp $3F bit 0) kept on with a full countdown (zp $3D) */
    int one_hit;           /* every creature's health ($03D8,X) kept at 0: the first hit kills */
} Cheats;

/* during play only; a cheat switched off this frame gives back what the game had */
void cheats_apply(const Cheats *c);
int cheats_any(const Cheats *c);

#endif
