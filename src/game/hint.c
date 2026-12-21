/* Hint arrow: after a while without finding the scroll carrier, point to it.
 *
 * How the game picks carriers (tape build):
 *   $4BF3 picks, per level, two creature ids at random from the level's table and patches them into
 *   CMP #id1 at $4980 and CMP #id2 at $4984 (so the ids are the bytes $4981 and $4985).
 *   Each placed creature has spawn entries in the table at $BE70 (4 bytes per column: type, flags, id, extra);
 *   a creature usually has two entries, one for each side it can be approached from.
 *   When a creature with one of those ids is brought to life and no carrier exists (zp $55 = 0), it becomes the
 *   carrier: $03DE+object = 1, zp $55 = 1 ($4BAB). The carrier flashes ($4256) and drops the scroll when shot
 *   ($4857). Picking the scroll up clears all of this ($7200).
 *
 * Picking the scroll up sets zp $54 = 1 (the panel's scroll icon) until the wizard reads it ($201C clears it).
 *
 * So: no arrow while Flimbo holds the scroll; if a carrier is alive, point at it; otherwise point at the nearest
 * placed creature with a carrier id. A carrier that walks off the edge is put to sleep and comes back a moment
 * later, so its last place is kept for a while rather than flicking between it and the map.
 */
#include "hint.h"
#include "session.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include "game/widescreen.h"
#include <stdlib.h>

HintOptions hint_opt = { 1, 60 };

enum { HELD = 0x54, HELD_SCROLL = 1, SPAWN = 0xBE70, CARRIER_ACTIVE = 0x55, CARRIER_FLAG = 0x03DE, OBJ_ACTIVE = 0x037E,
       OBJ_XLO = 0x0360, OBJ_XHI = 0x0366, OBJ_Y = 0x036C, ID1 = 0x4981, ID2 = 0x4985 };

int hint_used_this_level;
static long since;             /* frames of play since the last progress (level start, letter found) */
static int last_letters = -1, last_level = -1;
static int seen_col, seen_y; static long seen_age = 1 << 20;   /* last place a live carrier was seen */

void hint_frame(void) {
    if (!S.running || !widescreen_level_on_screen()) return;
    int letters = M.ram[0x276F], level = M.ram[0x998C];
    if (level != last_level) hint_used_this_level = 0;
    if (letters != last_letters || level != last_level) { since = 0; last_letters = letters; last_level = level; seen_age = 1 << 20; }
    else if (M.ram[HELD] == HELD_SCROLL) since = 0;          /* holding the scroll is progress: off to the wizard */
    else since++;
    seen_age++;
    if (hint_opt.enabled && since >= (long)(hint_opt.delay_seconds * SESSION_FPS)) hint_used_this_level = 1;
}

void hint_reset(void) { since = 0; last_letters = last_level = -1; hint_used_this_level = 0; seen_age = 1 << 20; }

/* target: map column (characters) and sprite y (raster), y < 0 if unknown. Returns 0 if there is none. */
static int find_target(int *col, int *y, int *alive) {
    int cam = M.ram[0x0F] | (M.ram[0x10] << 8);
    *alive = 0;
    if (M.ram[CARRIER_ACTIVE]) {
        for (int i = 0; i < 6; i++) if (M.ram[CARRIER_FLAG + i] && M.ram[OBJ_ACTIVE + i]) {
            int ox = (M.ram[OBJ_XHI + i] << 8) | M.ram[OBJ_XLO + i];
            if (ox >= 0x8000) ox -= 0x10000;
            if (M.ram[OBJ_XHI + i] == 1 && ox - 0x48 > 320) ox -= 256;   /* stale high byte (see widescreen.c) */
            *col = cam + (ox - 0x48) / 4; *y = M.ram[OBJ_Y + i]; *alive = 1;
            seen_col = *col; seen_y = *y; seen_age = 0;
            return 1;
        }
    }
    if (seen_age < 4 * SESSION_FPS) { *col = seen_col; *y = seen_y; *alive = 1; return 1; }   /* just went off screen */
    u8 id[2] = { M.ram[ID1], M.ram[ID2] };
    int best = -1, bestd = 1 << 30;
    for (int k = 0; k < 2; k++) {
        int lo = -1, hi = -1;
        for (int c = 0; c < 400; c += 4) {
            const u8 *e = &M.ram[(u16)(SPAWN + c)];
            if (e[0] && e[2] == id[k]) { if (lo < 0) lo = c; hi = c; }
        }
        if (lo < 0) continue;
        int mid = (lo + hi) / 2 + 2, d = abs(mid - (cam + 19));
        if (d < bestd) { bestd = d; best = mid; }
    }
    if (best < 0) return 0;
    *col = best; *y = -1;
    return 1;
}

static void put(uint8_t *fb, int pitch, int w, int h, int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < w && y < h) fb[y * pitch + x] = c; }

/* arrow 9 px long pointing dir (-1 left, +1 right, 0 down), tip at (x, y) */
static void arrow(uint8_t *fb, int pitch, int w, int h, int x, int y, int dir, uint8_t c, uint8_t edge) {
    for (int pass = 0; pass < 2; pass++) {
        uint8_t col = pass ? c : edge; int g = pass ? 0 : 1;
        for (int i = 0; i < 9; i++) {
            int half = i < 5 ? i : 1;               /* head widens for 5 px, then a 3-px shaft */
            for (int j = -half - g; j <= half + g; j++) {
                if (dir == 0) put(fb, pitch, w, h, x + j, y - i, col);
                else put(fb, pitch, w, h, x - dir * i, y + j, col);
            }
        }
    }
}

void hint_draw(uint8_t *fb, int pitch, int w, int h, int x0, int ext_cols) {
    if (!hint_opt.enabled || !S.running || since < (long)(hint_opt.delay_seconds * SESSION_FPS)) return;
    if (M.ram[HELD] == HELD_SCROLL) return;
    if (!widescreen_level_on_screen()) return;
    int col, y, alive;
    if (!find_target(&col, &y, &alive)) return;
    int cam = M.ram[0x0F] | (M.ram[0x10] << 8);
    int dx = (col - cam) * 8;                        /* display x of the target (0 = left edge of the 4:3 view) */
    int left = -ext_cols * 8, right = 304 + ext_cols * 8;
    int fx0 = x0 + VIC_FB_X0;                        /* picture x of display x 0 */
    int fy = y >= 0 ? y - VIC_FB_FIRST_LINE + 10 : 100; /* picture y: the creature's middle, or mid playfield */
    uint8_t c = (since / 8) & 1 ? 7 : 1;             /* blink yellow / white */
    int bob = (int)(since / 6 % 4); if (bob == 3) bob = 1;
    if (alive && dx >= left && dx <= right) {        /* on screen: arrow above it */
        int sx = fx0 + (dx < left + 8 ? left + 8 : dx) + 8;
        arrow(fb, pitch, w, h, sx, fy - 16 - bob, 0, c, 0);
    } else if (!alive && dx >= left && dx <= right) {
        return;
    } else if (dx < left + 8) {
        arrow(fb, pitch, w, h, fx0 + left + 2 + bob, fy, -1, c, 0);
    } else if (dx > right - 8) {
        arrow(fb, pitch, w, h, fx0 + right + 14 - bob, fy, +1, c, 0);
    }
    /* a carrier's place that is on screen with nobody there (its creature was shot, or has not come to
     * life) gets no arrow: pointing at an empty spot only confuses */
}
