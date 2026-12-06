/* Verifies the native boot and level loader against the original crack code run by the interpreter.
 * usage: lockstep_boot flimbo_assets.bin D64-level-dir-unused */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/c64/machine.h"
#include "../src/game/game.h"

static GameAssets A;
static Machine snapA;
static int fails;

static u8 joy(u16 pc) { (void)pc; return (M.frame >= 100 && M.frame < 110) ? 0xEF : 0xFF; }

/* --- reference side: interpreter + serial-bus HLE so the crack loader can stream the level --- */
static uint8_t stream[65536]; static int slen, spos;
static int h_rts(void) { machine_rts(); return 6; }
static int h_open(void) { spos = 0; M.ram[0x90] = 0; machine_rts(); return 6; }
static int h_acptr(void) { M.a = spos < slen ? stream[spos] : 0; if (++spos >= slen) M.ram[0x90] |= 0x40; M.fc = 0; machine_rts(); return 6; }

/* skip_crack: also ignore Y - every caller of the loader ($7995->$5500/$59F4, $215D->$5503/$2B88, $2182->$29F5)
 * loads Y before reading it, and the original's Y came from KERNAL internals anyway. */
static void compare(const char *what, const Machine *a, const Machine *b, int skip_crack) {
    int d = 0;
    for (int i = 0; i < 65536; i++) {
        if (skip_crack && i >= 0x7500 && i < 0x7900) continue;   /* crack loader's own code/buffers */
        if (i >= 0x100 && i < 0x100 + (a->sp < b->sp ? a->sp : b->sp) + 1) continue; /* free stack */
        if (a->ram[i] != b->ram[i]) { if (d < 10) printf("   ram %04x: ref %02x native %02x\n", i, a->ram[i], b->ram[i]); d++; }
    }
    for (int i = 0; i < 0x2F; i++) if (a->vic[i] != b->vic[i]) { printf("   vic %02x: %02x vs %02x\n", i, a->vic[i], b->vic[i]); d++; }
    for (int i = 0; i < 32; i++) if (a->sid[i] != b->sid[i]) { printf("   sid %02x: %02x vs %02x\n", i, a->sid[i], b->sid[i]); d++; }
    if (memcmp(a->colram, b->colram, 1024)) { printf("   colour RAM differs\n"); d++; }
    if (a->cia1.icr_mask != b->cia1.icr_mask || a->cia1.cra != b->cia1.cra || a->cia1.la != b->cia1.la ||
        a->cia2.icr_mask != b->cia2.icr_mask || a->cia2.cra != b->cia2.cra || a->cia2.pra != b->cia2.pra || a->cia2.ddra != b->cia2.ddra) {
        printf("   CIA state differs\n"); d++; }
    if (a->pc != b->pc || a->sp != b->sp || a->a != b->a || a->x != b->x || (!skip_crack && a->y != b->y) || a->fi != b->fi) {
        printf("   regs: ref pc %04x sp %02x a %02x x %02x y %02x i %d | native pc %04x sp %02x a %02x x %02x y %02x i %d\n",
               a->pc, a->sp, a->a, a->x, a->y, a->fi, b->pc, b->sp, b->a, b->x, b->y, b->fi); d++; }
    printf("%s: %s (%d differences)\n", what, d ? "FAIL" : "ok", d);
    fails += d != 0;
}

static int run_to(u16 pc, long maxframes) {
    uint64_t f0 = M.frame;
    while (M.pc != pc) {
        int n = cpu_step(); if (n < 0) return -1;
        machine_clock(n);
        if ((long)(M.frame - f0) > maxframes) return -2;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s flimbo_assets.bin level-file-dir\n", argv[0]); return 1; }
    if (assets_load(argv[1], &A)) { fprintf(stderr, "cannot load assets\n"); return 1; }
    FILE *f;
    H.read_joy2 = joy;

    /* 1. boot: interpreter runs the freezer stub at $7800 until $AC00 */
    machine_reset(); memset(machine_hooks, 0, sizeof machine_hooks);
    memcpy(M.ram, A.boot, 65536); M.ram[1] = 0x37; M.sp = 0xF6; M.fi = 1; M.y = 0xC0; M.pc = 0x7800;
    while (M.pc != 0xAC00) if (cpu_step() < 0) { puts("ref boot trapped"); return 1; }
    snapA = M;
    game_boot(&A);
    compare("boot ($7800 stub vs game_boot)", &snapA, &M, 0);

    /* 2. level loads: start the game with each level (patch LDX #n at $7983) and compare after the load */
    Machine boot_ref = snapA;
    for (int lv = 0; lv < 7; lv++) {
    char path[512]; snprintf(path, sizeof path, "%s/level%d.prg", argv[2], lv + 1);
    f = fopen(path, "rb"); slen = (int)fread(stream, 1, sizeof stream, f); fclose(f);
    snapA = boot_ref; snapA.ram[0x7984] = (u8)lv;
    static const u16 rts_only[] = {0xFFBA, 0xFFBD, 0xED09, 0xEDC7, 0xEDEF, 0xF642, 0};
    M = snapA; memset(machine_hooks, 0, sizeof machine_hooks);
    for (int k = 0; rts_only[k]; k++) machine_set_hook(rts_only[k], h_rts);
    machine_set_hook(0xF3D5, h_open); machine_set_hook(0xEE13, h_acptr);
    int r = run_to(0x7995, 2000); uint64_t ref_frames = M.frame;
    if (r) { printf("reference run did not reach $7995 (%d)\n", r); return 1; }
    snapA = M;

    game_boot(&A); M.ram[0x7984] = (u8)lv;
    r = run_to(0x7995, 2000);
    if (r) { printf("native run did not reach $7995 (%d)\n", r); return 1; }
    printf("loader: reference took until frame %llu, native frame %llu\n", (unsigned long long)ref_frames, (unsigned long long)M.frame);
    char nm[64]; snprintf(nm, sizeof nm, "level %d load (crack loader vs native)", lv + 1);
    compare(nm, &snapA, &M, 1);
    }
    return fails != 0;
}
