#include <stdio.h>
#include "../src/input.h"
static int fails;
#define EXPECT(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)
static void set(InputDevice d) { input_update(&d); }
int main(void) {
    InputDevice d;
    d = (InputDevice){0}; d.dpad_up = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) != 0, "D-pad up does NOT jump in gameplay");
    EXPECT((input_joy_menu() & 0x01) == 0,     "D-pad up IS up in shop/menu");
    d = (InputDevice){0}; d.btn_jump = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) == 0, "jump button -> joystick up in gameplay");
    EXPECT((input_joy_menu() & 0x01) != 0,     "jump button alone does not move shop cursor up");
    d = (InputDevice){0}; d.stick_y = -30000; set(d);
    EXPECT((input_joy_gameplay() & 0x01) != 0, "stick up does NOT jump");
    EXPECT((input_joy_menu() & 0x01) == 0,     "stick up navigates menu");
    d = (InputDevice){0}; d.stick_x = 5000; set(d);
    EXPECT((input_joy_gameplay() & 0x08) != 0, "stick inside dead-zone ignored");
    d.stick_x = 20000; set(d);
    EXPECT((input_joy_gameplay() & 0x08) == 0, "stick right -> right");
    d = (InputDevice){0}; d.dpad_left = 1; d.stick_x = 30000; set(d);
    EXPECT((input_joy_gameplay() & 0x0C) == 0x0C, "left+right together cancel (impossible on real stick)");
    d = (InputDevice){0}; d.btn_shoot = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x10) == 0, "shoot -> fire");
    d = (InputDevice){0}; d.menu_up_extra = 1; set(d);
    EXPECT((input_joy_menu() & 0x01) == 0 && (input_joy_gameplay() & 0x01) != 0, "W: menu up, not gameplay up by itself");
    d = (InputDevice){0}; d.btn_start = 1; set(d);
    EXPECT(input_pause_pressed(), "start: pause edge"); set(d);
    EXPECT(!input_pause_pressed(), "start held: no repeat");
    input_cfg.up_jumps_in_play = 1; d = (InputDevice){0}; d.dpad_up = 1; set(d);
    EXPECT((input_joy_gameplay() & 0x01) == 0, "legacy option: up jumps when enabled");
    /* doorways: deliberate up enters (up alone); a stick slightly up while walking does nothing */
    input_default_config(&input_cfg);
    input_at_door = 1;
    d = (InputDevice){0}; d.stick_x = 30000; d.stick_y = -10000; set(d); EXPECT(input_joy_gameplay() == (0xFF & ~0x08), "doorway: stick a little up while walking right does not enter or jump");
    d = (InputDevice){0}; d.dpad_up = 1; d.dpad_right = 1; set(d); EXPECT((input_joy_gameplay() & 0x01) == 0x01, "doorway: D-pad up+right does not jump");
    d = (InputDevice){0}; d.dpad_up = 1; set(d); EXPECT(input_joy_gameplay() == (0xFF & ~0x01), "doorway: D-pad up alone enters");
    d = (InputDevice){0}; d.stick_y = -30000; d.stick_x = 3000; set(d); EXPECT(input_joy_gameplay() == (0xFF & ~0x01), "doorway: stick firmly up enters");
    input_at_door = 0;
    printf("%d failures\n", fails); return fails != 0;
}
