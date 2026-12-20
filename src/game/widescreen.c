/* Widescreen, "scenery" part: the game's playfield is a window onto a level map, so the columns either side
 * of the window can be drawn from the same map, the way the game's own renderer ($1000-$1180) draws them:
 *
 *   level map      400 characters per row, row r at $A250 + 400*r (map rows = screen text rows 0..17)
 *   rows 6..15     foreground char if nonzero, else the parallax background: $9990 + 220*(r-6) + scroll/2 + x
 *   colour         per-character table at $9200
 *
 * Which map column the picture on screen shows is found by matching the displayed screen against the map
 * near the game's scroll variable (zp $11/$12): the game double-buffers, so the variable can be a step ahead
 * of what is being displayed. If nothing matches (title, shop, ending, between levels) the sides stay border.
 */
#include "widescreen.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include <string.h>

enum { MAP = 0xA250, MAPW = 400, BG = 0x9990, BGW = 220, COLTAB = 0x9200, ROWS = 18 };

static int mode;
static uint64_t cache_frame = ~0ull; static u16 cache_scr; static int cache_scroll = -1;

static int cell_at(int r, int mc, int scroll, int x) {
    if (r < 0 || r >= ROWS || mc < 0 || mc >= MAPW) return -1;
    u8 c = M.ram[(u16)(MAP + MAPW * r + mc)];
    if (r >= 6 && r <= 15 && !c) {
        int bc = (scroll >> 1) + x;
        if (bc < 0 || bc >= BGW) return -1;
        c = M.ram[(u16)(BG + BGW * (r - 6) + bc)];
    }
    return c;
}

/* map column shown in screen column 0, or -1 if the screen is not showing the level */
static int displayed_scroll(void) {
    u16 bank = (u16)((3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)) * 0x4000);
    u16 scr = (u16)(bank + ((M.vic[0x18] >> 4) & 15) * 0x400);
    if (M.frame == cache_frame && scr == cache_scr) return cache_scroll;
    cache_frame = M.frame; cache_scr = scr; cache_scroll = -1;
    if (bank != 0xC000) return -1;
    int s0 = M.ram[0x11] | (M.ram[0x12] << 8), best = -1, best_hits = 0;
    for (int s = s0 - 3; s <= s0 + 3; s++) {
        if (s < 0 || s + 39 > MAPW) continue;
        int hits = 0;
        for (int r = 0; r < ROWS; r++) for (int x = 0; x < 39; x++)
            if (cell_at(r, s + x, s, x) == M.ram[(u16)(scr + r * 40 + x)]) hits++;
        if (hits > best_hits) { best_hits = hits; best = s; }
    }
    if (best_hits >= ROWS * 39 * 9 / 10) cache_scroll = best;   /* objects drawn as characters may differ */
    return cache_scroll;
}

static uint64_t level_frame = ~0ull;   /* frame in which the playfield was found on screen */
int widescreen_level_on_screen(void) {
    int s0 = M.ram[0x11] | (M.ram[0x12] << 8);
    for (u16 scr = 0xC000; scr <= 0xC400; scr += 0x400)
        for (int s = s0 - 3; s <= s0 + 3; s++) {
            if (s < 0 || s + 39 > MAPW) continue;
            int hits = 0;
            for (int r = 0; r < ROWS; r += 3) for (int x = 0; x < 39; x += 2)
                if (cell_at(r, s + x, s, x) == M.ram[(u16)(scr + r * 40 + x)]) hits++;
            if (hits >= 6 * 20 * 9 / 10) return 1;
        }
    return 0;
}
static int row_ok(int row) {
    if (row >= ROWS || displayed_scroll() < 0) return 0;
    level_frame = M.frame;
    return 1;
}

/* The status panel under the playfield (bank 0, screen $0400): its two end pieces move outwards and the pipes
 * that join them to the score and money boxes get longer, so the panel spans the wide picture too.
 * Positions are 4:3 picture x; the pipe is uniform along its length, so it is extended by repeating one column. */
enum { PANEL_FIRST_LINE = 150, PIPE_L = 88, PIPE_R = 294, PANEL_SHIFT = 56 };
static void panel_line(int raster, uint8_t *line, int width) {
    if (raster < PANEL_FIRST_LINE || level_frame != M.frame) return;
    if ((3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)) != 0 || ((M.vic[0x18] >> 4) & 15) != 1) return;
    int o = VIC_WIDE_EXT, d = PANEL_SHIFT;           /* the 4:3 picture starts at line[o] */
    uint8_t bc = M.vic[0x20] & 15;
    /* left part [0, PIPE_L) moves left by d; right part (PIPE_R, 384) moves right by d */
    memmove(line + o - d, line + o, PIPE_L);
    for (int x = o + PIPE_L - d; x < o + PIPE_L; x++) line[x] = line[o + PIPE_L];
    memmove(line + o + PIPE_R + 1 + d, line + o + PIPE_R + 1, (size_t)(VIC_FB_W - PIPE_R - 1));
    for (int x = o + PIPE_R + 1; x <= o + PIPE_R + d; x++) line[x] = line[o + PIPE_R];
    for (int x = 0; x < o - d + 32; x++) line[x] = bc;                 /* outer border stays border */
    for (int x = o + VIC_FB_W + d - 32; x < width; x++) line[x] = bc;
}

static int ext_cell(int row, int col, uint8_t *code, uint8_t *colour) {
    int s = displayed_scroll();
    if (s < 0) return 0;
    int c = cell_at(row, s + col, s, col);
    if (c < 0) return 0;
    *code = (uint8_t)c;
    *colour = M.ram[(u16)(COLTAB + c)];
    return 1;
}

/* ---- full mode: objects keep a 16-bit screen x ($0366:$0360, half pixels, offset $48). The game's sprite
 * multiplexer ($17A5-$17B9) parks every object whose high byte is not 0 behind the right border, which is
 * where the wider view would show it. Full mode watches the multiplexer's sprite-x write ($17B4) and passes
 * the object's real position to the renderer. The game itself runs exactly as the original: nothing in the
 * machine is changed, only what the extra columns show. */
enum { MUX_STA = 0x17B4 };
void widescreen_observe_write(u16 a, u8 v) {
    if (mode != WS_FULL || M.opc != MUX_STA || a < 0xD004 || a > 0xD00F) return;
    int s = (a - 0xD000) >> 1;
    u8 hi = M.ram[(u16)(0x0366 + M.x)], lo = M.ram[(u16)(0x0360 + M.x)];
    /* the game writes ((x - $48) << 1) (SBC #$47 with carry clear); the 9th bit is the carry out of that
     * shift, rotated into $D010 by the next instruction */
    int full;
    if (hi == 0) full = ((int)lo - 0x48) * 2;
    else if (hi == 1) full = (256 + (int)lo - 0x48) * 2;
    else full = 4096;                      /* far away either side: not shown */
    /* the game moves objects by changing the low byte only, so for a few frames after crossing the $0100
     * boundary the high byte is stale (the original hides the sprite then). Objects exist at most ~13
     * columns past the screen edge, so a far-right value means "high byte 0". */
    if (hi == 1 && full > 640) full -= 512;
    vic_spr_xreg[s] = v | (M.fc << 8);
    vic_spr_xfull[s] = full;
    vic_spr_inner[s] = M.ram[(u16)(0x037E + M.x)] == 0;   /* object switched off ($037E,X = 0): keep it to the original's view */
}
static void full_on(int on) {
    if (on && !machine_write_observer) machine_write_observer = widescreen_observe_write;
    if (!on) for (int i = 0; i < 8; i++) vic_spr_xreg[i] = -1;
}
void widescreen_frame(void) { }

void widescreen_set(int m) {
    mode = m;
    vic_wide = m != WS_OFF;
    vic_ext_cell = m != WS_OFF ? ext_cell : 0;
    vic_ext_row_ok = m != WS_OFF ? row_ok : 0;
    vic_ext_cols = m != WS_OFF ? 39 : 40;
    vic_wide_line_fix = m != WS_OFF ? panel_line : 0;   /* the game copies 39 columns; column 39 is only ever behind the border */
    cache_frame = ~0ull;
    full_on(m == WS_FULL);
}
int widescreen_mode(void) { return mode; }
