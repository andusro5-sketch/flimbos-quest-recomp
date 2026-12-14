/* input.h - modern controls -> the virtual C64 joystick bits the game logic expects.
 *
 * The original reads the joystick in several places, each with its own meaning.
 * The port calls a context-specific function at each site, so jump and "menu up" are separate:
 *
 *   gameplay ($2443/$244E -> $1C): jump button = UP, D-pad/stick up does NOT jump
 *   menu/shop ($201A, $7F32):      D-pad/stick give all four directions
 *   confirm ($8183, $ACEF):        confirm button (A) or shoot button -> FIRE
 *   pause ($1C6B, was RUN/STOP):   Start / Esc
 *   options ($7AED, was F1-F7):    Back/Select cycles; F1/F3/F5/F7 on keyboard
 *
 * All returned joystick values are C64-style active-low: bit0 up, bit1 down, bit2 left,
 * bit3 right, bit4 fire; 0 = pressed. Upper bits are 1.
 */
#ifndef FLIMBO_INPUT_H
#define FLIMBO_INPUT_H
#include <stdint.h>

/* Abstract device state, filled by the platform layer (SDL) every frame. */
typedef struct {
    /* digital */
    int dpad_up, dpad_down, dpad_left, dpad_right;
    int btn_jump;      /* default: A / Cross   ; keyboard W, Up arrow */
    int btn_shoot;     /* default: X / Square  ; keyboard Space, Ctrl */
    int btn_confirm;   /* default: A / Cross   ; keyboard Enter, Space */
    int btn_start;     /* Start / Options      ; keyboard Esc, P */
    int btn_back;      /* Back / Select / Share; keyboard Tab */
    int key_q;         /* keyboard Q */
    int menu_up_extra; /* inputs that mean 'up' only in menus (keyboard W) */
    int key_f[4];      /* F1, F3, F5, F7 (keyboard only) */
    int btn_menu;      /* the port's pause menu (Esc / Start); not seen by the game */
    /* analogue, -32768..32767 (SDL range) */
    int stick_x, stick_y;
} InputDevice;

typedef struct {
    int stick_deadzone;      /* default 8000 (~25%) */
    int stick_up_down_menu;  /* left stick also navigates menus up/down: default 1 */
    int up_jumps_in_play;    /* legacy: D-pad/stick/W up also jumps; default 0 (off) */
    int down_in_play;        /* pass D-pad/stick down through in gameplay; default 1 */
} InputConfig;

void input_default_config(InputConfig *c);
void input_update(const InputDevice *d);       /* call once per frame */

uint8_t input_joy_gameplay(void);   /* player control */
uint8_t input_joy_menu(void);       /* shop grid, other menus */
int input_jump_without_up(void);   /* jump button held with no up: hostio keeps it out of doorways */
int     input_confirm_held(void);   /* "fire" in title/menus */
int     input_pause_pressed(void);  /* edge: Start pressed this frame */
int     input_option_pressed(int n);/* edge: 0..3 = F1/F3/F5/F7 (Back maps to F1) */
int     input_pause_held(void);
int     input_quit_held(void);       /* keyboard Q, or Back/Select */
int     input_option_held(int n);

extern InputConfig input_cfg;
extern int input_at_door;   /* set by the game layer: Flimbo is in a doorway, so up enters it */
#endif
