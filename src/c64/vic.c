/* Line-based VIC-II renderer. Accurate enough for a game that only uses raster IRQ splits,
 * multiplexed sprites and hardware scrolling. Not cycle exact (no mid-line changes). */
#include "vic.h"
#include "machine.h"
#include <string.h>

uint8_t vic_fb[VIC_FB_H][VIC_FB_W];
uint8_t vic_wfb[VIC_FB_H][VIC_WFB_W];
int vic_wide;
int (*vic_ext_cell)(int row, int col, uint8_t *code, uint8_t *colour);
int (*vic_ext_row_ok)(int row);
int vic_ext_cols = 40;
void (*vic_wide_line_fix)(int raster, uint8_t *line, int width);
int vic_spr_xfull[8]; int vic_spr_xreg[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; int vic_spr_inner[8];
const uint32_t vic_palette[16] = {
    0x000000, 0xFFFFFF, 0x883932, 0x67B6BD, 0x8B3F96, 0x55A049, 0x40318D, 0xBFCE72,
    0x8B5429, 0x574200, 0xB86962, 0x505050, 0x787878, 0x94E089, 0x7869C4, 0x9F9F9F };

static int vcbase, rc, display_on, den_latched;
static struct { int active, row, ff; } spr[8];
static u8 vstart[64], bstart;   /* the display registers and bank as the current line began (see vic_wlog) */

void vic_reset(void) { memcpy(vstart, M.vic, 64); bstart = (u8)(3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)); vic_wlog_n = 0;
    vcbase = rc = display_on = den_latched = 0; memset(spr, 0, sizeof spr); memset(vic_fb, 0, sizeof vic_fb); memset(vic_wfb, 0, sizeof vic_wfb); }

static u16 vic_bank(void) { return (u16)((3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)) * 0x4000); }
static u8 vram(u16 bank, u16 off) { return M.ram[(u16)(bank + (off & 0x3FFF))]; }

void vic_end_of_line(int raster) {
    const u8 *v = M.vic;
    u8 d011 = v[0x11], d016 = v[0x16], d018 = v[0x18];
    u16 bank = vic_bank();
    u16 scr = ((d018 >> 4) & 15) * 0x400, chr = ((d018 >> 1) & 7) * 0x800, bmp = ((d018 >> 3) & 1) * 0x2000;
    int ecm = d011 & 0x40, bmm = d011 & 0x20, mcm = d016 & 0x10;
    int ys = d011 & 7, xs = d016 & 7;

    if (raster == 0) vcbase = 0;
    if (raster == 0x30) den_latched = (d011 & 0x10) != 0;
    int badline = den_latched && raster >= 0x30 && raster <= 0xF7 && (raster & 7) == ys;
    if (badline) { display_on = 1; rc = 0; }

    enum { E = VIC_WIDE_EXT, OPEN = VIC_WIDE_OPEN, LW = VIC_WFB_W, X0 = VIC_FB_X0 + VIC_WIDE_EXT };
    u8 line[LW]; u8 fg[LW]; u8 hide[LW];   /* hide: extension cells with nothing in them (sprites not shown) */
    memset(fg, 0, sizeof fg); memset(hide, 0, sizeof hide);
    /* the cells are drawn with the registers as they were when each was fetched (cell cx at VIC cycle 16 + cx;
     * a CPU write in cycle w is seen from cycle w + 1): start from the line's starting state, apply the writes */
    u8 gv_[64]; const u8 *gv = v; int wi = 0;
    if (vic_wlog_n) {
        memcpy(gv_, vstart, 64); gv = gv_; bank = (u16)(bstart * 0x4000);
        d018 = gv[0x18]; d016 = gv[0x16];
    }
#define VIC_APPLY_UNTIL(fetch_cycle) \
    while (wi < vic_wlog_n && vic_wlog[wi].cycle < (fetch_cycle)) { \
        const VicWrite *w_ = &vic_wlog[wi++]; \
        if (w_->reg == 0x40) bank = (u16)(w_->val * 0x4000); else gv_[w_->reg] = w_->val; \
        scr = ((gv[0x18] >> 4) & 15) * 0x400; chr = ((gv[0x18] >> 1) & 7) * 0x800; bmp = ((gv[0x18] >> 3) & 1) * 0x2000; \
        ecm = gv[0x11] & 0x40; bmm = gv[0x11] & 0x20; mcm = gv[0x16] & 0x10; xs = gv[0x16] & 7; bg0 = gv[0x21] & 15; \
    }
    u8 bg0 = gv[0x21] & 15;
    if (vic_wlog_n) {
        scr = ((d018 >> 4) & 15) * 0x400; chr = ((d018 >> 1) & 7) * 0x800; bmp = ((d018 >> 3) & 1) * 0x2000;
        ecm = gv[0x11] & 0x40; bmm = gv[0x11] & 0x20; mcm = d016 & 0x10; xs = d016 & 7;
        VIC_APPLY_UNTIL(16);
    }
    memset(line, bg0, sizeof line);
    int ext = vic_wide && vic_ext_cell && display_on && !bmm && (!vic_ext_row_ok || vic_ext_row_ok(vcbase / 40));

    /* --- graphics --- */
    for (int cx = ext ? -(OPEN / 8) - 1 : 0; cx < (ext ? 40 + OPEN / 8 + 1 : 40); cx++) {
        int vc = vcbase + cx;
        u8 code, col, bits;
        if (wi < vic_wlog_n && cx >= 0) VIC_APPLY_UNTIL(16 + cx);
        if (cx < 0 || cx >= (ext ? vic_ext_cols : 40)) {
            if (!vic_ext_cell(vcbase / 40, cx, &code, &col)) {   /* nothing there (past the level's end): border */
                for (int p = 0; p < 8; p++) { int x = X0 + cx * 8 + xs + p; if (x >= 0 && x < LW) { line[x] = v[0x20] & 15; hide[x] = 1; } }
                continue;
            }
            col &= 15;
            bits = vram(bank, chr + (ecm ? (code & 0x3F) : code) * 8 + rc);
        } else if (display_on) {
            code = vram(bank, scr + (vc & 0x3FF));
            col = M.colram[vc & 0x3FF] & 15;
            if (bmm) bits = vram(bank, bmp + ((vc & 0x3FF) * 8) + rc);
            else bits = vram(bank, chr + (ecm ? (code & 0x3F) : code) * 8 + rc);
        } else {
            code = 0; col = 0; bits = vram(bank, ecm ? 0x39FF : 0x3FFF);
        }
        int x0 = X0 + cx * 8 + xs;
        for (int p = 0; p < 8; p++) {
            int x = x0 + p; if (x < 0) continue; if (x >= LW) break;
            u8 c; int isfg;
            int multi = (bmm && mcm) || (!bmm && mcm && (col & 8));
            if (!display_on) { isfg = (bits >> (7 - p)) & 1; c = isfg ? 0 : bg0; }
            else if (multi) {
                int bb = (bits >> (6 - (p & 6))) & 3;
                isfg = bb >= 2;
                if (bmm) c = bb == 0 ? bg0 : bb == 1 ? code >> 4 : bb == 2 ? code & 15 : col;
                else c = bb == 0 ? bg0 : bb == 1 ? (gv[0x22] & 15) : bb == 2 ? (gv[0x23] & 15) : (col & 7);
            } else if (bmm) {
                isfg = (bits >> (7 - p)) & 1; c = isfg ? code >> 4 : code & 15;
            } else {
                isfg = (bits >> (7 - p)) & 1;
                c = isfg ? col : (ecm ? (gv[0x21 + (code >> 6)] & 15) : bg0);
            }
            if (ecm && (bmm || mcm)) c = 0;   /* invalid modes show black */
            line[x] = c; fg[x] = (u8)isfg;
        }
    }
    if (wi < vic_wlog_n) VIC_APPLY_UNTIL(256);   /* sprites and borders: the line's final state, as before */
#undef VIC_APPLY_UNTIL
    /* --- sprites (displayed on lines after their Y match) --- */
    for (int s = 7; s >= 0; s--) {
        if (!spr[s].active) continue;
        u16 ptr = vram(bank, scr + 0x3F8 + s) * 64;
        int sx = v[s * 2] | (((v[0x10] >> s) & 1) << 8);
        int xexp = (v[0x1D] >> s) & 1, mc = (v[0x1C] >> s) & 1, behind = (v[0x1B] >> s) & 1;
        u8 col = v[0x27 + s] & 15;
        u32 data = (vram(bank, ptr + spr[s].row * 3) << 16) | (vram(bank, ptr + spr[s].row * 3 + 1) << 8) | vram(bank, ptr + spr[s].row * 3 + 2);
        int clip_l = 0, clip_r = LW;
        if (vic_wide) {
            /* the game computes x as a 9-bit two's complement value: 368..511 are left of the screen */
            if (sx == vic_spr_xreg[s]) {
                sx = vic_spr_xfull[s];
                /* an object the game has switched off can still hold a picture; the original leaves it where its
                 * border hides it, so the extension doesn't show it either */
                if (vic_spr_inner[s]) { clip_l = X0 + ((d016 & 8) ? 0 : 7); clip_r = X0 + ((d016 & 8) ? 320 : 311); }
            }
            else if (sx >= 368) sx -= 512;
            /* an object reaching past either end of the level (into side columns with nothing in them) is not
             * drawn at all: the original never shows it, and cut off at the level's edge it looks like debris */
            int cut = 0;
            for (int x = X0 + sx - 24; x < X0 + sx - 24 + 24 * (1 + xexp) && !cut; x++) if (x >= 0 && x < LW && hide[x]) cut = 1;
            if (cut) continue;
        } else if (sx >= 0x1F8) sx -= 0x1F8;   /* x 504..511 = 0..7 */
        for (int bx = 0; bx < 24; bx++) {
            int c = -1;
            if (mc) { int bb = (data >> (22 - (bx & ~1))) & 3; if (bb) c = bb == 1 ? (v[0x25] & 15) : bb == 2 ? col : (v[0x26] & 15); }
            else if ((data >> (23 - bx)) & 1) c = col;
            if (c < 0) continue;
            for (int e = 0; e <= xexp; e++) {
                int x = X0 + sx - 24 + bx * (1 + xexp) + e;
                if (x < clip_l || x >= clip_r || x < 0 || x >= LW || hide[x]) continue;
                if (behind && fg[x]) continue;
                line[x] = (u8)c;
            }
        }
    }
    /* --- borders --- */
    u8 bc = v[0x20] & 15;
    int top = (d011 & 8) ? 51 : 55, bot = (d011 & 8) ? 251 : 247;
    if (!den_latched || raster < top || raster >= bot) memset(line, bc, sizeof line);
    else {
        int l = (d016 & 8) ? 0 : 7, r = (d016 & 8) ? 320 : 311;
        if (ext) { l = -OPEN; r = 320 + OPEN; }   /* widescreen playfield: runs to the picture's edges */
        for (int x = 0; x < X0 + l; x++) line[x] = bc;
        for (int x = X0 + r; x < LW; x++) line[x] = bc;
    }
    int fy = raster - VIC_FB_FIRST_LINE;
    if (fy >= 0 && fy < VIC_FB_H) {
        if (!ext) {   /* the original picture is exactly the 4:3 window of the line */
            memcpy(vic_fb[fy], line + E, VIC_FB_W);
        } else {      /* 4:3 picture keeps its original borders */
            int l = (d016 & 8) ? 0 : 7, r = (d016 & 8) ? 320 : 311;
            memcpy(vic_fb[fy], line + E, VIC_FB_W);
            for (int x = 0; x < VIC_FB_X0 + l; x++) vic_fb[fy][x] = bc;
            for (int x = VIC_FB_X0 + r; x < VIC_FB_W; x++) vic_fb[fy][x] = bc;
        }
        if (vic_wide) { if (vic_wide_line_fix) vic_wide_line_fix(raster, line, LW); memcpy(vic_wfb[fy], line, LW); }
    }

    /* --- end-of-line state --- */
    if (display_on) {
        if (rc == 7) { vcbase += 40; display_on = 0; }
        rc = (rc + 1) & 7;
    }
    for (int s = 0; s < 8; s++) {
        int yexp = (v[0x17] >> s) & 1;
        if (spr[s].active) {
            if (yexp) { spr[s].ff ^= 1; if (spr[s].ff) continue; }
            if (++spr[s].row >= 21) spr[s].active = 0;
        }
        if (!spr[s].active && ((v[0x15] >> s) & 1) && v[s * 2 + 1] == (raster & 0xFF)) {
            spr[s].active = 1; spr[s].row = 0; spr[s].ff = 0;
        }
    }
    memcpy(vstart, M.vic, 64); bstart = (u8)(vic_bank() / 0x4000); vic_wlog_n = 0;   /* the next line starts here */
}
