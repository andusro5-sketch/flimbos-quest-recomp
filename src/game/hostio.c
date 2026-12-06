/* Routes the game's joystick / keyboard reads to the right input context, by the address of
 * the instruction doing the read (see NOTES.md "Controls"). Ported routines call the
 * input_* functions directly instead. */
#include "../c64/machine.h"
#include "../input.h"
#include "hostio.h"

/* Read sites per build (tape build = original release; disk build = the cracks' freeze). */
typedef struct { u16 play[2], menu[2], confirm[3]; } Sites;
static const Sites sites[2] = {
    /* disk */ { {0x2443, 0x244E}, {0x201A, 0x7F32}, {0x8184, 0xACEF, 0} },
    /* tape */ { {0x24A9, 0x24B4}, {0x2065, 0x7F49}, {0x819B, 0xACBB, 0} },
};
static int build = BUILD_DISK;
void hostio_set_build(int b) { build = b; }

/* Is Flimbo standing in a doorway (shop, treasure room, ...)? Same test as the game's own ($2616-$2673, tape
 * build): the game enters a door when the stick is pushed up alone at one of these positions. */
int hostio_at_door(void) {
    if (build != BUILD_TAPE) return 0;
    const u8 *r = M.ram;
    int row = (u8)(r[0x73A2] + 3);
    /* $290A: column from the camera (half) and Flimbo's x; the SBC borrows from the ROR of the camera */
    int cam = r[0x0F] | (r[0x10] << 8), c = cam & 1;
    int y1 = (u8)((u8)((u8)(r[0x16] - 0x59 - (1 - c)) >> 3) + (u8)(cam >> 1));
    int y2 = (u8)(r[0x16] - 0x11) >> 3;                                       /* $2925 */
    if (r[0x74A4]) {
        if (y2 == r[0x9080] && row == r[0x9081]) return 1;
        return y2 == r[0x9084] && row == r[0x9085];
    }
    if (row == r[0xA24F] && y1 == r[0xA23F]) return 1;                        /* the shop */
    if (y1 == r[0x9082] && row == r[0x9083]) return 1;
    return y1 == r[0x9084] && row == r[0x9085];
}

static u8 read_joy2(u16 pc) {
    const Sites *s = &sites[build];
    if (pc == s->play[0] || pc == s->play[1]) { input_at_door = hostio_at_door(); return input_joy_gameplay(); }
    for (int i = 0; i < 3; i++) if (s->confirm[i] && pc == s->confirm[i]) return input_confirm_held() ? 0xEF : 0xFF;
    return input_joy_menu();        /* shop grid, menus, anything else */
}

/* C64 keyboard matrix subset: column 0 = F7/F1/F3/F5 (rows 3..6); column 7 = RUN/STOP (row 7), Q (row 6). */
static u8 read_keys(u8 col, u16 pc) {
    (void)pc;
    u8 rows = 0xFF;
    if (!(col & 0x01)) {
        if (input_option_held(3)) rows &= ~0x08;   /* F7 */
        if (input_option_held(0)) rows &= ~0x10;   /* F1 */
        if (input_option_held(1)) rows &= ~0x20;   /* F3 */
        if (input_option_held(2)) rows &= ~0x40;   /* F5 */
    }
    if (!(col & 0x80) && input_pause_held()) rows &= ~0x80;   /* RUN/STOP */
    if (!(col & 0x80) && input_quit_held()) rows &= ~0x40;    /* Q (quit, read while paused) */
    return rows;
}

void hostio_install(void) { H.read_joy2 = read_joy2; H.read_keys = read_keys; }
