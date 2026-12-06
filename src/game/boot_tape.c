/* Runtime for the ORIGINAL tape build (canonical). Starts from the machine state the original reaches at
 * its first level-load call ($7500) and replaces only the cassette loader ($7660, X = file) with a native
 * routine that applies exactly what the original loader writes (captured by tape_extract). Everything else,
 * including the level relocation code at $7500/$7503/$75B9, runs as the original program. */
#include "game.h"
#include "hostio.h"
#include "../c64/machine.h"
#include <string.h>

static const TapeAssets *tape_assets;

static int native_cassette_load(void) {
    int file = M.x & 7;
    tape_level_apply(tape_assets, file);
    machine_rts();
    return 6;
}

/* $5077: in-game tape-button wait (used by "REWIND TAPE AND PRESS PLAY" when level 1 must be re-read).
 * The original waits for PLAY released for 4 frames, then pressed for 4 frames, then switches the motor on.
 * With native loading there is no tape to wind: behave as an instant STOP + PLAY and leave the same state. */
int native_tape_button_wait(void) {
    M.ram[0x5094] = 0xD0;                 /* last wait was "pressed" */
    M.ram[0x50A0] = 0xFF;                 /* counter ran out */
    u8 port = (u8)(bus_read(1) & ~0x10);  /* the final BIT $01 saw PLAY pressed */
    M.fv = (port >> 6) & 1;
    bus_write(0x0001, 0x05);              /* motor on */
    M.a = 0x05; M.y = 0x03; M.fn = 0; M.fz = 0;
    machine_rts();
    return 6;
}

void game_boot_tape(const TapeAssets *A) {
    tape_assets = A;
    M = A->start;
    M.take_irq = M.take_nmi = 0;
    machine_tape_insert(NULL, 0, 0);
    memset(machine_hooks, 0, sizeof machine_hooks);
    machine_set_hook(0x7660, native_cassette_load);
    machine_set_hook(0x5077, native_tape_button_wait);
    hostio_set_build(BUILD_TAPE);
}
