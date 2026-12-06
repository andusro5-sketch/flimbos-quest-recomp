/* Verifies the native tape-button wait ($5077, tape build) against the original routine operated by a
 * scripted user (STOP, then PLAY). Starts where the game first calls it: level 3 loaded, game started.
 * usage: lockstep_prompt flimbo_tape.bin */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c64/machine.h"
#include "game/game.h"
static uint64_t f0;
static u8 joy(u16 pc) { (void)pc; long f = (long)(M.frame - f0); return ((f >= 60 && f < 70) || (f >= 900 && f < 910)) ? 0xEF : 0xFF; }
int main(int argc, char **argv) {
    TapeAssets *A = calloc(1, sizeof *A);
    if (argc < 2 || tape_assets_load(argv[1], A)) { fprintf(stderr, "usage: %s flimbo_tape.bin\n", argv[0]); return 1; }
    game_boot_tape(A); machine_hooks[0x5077] = NULL;
    f0 = M.frame; H.read_joy2 = joy; M.ram[0x02A7] = 2;
    long g = 0; while (M.pc != 0x5077 && ++g < 100000000L) if (cpu_step() < 0) return 1;
    if (M.pc != 0x5077) { puts("prompt not reached"); return 1; }
    static Machine pre, ref;
    pre = M; u8 sp0 = M.sp;
    /* (a) original, user: STOP for 6 frames then PLAY */
    static const uint32_t silence[1] = { 0xFFFFFFu };
    machine_tape_insert(silence, 1, 0); machine_tape_play(0);
    cpu_push(0xFF); cpu_push(0xFE);
    uint64_t s = M.frame;
    while (M.pc != 0xFFFF) { if (M.frame - s == 6) machine_tape_play(1); if (cpu_step() < 0) return 1; }
    machine_tape_insert(NULL, 0, 0);
    M.sp = sp0; ref = M;
    /* (b) native */
    M = pre; machine_tape_insert(silence, 1, 0); machine_tape_play(1);   /* the user has PLAY down at the end */
    cpu_push(0xFF); cpu_push(0xFE);
    native_tape_button_wait();
    machine_tape_insert(NULL, 0, 0);
    M.sp = sp0;
    int d = 0;
    for (int a = 0; a < 65536; a++) {
        if (a >= 0x100 && a <= 0x100 + sp0) continue;
        if (ref.ram[a] != M.ram[a]) { if (d < 8) printf("   ram %04x: original %02x native %02x\n", a, ref.ram[a], M.ram[a]); d++; }
    }
    if (ref.a != M.a || ref.x != M.x || ref.y != M.y || ref.fn != M.fn || ref.fz != M.fz || ref.fv != M.fv || ref.fc != M.fc || ref.fi != M.fi || ref.fd != M.fd || ref.pc != M.pc) {
        printf("   regs: original a%02x x%02x y%02x n%d z%d v%d c%d pc%04x | native a%02x x%02x y%02x n%d z%d v%d c%d pc%04x\n",
               ref.a, ref.x, ref.y, ref.fn, ref.fz, ref.fv, ref.fc, ref.pc, M.a, M.x, M.y, M.fn, M.fz, M.fv, M.fc, M.pc); d++; }
    printf("tape-button wait: %s (%d differences; original took %llu frames)\n", d ? "FAIL" : "ok", d, (unsigned long long)(ref.frame - pre.frame));
    return d != 0;
}
