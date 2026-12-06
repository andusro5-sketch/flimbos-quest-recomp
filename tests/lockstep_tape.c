/* Verifies the native cassette loader (tape build) against System 3's original loader running on the tape.
 * For each file: start state -> game code up to $7660 -> (a) original loader playing side B (game raster
 * IRQ muted, as during extraction) vs (b) native hook. The whole machine is compared on return.
 * usage: lockstep_tape flimbo_tape.bin side_b.tap */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c64/machine.h"
#include "game/game.h"
#include "game/hostio.h"

static TapeAssets *A;
static uint32_t pb[1 << 21];
static int fails;

static void run_to(u16 pc) { long g = 0; while (M.pc != pc && ++g < 5000000) if (cpu_step() < 0) break; }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s flimbo_tape.bin side_b.tap\n", argv[0]); return 1; }
    A = calloc(1, sizeof *A);
    if (tape_assets_load(argv[1], A)) { fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }
    FILE *f = fopen(argv[2], "rb"); static uint8_t d[4 << 20]; long n = fread(d, 1, sizeof d, f); fclose(f);
    long nb = 0; for (long i = 20; i < n;) { uint8_t b = d[i++]; if (b) pb[nb++] = b * 8; else { pb[nb++] = d[i] | d[i+1] << 8 | d[i+2] << 16; i += 3; } }
    static Machine ref, pre;
    for (int file = 0; file < 8; file++) {
        /* common pre-state */
        game_boot_tape(A); memset(machine_hooks, 0, sizeof machine_hooks);
        M.ram[0x02A7] = (u8)file;
        run_to(0x7660);
        pre = M;
        /* (a) original loader on tape */
        u8 d01a = M.vic[0x1A]; M.vic[0x1A] = 0;
        machine_tape_insert(pb, nb, A->level[file].tape_pos); machine_tape_play(1);
        u8 sp0 = M.sp; cpu_push(0xFF); cpu_push(0xFE);
        long g = 0; while (M.pc != 0xFFFF && ++g < 400000000L) if (cpu_step() < 0) break;
        M.sp = sp0; if (M.vic[0x1A] == 0) M.vic[0x1A] = d01a;
        machine_tape_insert(NULL, 0, 0);
        ref = M;
        /* (b) native */
        M = pre;
        game_boot_tape(A); M = pre;           /* hooks installed, state = pre */
        cpu_push(0xFF); cpu_push(0xFE);
        while (M.pc != 0xFFFF) { if (M.pc == 0x7660) { cpu_step(); continue; } if (cpu_step() < 0) break; }
        M.sp = sp0;
        /* compare */
        int diffs = 0;
        for (int a = 0; a < 65536; a++) {
            if (a >= 0x100 && a <= 0x100 + sp0) continue;
            if (ref.ram[a] != M.ram[a]) { if (diffs < 8) printf("   ram %04x: original %02x native %02x\n", a, ref.ram[a], M.ram[a]); diffs++; }
        }
        if (memcmp(ref.vic, M.vic, 0x2F)) { printf("   VIC registers differ\n"); diffs++; }
        if (memcmp(ref.sid, M.sid, 32)) { printf("   SID registers differ\n"); diffs++; }
        if (memcmp(ref.colram, M.colram, 1024)) { printf("   colour RAM differs\n"); diffs++; }
        for (int c = 0; c < 2; c++) {
            const Cia *x = c ? &ref.cia2 : &ref.cia1, *y = c ? &M.cia2 : &M.cia1;
            #define F(fld) if (x->fld != y->fld) { printf("   CIA%d %s: original %d native %d\n", c + 1, #fld, (int)x->fld, (int)y->fld); diffs++; }
            /* ta, tb, tod, tod_div measure elapsed time (the native load is instant): not compared */
            F(la) F(lb) F(cra) F(crb) F(icr_mask) F(icr_data) F(pra) F(prb) F(ddra) F(ddrb)
            F(sdr) F(pipe_a) F(pipe_b) F(int_pending) F(irq_out)
            #undef F
        }
        if (ref.a != M.a || ref.x != M.x || ref.y != M.y || ref.fc != M.fc || ref.fz != M.fz || ref.fi != M.fi || ref.fn != M.fn || ref.fv != M.fv || ref.fd != M.fd) { printf("   registers differ\n"); diffs++; }
        printf("file %d: %s (%d differences; original load took %llu frames, native 0)\n", file, diffs ? "FAIL" : "ok", diffs, (unsigned long long)(ref.frame - pre.frame));
        fails += diffs != 0;
    }
    return fails != 0;
}
