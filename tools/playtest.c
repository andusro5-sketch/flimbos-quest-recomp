/* playtest.c - an automatic player that plays Flimbo's Quest from the title screen to the ending, to test the
 * port over whole games. Needs flimbo_tape.bin (made from your own cassette images).
 *
 *   playtest flimbo_tape.bin RUNS [first_seed] [max_frames_per_level]
 *
 * The player knows what the game knows (see src/game/hint.c and hostio.c): where the scroll carrier is, where
 * the shop door is. It walks there, jumps over obstacles, shoots, collects the scrolls the carrier drops and
 * takes them to the shop. Unlimited lives (the game's own switch) is on so a run is about reaching the end.
 * If it is stuck on a level for too long it is helped: first the missing letters are given (as if bought),
 * then, if it still cannot reach the shop, the shop is entered for it. Every help is counted and reported.
 *
 * Checks per run: every level is reached in order, the ending is reached, creatures are alive on every level,
 * the machine never traps, and the game returns to level 1 after the ending.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "c64/machine.h"
#include "c64/vic.h"
#include "game/game.h"
#include "game/hostio.h"
#include "input.h"
#include "assets/tape.h"
#include "game/recomp.h"
#include "game/widescreen.h"
#include "settings.h"

static TapeAssets TA;
static unsigned rng;
static unsigned rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static int cam(void) { return M.ram[0x0F] | (M.ram[0x10] << 8); }
static int player_col(void) { return cam() + (M.ram[0x16] - 0x48) / 4; }
static int level(void) { return M.ram[0x998C]; }
static int letters(void) { return M.ram[0x276F]; }
static int needed(void) { return M.ram[(u16)(0x7401 + (M.ram[0x998C] & 7))]; }

/* the carrier if alive (column), else the nearest place of a carrier creature; -1 if none */
static int carrier_y;
static int carrier_col(int *alive) {
    *alive = 0;
    if (M.ram[0x55]) for (int i = 0; i < 6; i++) if (M.ram[0x3DE + i] && M.ram[0x37E + i]) {
        int ox = (M.ram[0x366 + i] << 8) | M.ram[0x360 + i]; if (ox >= 0x8000) ox -= 0x10000;
        if (M.ram[0x366 + i] == 1 && ox - 0x48 > 320) ox -= 256;
        *alive = 1; carrier_y = M.ram[0x36C + i]; return cam() + (ox - 0x48) / 4;
    }
    u8 id[2] = { M.ram[0x4981], M.ram[0x4985] }; int best = -1, bd = 1 << 30;
    for (int k = 0; k < 2; k++) { int lo = -1, hi = -1;
        for (int c = 0; c < 400; c += 4) { const u8 *e = &M.ram[(u16)(0xBE70 + c)]; if (e[0] && e[2] == id[k]) { if (lo < 0) lo = c; hi = c; } }
        if (lo >= 0) { int m = (lo + hi) / 2 + 2, d = abs(m - player_col()); if (d < bd) { bd = d; best = m; } } }
    return best;
}
/* shop door, in the game's 16-pixel columns; the player's own 16-pixel column */
static int door_col16(void) { return M.ram[0xA23F]; }
static int player_col16(void) { int c = cam(); return (u8)((u8)((u8)(M.ram[0x16] - 0x59 - (1 - (c & 1))) >> 3) + (u8)(c >> 1)); }

typedef struct { int levels_done, ending, helped_letters, helped_shop, traps, no_creatures, frames, real_scrolls, gone_after_letter, back_to_level1; } RunStats;

static int run(unsigned seed, long max_per_level, RunStats *st) {
    memset(st, 0, sizeof *st);
    rng = seed * 2654435761u + 1;
    game_boot_tape(&TA); recomp_install(); vic_reset();
    InputDevice d; int hold = 0, dir = 1, stuck = 0, lastcam = -1;
    long fr = 0, level_start = -1; int cur_level = -1, started = 0, prev_letters = 0, alive_seen = 0;
    long ending_at = -1; int continue_after_ending = 0; (void)continue_after_ending;
    long carrier_gone_at = -1, lure_until = -1; int carrier_last = -1, was_alive = 0, lure_dir = 1;
    for (fr = 0; fr < max_per_level * 9 + 20000; fr++) {
        if (!getenv("PT_NOCHEAT")) M.ram[0x7F] = 1;          /* unlimited lives */
        memset(&d, 0, sizeof d);
        if (!started) {                                    /* title: press fire */
            if (fr % 50 < 5) d.btn_confirm = 1;
            if (M.ram[0x02AF] == 3 && fr > 200 && cam() >= 0) {}   /* set by the new-game code */
        }
        int lv = level();
        if (M.pc >= 0x1000 && fr > 900) started = 1;
        /* level bookkeeping */
        if (lv != cur_level && M.ram[0x02A7] >= 1 && M.ram[0x02A7] <= 7) {
            if (cur_level >= 0 && lv == cur_level + 1) st->levels_done++;
            cur_level = lv; level_start = fr; prev_letters = letters(); alive_seen = 0; carrier_gone_at = -1;
        }
        if (M.ram[0x02A7] == 8 && !st->ending) { st->levels_done++; st->ending = 1; ending_at = fr; }
        if (st->ending) { if (M.ram[0x02A7] == 1 && level() == 0) { st->back_to_level1 = 1; break; } if (getenv("PT_END") && (fr - ending_at) % 500 == 0) fprintf(stderr, "after ending +%ld: 02A7 %d level %d pc %04X\n", fr - ending_at, M.ram[0x2A7], level(), M.pc);
            if (fr - ending_at > 30000) break;
            continue_after_ending = 1; }
        for (int i = 0; i < 6; i++) if (M.ram[0x37E + i]) alive_seen = 1;
        static long letter_at = -1; static int seen_after;
        if (letters() > prev_letters) { st->real_scrolls += letters() - prev_letters; prev_letters = letters(); letter_at = fr; seen_after = 0; }
        if (letter_at >= 0) {                     /* creatures must still be about after a scroll is found */
            for (int i = 0; i < 6; i++) if (M.ram[0x37E + i]) seen_after = 1;
            if (fr - letter_at == 2500) { if (!seen_after && letters() < needed()) st->gone_after_letter++; letter_at = -1; }
        }
        long on_level = level_start >= 0 ? fr - level_start : 0;
        /* letters handed over by this tool skip the game's own bookkeeping, so inside the shop it may sell one
         * more than the level needs; keep the count at what is needed, as real play would */
        if (st->helped_letters && letters() > needed()) M.ram[0x276F] = (u8)needed();
        /* help when stuck: give the letters (as if bought), later enter the shop */
        if (!st->ending && on_level == max_per_level / 2 && letters() < needed()) { M.ram[0x276F] = (u8)needed(); prev_letters = needed(); st->helped_letters++; }
        if (M.ram[0x02A7] == 8) {}
        /* entering the shop for it: only while Flimbo is standing about normally (not falling or dying), the way a
         * player could walk in; poking it in mid-death leaves the game waiting for an interrupt that never comes */
        static long shop_help_due;
        if (on_level == 0) shop_help_due = 0;
        if (!st->ending && on_level >= max_per_level && on_level >= shop_help_due && M.ram[0x15] == 0) {
            int row = M.ram[0x73A2] + 3;
            if (row <= 22 && M.pc >= 0x1000 && M.pc < 0x2C00) {
                if (letters() > needed()) M.ram[0x276F] = (u8)needed();
                M.ram[0x0015] = 1; st->helped_shop++; shop_help_due = on_level + 1500;
            }
        }
        if (!st->ending && on_level > max_per_level + 9000) {        /* hopeless */
            if (getenv("PT_WHY")) fprintf(stderr, "stopped: level %d pc %04X zp15 %d 19F0 %d 877E %d lives %d row %d\n", lv + 1, M.pc, M.ram[0x15], M.ram[0x19F0], M.ram[0x877E], M.ram[0x2AF], M.ram[0x73A2] + 3);
            break; }

        /* where to go */
        int alive, target, pc = player_col(), want_shop = letters() >= needed();
        int cc = carrier_col(&alive);
        if (was_alive && !alive) { carrier_gone_at = fr; }
        if (alive) carrier_last = cc;
        was_alive = alive;
        if (want_shop) target = -1000;                      /* go by 16-pixel columns, below */
        else if (carrier_gone_at >= 0 && fr - carrier_gone_at < 600 && carrier_last >= 0) target = carrier_last;   /* pick up the drop */
        else target = cc;
        int diff;
        if (want_shop) diff = (door_col16() - player_col16()) * 2;
        else diff = target < 0 ? (int)(rnd() % 3) - 1 : target - pc;
        /* creatures come to life only as their place scrolls into range: standing at an empty place does
         * nothing, so walk ~70 columns away and come back */
        if (!want_shop && !alive && target >= 0 && abs(diff) < 20 && !(carrier_gone_at >= 0 && fr - carrier_gone_at < 600) && fr > lure_until) {
            lure_dir = (rnd() & 1) ? 1 : -1; if (target < 60) lure_dir = 1; if (target > 340) lure_dir = -1;
            lure_until = fr + 400;
        }
        if (fr < lure_until && !alive && !want_shop) diff = lure_dir * 50;
        if (diff > 1) dir = 1; else if (diff < -1) dir = -1;
        int near = abs(diff) <= 1;
        static long door_wait;
        int py = M.vic[0x01];                              /* the player's sprite y */
        if (want_shop && near) {                           /* at the door column: stand still, then push up */
            door_wait++;
            if (hostio_at_door()) { if (door_wait > 10 && door_wait % 25 < 5) d.dpad_up = 1; }   /* a fresh push each time */
            else if (door_wait > 60) {
                int row = M.ram[0x73A2] + 3, drow = M.ram[0xA24F];
                if (row < drow) d.dpad_down = 1;           /* door is lower: drop through */
                else if (door_wait % 50 == 0) d.btn_jump = 1;   /* door is higher: jump */
                if (door_wait > 400) { door_wait = 0; dir = -dir; hold = 40; }
            }
        } else {
            door_wait = 0;
            if (hold > 0) { hold--; if (dir > 0) d.dpad_right = 1; else d.dpad_left = 1; }
            else {
                if (!near || !alive) { if (dir > 0) d.dpad_right = 1; else d.dpad_left = 1; }
                /* a live carrier: face it, shoot; jump if it is higher up */
                if (alive && abs(diff) < 14) {
                    if (diff > 0) d.dpad_right = abs(diff) > 3; else d.dpad_left = abs(diff) > 3;
                    if ((fr / 3) % 4 == 0) { d.dpad_right = diff > 0; d.dpad_left = diff <= 0; }   /* turn to face it */
                    d.btn_shoot = (fr / 4) & 1;
                    if (carrier_y + 10 < py && (fr / 25) % 2 == 0) d.btn_jump = 1;
                    if (carrier_y > py + 20 && (fr / 40) % 2 == 0) d.dpad_down = 1;
                }
                if (cam() == lastcam && !near) stuck++; else stuck = 0;
                if (stuck > 25) { d.btn_jump = 1; if (stuck > 120) d.dpad_down = 1; if (stuck > 240) { dir = -dir; stuck = 0; hold = 60; } }
                if (near && !alive && carrier_gone_at >= 0 && fr - carrier_gone_at < 600) { if (rnd() % 8 == 0) d.btn_jump = 1; d.dpad_left = (fr / 30) & 1; d.dpad_right = !d.dpad_left; }
                if (rnd() % 97 == 0) d.btn_jump = 1;
            }
        }
        if (st->ending) {   /* the ending's keypad: random presses, as a player trying letters would */
            static int eh; if (fr % 8 == 0 && --eh <= 0) { unsigned r = rnd(); memset(&d, 0, sizeof d);
                d.dpad_right = (r & 3) == 1; d.dpad_left = (r & 3) == 2; d.dpad_up = (r >> 2) % 4 == 0; d.dpad_down = (r >> 2) % 4 == 1;
                d.btn_confirm = d.btn_jump = (r >> 5) % 3 == 0; d.btn_shoot = d.btn_confirm; eh = 1 + (r >> 9) % 5; }
        }
        lastcam = cam();
        if (getenv("PT_TRACE") && fr % 100 == 0 && lv >= atoi(getenv("PT_TRACE"))) fprintf(stderr, "f%ld lv%d cam %d pc %d target %d alive %d diff %d stuck %d letters %d/%d shop %d col16 %d door16 %d row %d doorrow %d atdoor %d zp15 %d 74A4 %d pc %04X\n", fr, lv, cam(), pc, target, alive, diff, stuck, letters(), needed(), want_shop, player_col16(), door_col16(), M.ram[0x73A2] + 3, M.ram[0xA24F], hostio_at_door(), M.ram[0x15], M.ram[0x74A4], M.pc);
        if (getenv("PT_LEAK") && fr % 250 == 0) {   /* spawn bookkeeping: creatures counted as out vs objects alive */
            int out = 0, act = 0; for (int i = 0; i < 100; i++) out += M.ram[0x600 + i] & 7;
            for (int i = 0; i < 6; i++) act += M.ram[0x37E + i] != 0;
            fprintf(stderr, "leak f%ld lv%d out %d alive %d letters %d lives %d\n", fr, lv, out, act, letters(), M.ram[0x2AF]);
        }
        input_update(&d);
        if (!getenv("PT_NOFIX")) hostio_frame_fixes();
        if (machine_run_frame() < 0) { st->traps++; break; }
        if (getenv("PT_OBJ") && fr % 300 == 0 && fr < 3000) {
            fprintf(stderr, "f%ld lv%d active:", fr, lv); for (int i = 0; i < 6; i++) fprintf(stderr, " %02x", M.ram[0x37E + i]);
            fprintf(stderr, " x:"); for (int i = 0; i < 6; i++) fprintf(stderr, " %02x%02x", M.ram[0x366 + i], M.ram[0x360 + i]);
            fprintf(stderr, " cam %02x%02x D015=%02x spry:", M.ram[0x10], M.ram[0x0F], M.vic[0x15]); for (int i = 0; i < 8; i++) fprintf(stderr, " %d", M.vic[1 + i * 2]);
            fprintf(stderr, "\n");
        }
        if (getenv("PT_WIDE")) {   /* widescreen check: sprites the original shows but widescreen would place off-screen */
            static long bad_frames; int bad = 0;
            for (int s = 2; s < 8; s++) {
                if (!((M.vic[0x15] >> s) & 1)) continue;
                int sx = M.vic[s * 2] | (((M.vic[0x10] >> s) & 1) << 8);
                if (sx < 24 || sx >= 344) continue;
                if (sx == vic_spr_xreg[s] && (vic_spr_xfull[s] < -40 || vic_spr_xfull[s] > 560)) bad++;
            }
            if (bad) { bad_frames++; if (bad_frames % 500 == 1) fprintf(stderr, "wide: frame %ld level %d: %d sprite(s) on the original screen placed off-screen (xfull", fr, lv, bad);
                if (bad_frames % 500 == 1) { for (int s = 2; s < 8; s++) fprintf(stderr, " %d:%d/%d", s, M.vic[s*2] | (((M.vic[0x10] >> s) & 1) << 8), vic_spr_xfull[s]); fprintf(stderr, ") total %ld\n", bad_frames); } }
        }
        if (on_level == 1500 && !alive_seen) st->no_creatures++;
    }
    st->frames = (int)fr;
    return st->ending && st->back_to_level1;
}

static void trap(const char *w, u16 pc) { (void)w; (void)pc; }

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: playtest flimbo_tape.bin RUNS [first_seed] [max_frames_per_level]\n"); return 1; }
    if (tape_assets_load(argv[1], &TA)) { fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }
    int runs = atoi(argv[2]); unsigned seed0 = argc > 3 ? (unsigned)atoi(argv[3]) : 1; long maxl = argc > 4 ? atol(argv[4]) : 20000;
    hostio_install(); H.end_of_line = vic_end_of_line; H.trap = trap;
    if (getenv("PT_WIDE")) widescreen_set(WS_FULL);
    int ok = 0; long tot_frames = 0; int tot_help_l = 0, tot_help_s = 0, tot_scrolls = 0, tot_traps = 0, tot_nocre = 0, tot_gone = 0;
    for (int r = 0; r < runs; r++) {
        RunStats st; int e = run(seed0 + (unsigned)r, maxl, &st);
        ok += e; tot_frames += st.frames; tot_help_l += st.helped_letters; tot_help_s += st.helped_shop; tot_scrolls += st.real_scrolls; tot_traps += st.traps; tot_nocre += st.no_creatures;
        tot_gone += st.gone_after_letter;
        printf("run %3u: %s levels %d, scrolls collected %d, letters given %d, shop entered for it %d, traps %d, levels without creatures %d, creatures gone after a scroll %d, %.1f min of play\n",
               seed0 + r, e ? "COMPLETE" : "STOPPED ", st.levels_done, st.real_scrolls, st.helped_letters, st.helped_shop, st.traps, st.no_creatures, st.gone_after_letter, st.frames / 50.12 / 60);
        fflush(stdout);
    }
    printf("== %d of %d runs played through all 7 levels and the ending and returned to level 1; scrolls collected by play %d; letters given %d; shop entered for it %d; traps %d; levels without creatures %d; creatures gone after a scroll %d; %.1f hours of play\n",
           ok, runs, tot_scrolls, tot_help_l, tot_help_s, tot_traps, tot_nocre, tot_gone, tot_frames / 50.12 / 3600);
    return ok == runs ? 0 : 1;
}
