/* Used when src/game/recomp_gen.c is absent (the public repository does not include it: it is the game's own
 * code, translated). The game then runs on the cycle-exact 6502 core, with identical results; the recompiled
 * C is a speed option for local builds (see docs/ARCHITECTURE.md, tools/recomp.py). */
#include "recomp.h"
const u16 recomp_entries[] = { 0 };
const int recomp_instruction_count = 0;
void recomp_run(u16 entry) { M.pc = entry; rc_bailed = 1; }
