#include "menu.h"
#include "hud/font.h"
#include "game/session.h"
#include <stdio.h>
#include <string.h>

enum { IT_RESUME, IT_LIVES, IT_WIDE, IT_CRT, IT_INTSCALE, IT_FULLSCREEN, IT_SID, IT_VOLUME, IT_TIMER, IT_PROGRESS,
       IT_HINT, IT_INTRO, IT_ACH, IT_RESET, IT_QUIT, IT_COUNT };
static const char *const labels[IT_COUNT] = { "RESUME", "UNLIMITED LIVES", "WIDESCREEN", "CRT FILTER", "INTEGER SCALING", "FULLSCREEN",
    "SID CHIP", "VOLUME", "RUN TIMER", "LEVEL PROGRESS", "SCROLL HINT", "LOADING SCREEN", "ACHIEVEMENTS", "RESTART GAME", "QUIT" };

void menu_open(Menu *m) { m->open = 1; m->sel = 0; m->page = 0; m->repeat = 0; m->top = 0; m->armed = -1; }

static void value(const Settings *s, int i, char *o, int n) {
    o[0] = 0;
    switch (i) {
    case IT_WIDE: snprintf(o, (size_t)n, "%s", s->widescreen == WS_FULL ? "ON" : "OFF"); break;
    case IT_CRT: snprintf(o, (size_t)n, "%s", s->crt ? "ON" : "OFF"); break;
    case IT_INTSCALE: snprintf(o, (size_t)n, "%s", s->integer_scale ? "ON" : "OFF"); break;
    case IT_FULLSCREEN: snprintf(o, (size_t)n, "%s", s->fullscreen ? "ON" : "OFF"); break;
    case IT_SID: snprintf(o, (size_t)n, "%d", s->sid_model); break;
    case IT_VOLUME: snprintf(o, (size_t)n, "%d%%", s->volume); break;
    case IT_TIMER: snprintf(o, (size_t)n, "%s", s->show_timer ? "ON" : "OFF"); break;
    case IT_PROGRESS: snprintf(o, (size_t)n, "%s", s->show_progress ? "ON" : "OFF"); break;
    case IT_INTRO: snprintf(o, (size_t)n, "%s", s->intro ? "ON" : "OFF"); break;
    case IT_LIVES: snprintf(o, (size_t)n, "%s", s->unlimited_lives ? "ON" : "OFF"); break;
    case IT_HINT: if (s->hint) snprintf(o, (size_t)n, "AFTER %dS", s->hint_delay); else snprintf(o, (size_t)n, "OFF"); break;
    case IT_ACH: { int c = 0; for (int a = 0; a < ACH_COUNT; a++) c += S.unlocked[a]; snprintf(o, (size_t)n, "%d/%d", c, ACH_COUNT); } break;
    }
}

/* change item i by dir (-1/+1; 0 = confirm) */
static int change(Settings *s, int i, int dir) {
    int step = dir ? dir : 1;
    switch (i) {
    case IT_WIDE: s->widescreen = s->widescreen == WS_FULL ? WS_OFF : WS_FULL; return MENU_CHANGED;
    case IT_CRT: s->crt ^= 1; return MENU_CHANGED;
    case IT_INTSCALE: s->integer_scale ^= 1; return MENU_CHANGED;
    case IT_FULLSCREEN: s->fullscreen ^= 1; return MENU_CHANGED;
    case IT_SID: s->sid_model = s->sid_model == 6581 ? 8580 : 6581; return MENU_CHANGED;
    case IT_VOLUME: s->volume += (dir ? dir : 1) * 10; if (s->volume > 100) s->volume = dir ? 100 : 0; if (s->volume < 0) s->volume = 0; return MENU_CHANGED;
    case IT_TIMER: s->show_timer ^= 1; return MENU_CHANGED;
    case IT_PROGRESS: s->show_progress ^= 1; return MENU_CHANGED;
    case IT_INTRO: s->intro ^= 1; return MENU_CHANGED;
    case IT_LIVES: s->unlimited_lives ^= 1; return MENU_CHANGED;
    case IT_HINT: {   /* off, 0, 30, 60, 120, 300 seconds */
        static const int steps[] = { -1, 0, 30, 60, 120, 300 }; int cur = 0;
        for (int k = 0; k < 6; k++) if ((s->hint ? s->hint_delay : -1) == steps[k]) cur = k;
        cur = (cur + 6 + step) % 6;
        if (steps[cur] < 0) s->hint = 0; else { s->hint = 1; s->hint_delay = steps[cur]; }
        return MENU_CHANGED; }
    }
    return 0;
}

int menu_update(Menu *m, Settings *s, const InputDevice *d) {
    int r = MENU_NONE;
    #define EDGE(f) (d->f && !m->prev.f)
    int up = d->dpad_up || d->stick_y < -16000, down = d->dpad_down || d->stick_y > 16000;
    int left = d->dpad_left || d->stick_x < -16000, right = d->dpad_right || d->stick_x > 16000;
    int pup = m->prev.dpad_up || m->prev.stick_y < -16000, pdown = m->prev.dpad_down || m->prev.stick_y > 16000;
    int pleft = m->prev.dpad_left || m->prev.stick_x < -16000, pright = m->prev.dpad_right || m->prev.stick_x > 16000;
    /* held directions repeat after a short delay */
    int held = up || down || left || right;
    m->repeat = held ? m->repeat + 1 : 0;
    int rep = m->repeat > 20 && m->repeat % 5 == 0;
    int eu = (up && !pup) || (up && rep), ed = (down && !pdown) || (down && rep);
    int el = (left && !pleft) || (left && rep), er = (right && !pright) || (right && rep);
    /* confirm only: jump is W/Up on the keyboard, so it would also move the selection (Up from RESUME wraps
     * round to QUIT and chose it in the same frame). A key bound to both confirm and shoot (Space) confirms. */
    int ok = EDGE(btn_confirm), back = EDGE(btn_back) || EDGE(btn_menu) || (EDGE(btn_shoot) && !d->btn_confirm);
    if (m->page == 1) {                     /* achievements list */
        if (eu && m->top > 0) m->top--;
        if (ed && m->top < ACH_COUNT - 8) m->top++;
        if (ok || back) m->page = 0;
    } else {
        if (eu) m->sel = (m->sel + IT_COUNT - 1) % IT_COUNT;
        if (ed) m->sel = (m->sel + 1) % IT_COUNT;
        if (m->armed != m->sel) m->armed = -1;      /* moving away cancels "press again" */
        if (el) r |= change(s, m->sel, -1);
        if (er) r |= change(s, m->sel, +1);
        if (ok) {
            if (m->sel == IT_RESUME) { m->open = 0; r |= MENU_CLOSED; }
            else if ((m->sel == IT_QUIT || m->sel == IT_RESET) && m->armed != m->sel) m->armed = m->sel;   /* ask once more */
            else if (m->sel == IT_QUIT) r |= MENU_QUIT;
            else if (m->sel == IT_RESET) { m->open = 0; r |= MENU_CLOSED | MENU_RESET; }
            else if (m->sel == IT_ACH) { m->page = 1; m->top = 0; }
            else r |= change(s, m->sel, 0);
        }
        if (back) { m->open = 0; r |= MENU_CLOSED; }
    }
    m->prev = *d;
    return r;
    #undef EDGE
}

static void box(uint8_t *fb, int pitch, int w, int h, int x, int y, int bw, int bh, uint8_t fill, uint8_t edge) {
    for (int yy = y; yy < y + bh; yy++) for (int xx = x; xx < x + bw; xx++) {
        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
        fb[yy * pitch + xx] = (yy == y || yy == y + bh - 1 || xx == x || xx == x + bw - 1) ? edge : fill;
    }
}

void menu_draw(const Menu *m, const Settings *s, uint8_t *fb, int pitch, int w, int h, int x0) {
    /* dim the picture: every colour to a darker one */
    static const uint8_t dim[16] = { 0, 11, 9, 11, 9, 9, 0, 8, 9, 0, 2, 0, 11, 5, 6, 12 };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) fb[y * pitch + x] = dim[fb[y * pitch + x] & 15];
    int cx = x0 + 192, bw = 220, bx = cx - bw / 2;
    char v[32];
    if (m->page == 1) {
        int bh = 8 * 22 + 30, by = 136 - bh / 2;
        box(fb, pitch, w, h, bx - 20, by, bw + 40, bh, 0, 12);
        font_draw(fb, pitch, w, h, cx - font_text_width("ACHIEVEMENTS") / 2, by + 8, "ACHIEVEMENTS", 7, -1);
        for (int i = 0; i < 8 && m->top + i < ACH_COUNT; i++) {
            int a = m->top + i, y = by + 24 + i * 22;
            font_draw(fb, pitch, w, h, bx - 10, y, achievement_info[a].name, S.unlocked[a] ? 13 : 12, -1);
            font_draw(fb, pitch, w, h, bx - 10, y + 9, achievement_info[a].how, S.unlocked[a] ? 15 : 11, -1);
            if (S.unlocked[a]) font_draw(fb, pitch, w, h, bx + bw + 4, y, "*", 7, -1);
        }
        return;
    }
    int bh = IT_COUNT * 12 + 34, by = 136 - bh / 2;
    box(fb, pitch, w, h, bx, by, bw, bh, 0, 12);
    font_draw(fb, pitch, w, h, cx - font_text_width("PAUSED") / 2, by + 8, "PAUSED", 7, -1);
    for (int i = 0; i < IT_COUNT; i++) {
        int y = by + 24 + i * 12, sel = i == m->sel;
        if (sel) box(fb, pitch, w, h, bx + 4, y - 2, bw - 8, 11, 6, 6);
        font_draw(fb, pitch, w, h, bx + 10, y, labels[i], sel ? 1 : 15, -1);
        value(s, i, v, sizeof v);
        if (i == m->armed) snprintf(v, sizeof v, "PRESS AGAIN");
        if (v[0]) font_draw(fb, pitch, w, h, bx + bw - 10 - font_text_width(v), y, v, sel ? 7 : 12, -1);
    }
    (void)h;
}
