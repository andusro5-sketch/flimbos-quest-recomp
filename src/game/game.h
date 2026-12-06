#ifndef FLIMBO_GAME_H
#define FLIMBO_GAME_H
#include "../assets/assets.h"
#include "../assets/tape.h"

void game_boot(const GameAssets *A);     /* sets up RAM/CIA state and native hooks; PC = $AC00 */
int  native_load_next_level(void);       /* hook for $76D4 */
void game_install_ported_routines(void);
void game_boot_tape(const TapeAssets *A);
int  native_tape_button_wait(void);              /* hook for $5077 (tape build) */       /* canonical: original tape build */ /* hooks for routines ported to C (ported.c) */
#endif
