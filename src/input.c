#include "input.h"

InputConfig input_cfg = { 8000, 1, 0, 1 };
static InputDevice cur, prev;

void input_default_config(InputConfig *c) { c->stick_deadzone = 8000; c->stick_up_down_menu = 1; c->up_jumps_in_play = 0; c->down_in_play = 1; }
void input_update(const InputDevice *d) { prev = cur; cur = *d; }

static int st_left(void)  { return cur.stick_x < -input_cfg.stick_deadzone; }
static int st_right(void) { return cur.stick_x >  input_cfg.stick_deadzone; }
static int st_up(void)    { return cur.stick_y < -input_cfg.stick_deadzone; }
static int st_down(void)  { return cur.stick_y >  input_cfg.stick_deadzone; }

static uint8_t pack(int up, int down, int left, int right, int fire) {
    uint8_t v = 0xFF;                       /* active low */
    if (left && right) left = right = 0;    /* never send both: original stick couldn't */
    if (up && down) up = down = 0;
    if (up)    v &= ~0x01;
    if (down)  v &= ~0x02;
    if (left)  v &= ~0x04;
    if (right) v &= ~0x08;
    if (fire)  v &= ~0x10;
    return v;
}

int input_at_door;
uint8_t input_joy_gameplay(void) {
    int left = cur.dpad_left || st_left(), right = cur.dpad_right || st_right();
    /* In a doorway, a deliberate push up (D-pad up alone, or the stick clearly up rather than sideways) enters it:
     * the game enters only on "up and nothing else", so left/right are dropped then. A stick resting a little
     * up while walking must not count, or Flimbo jumps by himself in doorways. Jumping is the jump button. */
    if (input_at_door && !input_cfg.up_jumps_in_play) {
        int sx = cur.stick_x < 0 ? -cur.stick_x : cur.stick_x;
        int pad_up = cur.dpad_up && !cur.dpad_left && !cur.dpad_right;
        int stick_up = cur.stick_y < -16000 && sx * 2 < -cur.stick_y;
        if ((pad_up || stick_up) && !cur.btn_jump) return pack(1, 0, 0, 0, cur.btn_shoot);
    }
    int up = cur.btn_jump || (input_cfg.up_jumps_in_play && (cur.dpad_up || st_up()));
    int down = input_cfg.down_in_play && (cur.dpad_down || st_down());
    return pack(up, down, left, right, cur.btn_shoot);
}

/* the jump button is pressed without any "up" (D-pad or stick): a jump, never a door */
int input_jump_without_up(void) { return cur.btn_jump && !cur.dpad_up && !st_up(); }

uint8_t input_joy_menu(void) {
    int sy = input_cfg.stick_up_down_menu;
    return pack(cur.dpad_up || cur.menu_up_extra || (sy && st_up()), cur.dpad_down || (sy && st_down()),
                cur.dpad_left || st_left(), cur.dpad_right || st_right(),
                cur.btn_confirm || cur.btn_shoot);
}

int input_confirm_held(void) { return cur.btn_confirm || cur.btn_shoot; }
int input_pause_pressed(void) { return cur.btn_start && !prev.btn_start; }
int input_option_pressed(int n) {
    int now = cur.key_f[n] || (n == 0 && cur.btn_back), was = prev.key_f[n] || (n == 0 && prev.btn_back);
    return now && !was;
}
int input_pause_held(void) { return cur.btn_start; }
int input_option_held(int n) { return cur.key_f[n] || (n == 0 && cur.btn_back); }
int input_quit_held(void) { return cur.key_q || cur.btn_back; }
