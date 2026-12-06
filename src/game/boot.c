/* Native replacements for the two pieces of crack code the game still depended on:
 *  - $7800 freezer restore stub  -> game_boot()
 *  - $76D4 crack level loader     -> native_load_next_level()  (hooked)
 * Both are verified against the interpreter running the original crack code (tests/lockstep_boot.c). */
#include "game.h"
#include "../c64/machine.h"
#include <string.h>

static const GameAssets *assets;

void game_boot(const GameAssets *A) {
    assets = A;
    machine_reset();
    memcpy(M.ram, A->boot, 65536);
    M.ram[1] = 0x37;
    /* what the $7800 stub does: */
    for (int x = 0; x < 256; x++) {
        bus_write((u16)x, M.ram[0x9B00 + x]);          /* zero page (incl. $01 = $77) */
        M.ram[0x100 + x] = M.ram[0x9C00 + x];          /* stack page */
        M.ram[0x200 + x] = 0;
    }
    for (int x = 0; x < 0x34; x++) M.ram[0x300 + x] = M.ram[0x9D00 + x];
    for (int x = 0; x < 16; x++) {
        bus_write((u16)(0xDC00 + x), M.ram[0x9D40 + x]);
        bus_write((u16)(0xDD00 + x), M.ram[0x9D50 + x]);
    }
    M.sp = 0x20; M.a = 0x35; M.x = 0x20; M.y = 0xC0;
    M.fi = 1; M.fn = 0; M.fz = 0;
    M.ram[1] = 0x35;
    M.pc = 0xAC00;
    machine_set_hook(0x76D4, native_load_next_level);
}

/* $76D4: load the next file (number $02A7+1) and decrunch it into the overlay regions.
 * Observable effects of the original, reproduced here:
 *   sprites off, SID volume 0, VIC IRQs off during load; file digit from $02A7; $02A7++;
 *   afterwards $D011=$1B, $D019=$71 (ack), $D01A=$F1, $DC0D=$01 (mask CIA1 timer A), $01=$35.
 *   Zero page $02-$FF is saved and restored around the load, so it is unchanged. */
int native_load_next_level(void) {
    int file = M.ram[0x02A7];               /* 0-based: 0 -> "1.*" */
    bus_write(0xD019, 0); bus_write(0xD01A, 0); bus_write(0xD015, 0); bus_write(0xD418, 0);
    M.ram[0x778E] = (u8)('1' + file);       /* the crack keeps the digit here; harmless, kept for parity */
    if (file >= 0 && file < 8) level_apply(assets, file, M.ram);
    M.ram[0x02A7]++;
    bus_write(0xD011, 0x1B);
    bus_write(0xD019, 0x71); bus_write(0xD01A, 0xF1);
    bus_write(0xDC0D, 0x01);
    M.ram[1] = 0x35;
    M.fi = 1;
    M.a = 0x35;                              /* last load in the original before RTS */
    M.x = 0;                                 /* its ZP restore loop (INX until wrap) leaves X = 0 */
    machine_rts();
    return 6;
}
