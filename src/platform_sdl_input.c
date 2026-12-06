/* SDL2 -> InputDevice. Uses SDL_GameController (Xbox/PlayStation/Switch layouts via SDL's mapping DB).
 * Bindings come from flimbo.ini (see settings.c for the defaults):
 *   South (A / Cross)   = jump in play, confirm in menus
 *   West  (X / Square)  = shoot; East (B / Circle) = shoot too
 *   D-pad + left stick  = move / navigate
 *   Start = the port's pause menu, Back/Select = music/sfx option
 * Keyboard: W/Up = jump (and up in menus), A/D or Left/Right = move, S/Down = down, Space/Ctrl = shoot,
 *           Enter = confirm, Esc = pause menu, P = the game's own pause, Tab = option, F1/F3/F5/F7 = original option keys, Q = quit game.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include "input.h"
#include "settings.h"

#define MAXB 8
static SDL_GameController *pad;
static struct { int n; int code[MAXB]; } kb[ACT_COUNT], pb[ACT_COUNT];

/* RecompLauncher (and players) may write its own names: map them to SDL's. Triggers are axes in SDL. */
#define PAD_LT 100
#define PAD_RT 101
static const char *const key_alias[][2] = {
    {"Shift", "Left Shift"}, {"Ctrl", "Left Ctrl"}, {"Control", "Left Ctrl"}, {"Alt", "Left Alt"}, {"Enter", "Return"},
    {"Esc", "Escape"}, {"Mouse Left", ""}, {"Mouse Right", ""}, {"Mouse Middle", ""}, {"Mouse 4", ""}, {"Mouse 5", ""},
    {"Wheel Up", ""}, {"Wheel Down", ""} };
static const char *const pad_alias[][2] = {
    {"Cross", "a"}, {"Circle", "b"}, {"Square", "x"}, {"Triangle", "y"}, {"LB", "leftshoulder"}, {"RB", "rightshoulder"},
    {"L1", "leftshoulder"}, {"R1", "rightshoulder"}, {"Select", "back"}, {"Options", "start"}, {"Menu", "start"},
    {"View", "back"}, {"L3", "leftstick"}, {"R3", "rightstick"}, {"LS", "leftstick"}, {"RS", "rightstick"},
    {"Left Stick", "leftstick"}, {"Right Stick", "rightstick"},
    {"D-pad Up", "dpup"}, {"D-pad Down", "dpdown"}, {"D-pad Left", "dpleft"}, {"D-pad Right", "dpright"},
    {"DPad Up", "dpup"}, {"DPad Down", "dpdown"}, {"DPad Left", "dpleft"}, {"DPad Right", "dpright"},
    {"Up", "dpup"}, {"Down", "dpdown"}, {"Left", "dpleft"}, {"Right", "dpright"} };
static int pad_code(const char *n) {
    if (!SDL_strcasecmp(n, "LT") || !SDL_strcasecmp(n, "L2") || !SDL_strcasecmp(n, "lefttrigger")) return PAD_LT;
    if (!SDL_strcasecmp(n, "RT") || !SDL_strcasecmp(n, "R2") || !SDL_strcasecmp(n, "righttrigger")) return PAD_RT;
    for (size_t i = 0; i < sizeof pad_alias / sizeof *pad_alias; i++) if (!SDL_strcasecmp(n, pad_alias[i][0])) n = pad_alias[i][1];
    char low[64]; size_t k = 0; for (; n[k] && k < sizeof low - 1; k++) low[k] = (char)SDL_tolower((unsigned char)n[k]); low[k] = 0;
    return (int)SDL_GameControllerGetButtonFromString(low);
}
static int key_code(const char *n) {
    for (size_t i = 0; i < sizeof key_alias / sizeof *key_alias; i++) if (!SDL_strcasecmp(n, key_alias[i][0])) n = key_alias[i][1];
    return *n ? (int)SDL_GetScancodeFromName(n) : 0;
}

/* split "a, b ,c" (or "a|b") and resolve each name; unknown names are reported in warn */
static void bind(const char *list, int is_pad, int act, char *warn, int warnlen) {
    char buf[SETTINGS_LIST]; snprintf(buf, sizeof buf, "%s", list);
    for (char *tok = strtok(buf, ",|"); tok; tok = strtok(NULL, ",|")) {
        while (*tok == ' ' || *tok == '\t') tok++;
        char *e = tok + strlen(tok); while (e > tok && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        if (!*tok) continue;
        int code = is_pad ? pad_code(tok) : key_code(tok);
        if (code <= (is_pad ? -1 : 0)) {    /* SDL_CONTROLLER_BUTTON_INVALID = -1, SDL_SCANCODE_UNKNOWN = 0 */
            size_t l = strlen(warn);
            snprintf(warn + l, (size_t)warnlen - l, "%s %s: unknown %s \"%s\"\n", is_pad ? "controller" : "keyboard",
                     settings_action_names[act], is_pad ? "button" : "key", tok);
            continue;
        }
        if (is_pad ? pb[act].n < MAXB : kb[act].n < MAXB) { if (is_pad) pb[act].code[pb[act].n++] = code; else kb[act].code[kb[act].n++] = code; }
    }
}

void platform_input_configure(const Settings *s, char *warn, int warnlen) {
    warn[0] = 0;
    memset(kb, 0, sizeof kb); memset(pb, 0, sizeof pb);
    for (int a = 0; a < ACT_COUNT; a++) { bind(s->keys[a], 0, a, warn, warnlen); bind(s->pad[a], 1, a, warn, warnlen); }
    input_cfg.stick_deadzone = s->stick_deadzone;
    input_cfg.up_jumps_in_play = s->up_jumps;
}

void platform_input_open(void) {
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && (pad = SDL_GameControllerOpen(i))) break;
}

void platform_input_event(const SDL_Event *e) {
    if (e->type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e->cdevice.which);
    if (e->type == SDL_CONTROLLERDEVICEREMOVED && pad &&
        e->cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
        SDL_GameControllerClose(pad); pad = NULL; platform_input_open();
    }
}

static int held(const Uint8 *k, int a) {
    for (int i = 0; i < kb[a].n; i++) if (k[kb[a].code[i]]) return 1;
    if (pad) for (int i = 0; i < pb[a].n; i++) {
        int c = pb[a].code[i];
        if (c == PAD_LT || c == PAD_RT) { if (SDL_GameControllerGetAxis(pad, c == PAD_LT ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) return 1; }
        else if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)c)) return 1;
    }
    return 0;
}

static InputDevice last;
const InputDevice *platform_input_last(void) { return &last; }

/* reads keyboard and pad; feeds the game unless 'to_game' is 0 (pause menu open) */
void platform_input_poll(int to_game) {
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    InputDevice d = {0};
    d.dpad_left  = held(k, ACT_LEFT);
    d.dpad_right = held(k, ACT_RIGHT);
    d.dpad_up    = held(k, ACT_UP);
    d.dpad_down  = held(k, ACT_DOWN);
    d.btn_jump   = held(k, ACT_JUMP);
    d.btn_shoot  = held(k, ACT_SHOOT);
    d.btn_confirm= held(k, ACT_CONFIRM);
    d.btn_start  = held(k, ACT_PAUSE);
    d.btn_back   = held(k, ACT_OPTION);
    d.btn_menu   = held(k, ACT_MENU);
    d.key_q      = k[SDL_SCANCODE_Q];
    d.key_f[0] = k[SDL_SCANCODE_F1]; d.key_f[1] = k[SDL_SCANCODE_F3];
    d.key_f[2] = k[SDL_SCANCODE_F5]; d.key_f[3] = k[SDL_SCANCODE_F7];
    if (pad) {
        d.stick_x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        d.stick_y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    }
    last = d;
    if (to_game) input_update(&d);
    else { InputDevice none = {0}; input_update(&none); }
}

/* what to press to start, as written on the loading screen: the confirm button of the pad in use, or Enter */
const char *platform_confirm_label(void) {
    if (!pad) return "ENTER";
    switch (SDL_GameControllerGetType(pad)) {
    case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return "X";
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return "B";
    default: return "A";
    }
}
