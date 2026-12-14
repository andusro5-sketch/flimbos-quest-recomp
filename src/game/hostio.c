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

/* The game has one input for jumping and for going through a door: the stick pushed up on its own, which in a
 * doorway means the door. The port has a jump button and a separate up, so the jump button should always jump.
 * For a frame in which it is held without up, at a doorway, the doors' rows are hidden (set to an impossible
 * $FF), the game's door test ($2616-$2673) fails, and it carries on into its jump as anywhere else; after the
 * frame they are put back. Nothing else reads these rows except after a door has been entered ($1D11). */
static const u16 door_rows[4] = { 0xA24F, 0x9081, 0x9083, 0x9085 };
static int door_saved[4], door_hidden;

void hostio_door_guard_begin(void) {
    if (build != BUILD_TAPE || !input_jump_without_up() || !hostio_at_door()) return;
    for (int i = 0; i < 4; i++) { door_saved[i] = M.ram[door_rows[i]]; M.ram[door_rows[i]] = 0xFF; }
    door_hidden = 1;
}
void hostio_door_guard_end(void) {
    if (!door_hidden) return;
    for (int i = 0; i < 4; i++) M.ram[door_rows[i]] = (u8)door_saved[i];
    door_hidden = 0;
}

int hostio_at_shop_door(void) {
    if (build != BUILD_TAPE || M.ram[0x74A4]) return 0;
    const u8 *r = M.ram;
    int row = (u8)(r[0x73A2] + 3), cam = r[0x0F] | (r[0x10] << 8), c = cam & 1;
    int y1 = (u8)((u8)((u8)(r[0x16] - 0x59 - (1 - c)) >> 3) + (u8)(cam >> 1));
    return row == r[0xA24F] && y1 == r[0xA23F];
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

/* A stuck state in the original game (tape build addresses).
 * When Flimbo (re)appears, a short state runs ($46D4: $57 = 16, counted down once per object pass). When $57
 * reaches $4CA6 (12), $41B9 sets $4B = $80, plus $40 if bit 2 of entry $6C of the script that $57 selects is set. With
 * $57 = 12 that script pointer comes from one entry past the end of the 12-entry tables at $4DF3/$4E09, so bit $40
 * depends on whatever memory that happens to point at. Each object pass then ORs that bit, as bit 7, into $56
 * ($46A1), and nothing ever clears $56's high bits again, not even a new game. With $56 bit 7 set, the object sort
 * ($4932) stores its own loop counter ($FA-$FF) as object numbers: the sprite multiplexer shows no enemies while
 * they still move and collide, the target picture shows garbage, and per-object tables get overwritten through
 * those bad numbers.
 * Once that state is over ($57 below $4CA6), this clears $4B bit 6 and $56's high bits and puts the sort tables back in
 * order. $4B bit 7, which the game sets every time and rewrites at each appearance, is left alone. */
int hostio_frame_fixes(void) {
    if (build != BUILD_TAPE) return 0;
    u8 *r = M.ram;
    if (!((r[0x4B] & 0x40) || (r[0x56] & 0xF0)) || r[0x57] >= r[0x4CA6]) return 0;
    r[0x4B] &= 0xBF; r[0x56] &= 0x0F;
    int bad = 0;
    for (int i = 0; i < 6; i++) if (r[0x340 + i] > 5 || r[0x4CD2 + i] > 5 || r[0x4CD8 + i] > 5) bad = 1;
    if (bad) for (int i = 0; i < 6; i++) r[0x340 + i] = r[0x4CD2 + i] = r[0x4CD8 + i] = (u8)i;
    return 1;
}

void hostio_install(void) { H.read_joy2 = read_joy2; H.read_keys = read_keys; }
