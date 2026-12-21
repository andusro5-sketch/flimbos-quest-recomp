/* Cheats, each through something the game already has:
 *
 * Unlimited lives  zp $7F, the original's own switch: $15F8 skips DEC $02AF when it is set.
 * Disable timer    the clock counts a second each time zp $2A runs out ($2898 DEC $2A, reloaded with $30).
 * Invincible       the protection sold in the shop ($2A8A): zp $3F bit 0, worn off by zp $3D ($28E3, the last
 *                  $20 counts flash). While it is on, touching a creature ($42BE) scores it instead of killing
 *                  Flimbo ($42CC -> $43BF). Falling off the bottom of the screen still loses a life, and so
 *                  does the clock running out.
 * One-hit kills    a shot takes 1 from the creature's health $03D8,X (3 with the weapon upgrade, $43B3, table
 *                  $4CE0) and kills it when that goes below 0. Nothing else reads $03D8, so holding it at 0
 *                  makes every first hit a kill.
 */
#include "cheats.h"
#include "c64/machine.h"

static int was_invincible;

void cheats_apply(const Cheats *c) {
    M.ram[0x7F] = c->unlimited_lives ? 1 : 0;
    if (c->stop_clock) M.ram[0x2A] = 0x30;
    if (c->invincible) { M.ram[0x3F] |= 1; M.ram[0x3D] = 0xFF; }
    else if (was_invincible) { M.ram[0x3F] &= (u8)~1; M.ram[0x3D] = 0; }   /* switched off: no protection left over */
    was_invincible = c->invincible;
    if (c->one_hit) for (int x = 0; x < 6; x++) M.ram[0x03D8 + x] = 0;
}

int cheats_any(const Cheats *c) { return c->unlimited_lives || c->stop_clock || c->invincible || c->one_hit; }
