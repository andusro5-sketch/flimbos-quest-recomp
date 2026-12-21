/* flimbo-headless: runs the port without a window. Used for tests and CI.
 * usage: flimbo-headless assets.bin frames [-i inputscript] [-shot frame:file.ppm]... [-sidlog file]
 * input script lines: "<frame> <buttons>" where buttons is a string of: L R U D J S C P (left right up down
 * jump shoot confirm pause) or '-' for none; the state holds until the next line. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game/checkpoint.h"
#include "mods/mods.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include "game/game.h"
#include "game/hostio.h"
#include "input.h"
#include "assets/tape.h"
#include "game/shadow.h"
#include "game/recomp.h"
#include "game/widescreen.h"
#include "game/session.h"
#include "game/hint.h"
#include "game/cheats.h"
static Cheats cheats; static int use_cheats;
#include <stdlib.h>
static void write_ppm(const char *p);

static GameAssets A;
static TapeAssets TA;
typedef struct { long frame; char btn[16]; } Ev;
static Ev ev[4096]; static int nev, iev;
typedef struct { long frame; char path[256]; } Shot;
static Shot shots[256]; static int nshot;
static FILE *sidlog;
static int start_level = -1;
static const char *dumpram, *cont; static int noport, use_recomp = 1;
static u8 *wmap; static const char *wpath;
static unsigned rseed; static int rmode; static u8 *cov; static const char *covpath; static u8 *cimg; static const char *cimgpath;
typedef struct { long frame; u16 addr; u8 val; } Poke;
static Poke pokes[64]; static int npoke;
static long vicdump_frame = -1, cur_frame;   /* debug: -vic frame prints VIC/CIA2 state at a few raster lines */
static void eol_probe(int raster) {
    vic_end_of_line(raster);
    if (cur_frame == vicdump_frame && raster >= 196 && raster <= 230 && raster % 2 == 0) {
        fprintf(stderr, "line %3d: D015=%02X D01C=%02X D01D=%02X D025=%02X D026=%02X D02B=%02X spr4 x=%02X y=%02X ptr=%02X bank=%d D018=%02X\n", raster, M.vic[0x15], M.vic[0x1C], M.vic[0x1D], M.vic[0x25], M.vic[0x26], M.vic[0x2B], M.vic[8], M.vic[9], M.ram[0x07FC], 3 - (M.cia2.pra & 3), M.vic[0x18]);
    }
    if (0) {
        fprintf(stderr, "line %3d: D011=%02X D016=%02X D018=%02X bank=%d D020=%02X D021=%02X D022=%02X D023=%02X\n", raster, M.vic[0x11], M.vic[0x16], M.vic[0x18],
                3 - (M.cia2.pra & 3), M.vic[0x20], M.vic[0x21], M.vic[0x22], M.vic[0x23]);
    }
}   /* debug: -p frame:addr=val (hex addr/val) */   /* tape build: level file to load first (debug/screenshots) */

static void write_ppm(const char *p) {
    FILE *f = fopen(p, "wb"); if (!f) return;
    int w = vic_wide ? VIC_WFB_W : VIC_FB_W;
    static uint8_t pic[VIC_FB_H][VIC_WFB_W];
    for (int y = 0; y < VIC_FB_H; y++) memcpy(pic[y], vic_wide ? vic_wfb[y] : vic_fb[y], (size_t)w);
    session_draw(&pic[0][0], VIC_WFB_W, w, VIC_FB_H, vic_wide ? VIC_WIDE_EXT : 0);
    hint_draw(&pic[0][0], VIC_WFB_W, w, VIC_FB_H, vic_wide ? VIC_WIDE_EXT : 0, vic_wide ? VIC_WIDE_OPEN / 8 : 0);
    fprintf(f, "P6 %d %d 255\n", w, VIC_FB_H);
    for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) {
        uint32_t c = vic_palette[pic[y][x] & 15];
        fputc(c >> 16, f); fputc((c >> 8) & 255, f); fputc(c & 255, f);
    }
    fclose(f);
}
static void sid_write(u8 r, u8 v, uint64_t cyc) { if (sidlog) fprintf(sidlog, "%llu %02x %02x\n", (unsigned long long)cyc, r, v); }
static void trap(const char *w, u16 pc) { fprintf(stderr, "trap: %s at $%04X (frame %llu)\n", w, pc, (unsigned long long)M.frame); }

int main(int argc, char **argv) {
    const char *report = NULL;
    if (argc < 3) { fprintf(stderr, "usage: %s assets.bin frames [-i script] [-shot f:file.ppm] [-sidlog file]\n", argv[0]); return 1; }
    int tape_build = !tape_assets_load(argv[1], &TA);
    if (!tape_build && assets_load(argv[1], &A)) { fprintf(stderr, "cannot load %s (run flimbo-extract first)\n", argv[1]); return 1; }
    long frames = atol(argv[2]);
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "-i")) { FILE *f = fopen(argv[++i], "r"); while (f && nev < 4096 && fscanf(f, "%ld %15s", &ev[nev].frame, ev[nev].btn) == 2) nev++; if (f) fclose(f); }
        else if (!strcmp(argv[i], "-shot")) { char *s = argv[++i]; shots[nshot].frame = atol(s); snprintf(shots[nshot].path, 256, "%s", strchr(s, ':') + 1); nshot++; }
        else if (!strcmp(argv[i], "-sidlog")) sidlog = fopen(argv[++i], "w");
        else if (!strcmp(argv[i], "-level")) start_level = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-continue")) cont = argv[++i];
        else if (!strcmp(argv[i], "-mods")) { int n = mods_scan(argv[++i], NULL); fprintf(stderr, "mods: %d level(s)\n", n); }
        else if (!strcmp(argv[i], "-r")) { rseed = (unsigned)atoi(argv[++i]) * 2654435761u + 1; rmode = 1; }
        else if (!strcmp(argv[i], "-cov")) { covpath = argv[++i]; cov = calloc(65536, 1); FILE *cf = fopen(covpath, "rb"); if (cf) { if (fread(cov, 1, 65536, cf)) {} fclose(cf); } }
        else if (!strcmp(argv[i], "-shadow")) shadow_enable(1);
        else if (!strcmp(argv[i], "-noport")) { noport = 1; use_recomp = 0; }
        else if (!strcmp(argv[i], "-recomp")) use_recomp = 1;
        else if (!strcmp(argv[i], "-cimg")) { cimgpath = argv[++i]; cimg = calloc(65536, 1); FILE *cf = fopen(cimgpath, "rb"); if (cf) { if (fread(cimg, 1, 65536, cf)) {} fclose(cf); } }
        else if (!strcmp(argv[i], "-trace")) { machine_trace_frame = atol(argv[++i]); machine_trace_out = fopen(argv[++i], "w"); }
        else if (!strcmp(argv[i], "-session")) { S.show_timer = S.show_progress = S.achievements = S.save_hiscores = 1; session_init(argv[++i]); }
        else if (!strcmp(argv[i], "-cheats")) { const char *c = argv[++i]; cheats.unlimited_lives = !!strchr(c, 'L'); cheats.stop_clock = !!strchr(c, 'T'); cheats.invincible = !!strchr(c, 'I'); cheats.one_hit = !!strchr(c, 'K'); use_cheats = 1; }   /* L lives, T timer, I invincible, K one-hit kills */
        else if (!strcmp(argv[i], "-hint")) hint_opt.delay_seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-wide")) widescreen_set(atoi(argv[++i]));   /* 0 = off, 1 = on */
        else if (!strcmp(argv[i], "-vic")) vicdump_frame = atol(argv[++i]);
        else if (!strcmp(argv[i], "-verify")) { use_recomp = 1; recomp_verify(1); }
        else if (!strcmp(argv[i], "-dumpram")) dumpram = argv[++i];
        else if (!strcmp(argv[i], "-report")) report = argv[++i];   /* continue from a player's F12 problem report */
        else if (!strcmp(argv[i], "-wtrace")) { wpath = argv[++i]; wmap = calloc(65536, 1); FILE *wf = fopen(wpath, "rb"); if (wf) { if (fread(wmap, 1, 65536, wf)) {} fclose(wf); } }
        else if (!strcmp(argv[i], "-p") && npoke < 64) { unsigned a, v; long fr; if (sscanf(argv[++i], "%ld:%x=%x", &fr, &a, &v) == 3) { pokes[npoke].frame = fr; pokes[npoke].addr = (u16)a; pokes[npoke].val = (u8)v; npoke++; } }
    }
    hostio_install();
    if (tape_build) game_boot_tape(&TA); else game_boot(&A);
    session_after_boot();
    if (use_recomp && tape_build) recomp_install(); else if (!noport) game_install_ported_routines();
    machine_exec_trace = cov;
    machine_exec_image = cimg;
    machine_write_trace = wmap;
    if (start_level >= 0 && tape_build) M.ram[0x02A7] = (u8)start_level;
    if (report) {
        FILE *rf = fopen(report, "rb"); char mg[8]; uint32_t ver = 0, sz = 0;
        if (!rf || fread(mg, 1, 8, rf) != 8 || memcmp(mg, "FLIMBOSN", 8) || fread(&ver, 4, 1, rf) != 1 || fread(&sz, 4, 1, rf) != 1 || sz != sizeof M || fread(&M, sizeof M, 1, rf) != 1) {
            fprintf(stderr, "cannot load report %s\n", report); return 1; }
        {   /* reports from 0.4.7 on end with the version that made them */
            static char tail[4096]; size_t n = fread(tail, 1, sizeof tail - 1, rf); tail[n] = 0;
            const char *t = NULL;
            for (size_t i = 0; i + 8 <= n; i++) if (!memcmp(tail + i, "FLIMBOV:", 8)) { t = tail + i + 8; break; }
            fprintf(stderr, "report made by version %s\n", t ? t : "0.4.6 or earlier");
        }
        fclose(rf);
    }
    if (cont) {   /* a saved game (SAVE AND QUIT): carry on from the start of its level */
        CheckpointInfo ci;
        if (checkpoint_restore(cont, &ci)) { fprintf(stderr, "cannot read saved game %s\n", cont); return 1; }
        session_continue(&ci);
        fprintf(stderr, "continuing at level %d\n", ci.level + 1);
    }
    vic_reset();
    H.end_of_line = eol_probe; H.sid_write = sid_write; H.trap = trap;
    InputDevice d = {0};
    for (long fr = 0; fr < frames; fr++) {
        while (iev < nev && ev[iev].frame <= fr) {
            memset(&d, 0, sizeof d);
            for (char *c = ev[iev].btn; *c; c++) switch (*c) {
                case 'L': d.dpad_left = 1; break; case 'R': d.dpad_right = 1; break;
                case 'U': d.dpad_up = 1; break;   case 'D': d.dpad_down = 1; break;
                case 'J': d.btn_jump = 1; break;  case 'S': d.btn_shoot = 1; break;
                case 'C': d.btn_confirm = 1; break; case 'P': d.btn_start = 1; break; case 'Q': d.key_q = 1; break; }
            iev++;
        }
        if (rmode && iev >= nev && fr % 8 == 0) {   /* random play: hold a random control for a while */
            static int hold; if (--hold <= 0) { rseed ^= rseed << 13; rseed ^= rseed >> 17; rseed ^= rseed << 5;
                memset(&d, 0, sizeof d); unsigned r = rseed;
                d.dpad_right = (r & 3) != 0; d.dpad_left = (r & 3) == 0; d.btn_jump = (r >> 2) % 5 == 0; d.btn_shoot = (r >> 5) % 3 == 0;
                d.btn_confirm = (r >> 8) % 7 == 0; d.dpad_up = (r >> 11) % 9 == 0; d.dpad_down = (r >> 14) % 9 == 0; hold = 1 + (r >> 17) % 6; } }
        input_update(&d);
        cur_frame = fr;
        for (int k = 0; k < npoke; k++) if (pokes[k].frame == fr) M.ram[pokes[k].addr] = pokes[k].val;
        if (use_cheats && widescreen_level_on_screen()) cheats_apply(&cheats);
        widescreen_frame();
        hostio_frame_fixes();
        hostio_door_guard_begin();
        int frame_ok = machine_run_frame() >= 0;
        hostio_door_guard_end();
        if (!frame_ok) return 2;
        session_frame();
        hint_frame();
        for (int k = 0; k < nshot; k++) if (shots[k].frame == fr) write_ppm(shots[k].path);
        if (fr == vicdump_frame) {
            fprintf(stderr, "frame %ld VIC:", fr); for (int r = 0; r < 0x2F; r++) fprintf(stderr, " %02X", M.vic[r]);
            fprintf(stderr, "\nCIA2 PRA %02X DDRA %02X, $01=%02X\n", M.cia2.pra, M.cia2.ddra, M.ram[1]);
        }
    }
    fprintf(stderr, "ran %ld frames, pc $%04X, %llu cycles\n", frames, M.pc, (unsigned long long)M.cycles);
    if (sidlog) fclose(sidlog);
    if (dumpram) { FILE *df = fopen(dumpram, "wb"); fwrite(M.ram, 1, 65536, df); fclose(df); }
    if (wpath) { FILE *wf = fopen(wpath, "wb"); fwrite(wmap, 1, 65536, wf); fclose(wf); }
    if (cimgpath) { FILE *cf = fopen(cimgpath, "wb"); fwrite(cimg, 1, 65536, cf); fclose(cf); fprintf(stderr, "code image: %lu opcode conflicts\n", machine_exec_conflicts); }
    if (covpath) { FILE *cf = fopen(covpath, "wb"); fwrite(cov, 1, 65536, cf); fclose(cf); }
    if (use_recomp && tape_build) recomp_report();
    return 0;
}
