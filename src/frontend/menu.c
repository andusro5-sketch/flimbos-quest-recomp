#include "game/checkpoint.h"
#include "menu.h"
#include "hud/font.h"
#include "game/session.h"
#include <stdio.h>
#include <string.h>

enum { IT_RESUME, IT_CHEATS, IT_WIDE, IT_CRT, IT_INTSCALE, IT_FULLSCREEN, IT_SID, IT_VOLUME, IT_TIMER, IT_PROGRESS,
       IT_INTRO, IT_ACH, IT_SAVE_QUIT, IT_RESET, IT_QUIT, IT_COUNT };
static const char *const labels[IT_COUNT] = { "RESUME", "CHEATS", "WIDESCREEN", "CRT FILTER", "INTEGER SCALING", "FULLSCREEN",
    "SID CHIP", "VOLUME", "RUN TIMER", "LEVEL PROGRESS", "LOADING SCREEN", "ACHIEVEMENTS", "SAVE AND QUIT", "RESTART GAME", "QUIT" };
/* the CHEATS page (page 4): all off at every start; any of them on means no achievements or records */
enum { CH_LIVES = 100, CH_CLOCK, CH_INVINCIBLE, CH_ONE_HIT, CH_HINT, CH_BACK, CH_END };
#define CH_COUNT (CH_END - CH_LIVES)
static const char *const ch_labels[CH_COUNT] = { "UNLIMITED LIVES", "DISABLE TIMER", "INVINCIBLE", "ONE-HIT KILLS", "SCROLL HINT", "BACK" };

void menu_open(Menu *m) { m->open = 1; m->sel = 0; m->page = 0; m->repeat = 0; m->top = 0; m->armed = -1; }
void menu_open_page(Menu *m, int page) { menu_open(m); m->page = page; m->picked = 0; }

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
    case IT_SAVE_QUIT:   /* where you would continue from: the start of this level */
        if (S.running && checkpoint_current()->have) snprintf(o, (size_t)n, "AT LEVEL %d", checkpoint_current()->level + 1);
        else snprintf(o, (size_t)n, "NO GAME");
        break;
    case IT_CHEATS: { int c = s->unlimited_lives + s->stop_clock + s->invincible + s->one_hit + (s->hint != 0);
        if (c) snprintf(o, (size_t)n, "%d ON", c); else snprintf(o, (size_t)n, "OFF"); } break;
    case CH_LIVES: snprintf(o, (size_t)n, "%s", s->unlimited_lives ? "ON" : "OFF"); break;
    case CH_CLOCK: snprintf(o, (size_t)n, "%s", s->stop_clock ? "ON" : "OFF"); break;
    case CH_INVINCIBLE: snprintf(o, (size_t)n, "%s", s->invincible ? "ON" : "OFF"); break;
    case CH_ONE_HIT: snprintf(o, (size_t)n, "%s", s->one_hit ? "ON" : "OFF"); break;
    case CH_HINT: if (s->hint) snprintf(o, (size_t)n, "AFTER %dS", s->hint_delay); else snprintf(o, (size_t)n, "OFF"); break;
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
    case CH_LIVES: s->unlimited_lives ^= 1; return MENU_CHANGED;
    case CH_CLOCK: s->stop_clock ^= 1; return MENU_CHANGED;
    case CH_INVINCIBLE: s->invincible ^= 1; return MENU_CHANGED;
    case CH_ONE_HIT: s->one_hit ^= 1; return MENU_CHANGED;
    case CH_HINT: {   /* off, 0, 30, 60, 120, 300 seconds */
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
    if (m->page == 3) {                     /* a saved game: CONTINUE or NEW GAME */
        if (eu || ed) m->sel ^= 1;
        if (ok) { m->picked = m->sel + 1; m->open = 0; r |= MENU_CLOSED | MENU_PICKED; }
        else if (back) { m->open = 0; r |= MENU_CLOSED; }
        m->prev = *d;
        return r;
    }
    if (m->page == 2) {                     /* 1-7, then BACK */
        if (eu) m->sel = (m->sel + 7) % 8;
        if (ed) m->sel = (m->sel + 1) % 8;
        if (ok && m->sel < 7) { m->picked = m->sel + 1; m->open = 0; r |= MENU_CLOSED | MENU_PICKED; }
        else if (ok || back) { m->open = 0; r |= MENU_CLOSED; }
        m->prev = *d;
        return r;
    }
    if (m->page == 4) {                     /* cheats, then BACK */
        if (eu) m->sel = (m->sel + CH_COUNT - 1) % CH_COUNT;
        if (ed) m->sel = (m->sel + 1) % CH_COUNT;
        if (el) r |= change(s, CH_LIVES + m->sel, -1);
        if (er) r |= change(s, CH_LIVES + m->sel, +1);
        if ((ok && CH_LIVES + m->sel == CH_BACK) || back) { m->page = 0; m->sel = IT_CHEATS; }
        else if (ok) r |= change(s, CH_LIVES + m->sel, 0);
        m->prev = *d;
        return r;
    }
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
            else if (m->sel == IT_SAVE_QUIT && !(S.running && checkpoint_current()->have)) { /* nothing to save */ }
            else if ((m->sel == IT_QUIT || m->sel == IT_RESET || m->sel == IT_SAVE_QUIT) && m->armed != m->sel) m->armed = m->sel;   /* ask once more */
            else if (m->sel == IT_SAVE_QUIT) r |= MENU_SAVE_QUIT;
            else if (m->sel == IT_QUIT) r |= MENU_QUIT;
            else if (m->sel == IT_RESET) { m->open = 0; r |= MENU_CLOSED | MENU_RESET; }
            else if (m->sel == IT_ACH) { m->page = 1; m->top = 0; }
            else if (m->sel == IT_CHEATS) { m->page = 4; m->sel = 0; }
            else r |= change(s, m->sel, 0);
        }
        if (back) { m->open = 0; r |= MENU_CLOSED; }
    }
    m->prev = *d;
    return r;
    #undef EDGE
}

/* ---- the scroll the menu is written on (C64 colours: 7 parchment, 8 tan, 9 dark brown, 0 ink) ---- */
static void px(uint8_t *fb, int pitch, int w, int h, int x, int y, uint8_t c) {
    if (x >= 0 && y >= 0 && x < w && y < h) fb[y * pitch + x] = c;
}
static unsigned noise(int x, int y) { unsigned n = (unsigned)(x * 374761393 + y * 668265263); n = (n ^ (n >> 13)) * 1274126177u; return n ^ (n >> 16); }

/* a wooden roller across the scroll, 14 high from row y, with turned knobs past both edges */
#define ROLL_H 14
static void roller(uint8_t *fb, int pitch, int w, int h, int x, int y, int bw) {
    static const uint8_t shade[ROLL_H] = { 0, 9, 8, 8, 10, 7, 10, 8, 8, 8, 9, 9, 9, 0 };   /* lit from above */
    for (int r = 0; r < ROLL_H; r++) for (int xx = x - 4; xx < x + bw + 4; xx++) {
        uint8_t c = shade[r];
        if (c == 8 && noise(xx / 3, r + y) % 7 == 0) c = 9;               /* wood grain */
        px(fb, pitch, w, h, xx, y + r, c);
    }
    for (int side = 0; side < 2; side++) {                                  /* knobs, rounded */
        int kx = side ? x + bw + 4 : x - 13;
        static const uint8_t kshade[9] = { 0, 9, 8, 10, 7, 10, 8, 9, 0 };
        for (int r = -3; r < ROLL_H + 3; r++) for (int c = 0; c < 9; c++) {
            int top = r == -3 || r == ROLL_H + 2, corner = (r == -3 || r == ROLL_H + 2) && (c < 2 || c > 6);
            if (corner) continue;
            uint8_t col = top ? 0 : kshade[c];
            if (!top && (r == -2 || r == ROLL_H + 1) && (c == 0 || c == 8)) continue;
            px(fb, pitch, w, h, kx + c, y + r, col);
        }
    }
}

/* parchment from the middle of the top roller to the middle of the bottom one: a warm dither of the C64's
 * yellow and light red, aged speckles, darker frayed edges, a shadow under the top roller */
static void scroll(uint8_t *fb, int pitch, int w, int h, int x, int y, int bw, int bh) {
    int top = y + ROLL_H / 2, bottom = y + bh - ROLL_H / 2;
    for (int yy = top; yy < bottom; yy++) {
        int fray_l = noise(0, yy) % 3 == 0, fray_r = noise(1, yy) % 3 == 0;   /* uneven edges */
        for (int xx = x + fray_l; xx < x + bw - fray_r; xx++) {
            int d = xx - x, e = x + bw - 1 - xx, edge = d < e ? d : e;
            int v = yy - top < bottom - 1 - yy ? yy - top : bottom - 1 - yy;
            if (v < edge) edge = v + 2;                                      /* age the ends a little less */
            edge += (int)(noise(xx >> 2, yy >> 2) % 3) - 1;                  /* uneven, like old paper */
            int chk = (xx + yy) & 1, q = chk && !(yy & 1);
            uint8_t c = 7;                                                   /* clean middle for the text */
            if (edge < 2) c = 9;
            else if (edge < 4) c = 8;
            else if (edge < 7) c = chk ? 8 : 10;
            else if (edge < 11) c = chk ? 10 : 7;
            else if (edge < 15) c = q ? 10 : 7;
            if (c == 7 && noise(xx, yy) % 131 == 0) c = 8;                   /* a few specks */
            if (yy < y + ROLL_H + 3) c = yy < y + ROLL_H + 1 ? 9 : 8;      /* shadow of the roller */
            px(fb, pitch, w, h, xx, yy, c);
        }
    }
    roller(fb, pitch, w, h, x, y, bw);
    roller(fb, pitch, w, h, x, y + bh - ROLL_H, bw);
}

/* a small flourish either side of a heading: ~o~ */
static void heading(uint8_t *fb, int pitch, int w, int h, int cx, int y, const char *t) {
    int tw = font_text_width(t);
    font_draw(fb, pitch, w, h, cx - tw / 2, y, t, 2, -1);
    for (int side = -1; side <= 1; side += 2) {
        int x0 = side < 0 ? cx - tw / 2 - 30 : cx + tw / 2 + 6;
        for (int i = 0; i < 24; i++) px(fb, pitch, w, h, x0 + i, y + 3 + ((i / 3) % 2), 9);
        int dx = side < 0 ? x0 + 24 : x0 - 1;
        px(fb, pitch, w, h, dx, y + 2, 2); px(fb, pitch, w, h, dx, y + 3, 2); px(fb, pitch, w, h, dx, y + 4, 2);
    }
}

void menu_draw(const Menu *m, const Settings *s, uint8_t *fb, int pitch, int w, int h, int x0) {
    /* dim the picture: every colour to a darker one */
    static const uint8_t dim[16] = { 0, 11, 9, 11, 9, 9, 0, 8, 9, 0, 2, 0, 11, 5, 6, 12 };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) fb[y * pitch + x] = dim[fb[y * pitch + x] & 15];
    int cx = x0 + 192, bw = 220, bx = cx - bw / 2;
    char v[32];
    if (m->page == 1) {
        int sw = bw + 40, sx = bx - 20, bh = 8 * 22 + 52, by = 136 - bh / 2;
        scroll(fb, pitch, w, h, sx, by, sw, bh);
        heading(fb, pitch, w, h, cx, by + 20, "ACHIEVEMENTS");
        for (int i = 0; i < 8 && m->top + i < ACH_COUNT; i++) {
            int a = m->top + i, y = by + 34 + i * 22, got = S.unlocked[a];
            font_draw(fb, pitch, w, h, sx + 12, y, achievement_info[a].name, got ? 0 : 12, -1);
            font_draw(fb, pitch, w, h, sx + 12, y + 9, achievement_info[a].how, got ? 9 : 12, -1);
            if (got) {                                                  /* a red wax seal */
                int sxx = sx + sw - 20, syy = y + 2;
                for (int r = -4; r <= 4; r++) for (int c = -4; c <= 4; c++)
                    if (r * r + c * c <= 17) px(fb, pitch, w, h, sxx + c, syy + r, (r * r + c * c > 10) ? 2 : (r < 0 && c < 0 ? 10 : 2));
                px(fb, pitch, w, h, sxx, syy, 10);
            }
        }
        
        return;
    }
    if (m->page == 3) {
        int bh = 2 * 14 + 72, by = 136 - bh / 2;
        scroll(fb, pitch, w, h, bx, by, bw, bh);
        heading(fb, pitch, w, h, cx, by + 20, "SAVED GAME");
        for (int i = 0; i < 2; i++) {
            int y = by + 40 + i * 16, sel = i == m->sel;
            char t[24]; if (i == 0) snprintf(t, sizeof t, "CONTINUE LEVEL %d", m->info + 1); else snprintf(t, sizeof t, "NEW GAME");
            if (sel) for (int yy = y - 3; yy < y + 10; yy++)
                for (int xx = cx - 70 + (int)(noise(2, yy) % 2); xx < cx + 70 - (int)(noise(3, yy) % 2); xx++) px(fb, pitch, w, h, xx, yy, 9);
            font_draw(fb, pitch, w, h, cx - font_text_width(t) / 2, y, t, sel ? 1 : 0, -1);
        }
        return;
    }
    if (m->page == 2) {
        int bh = 8 * 14 + 52, by = 136 - bh / 2;
        scroll(fb, pitch, w, h, bx, by, bw, bh);
        heading(fb, pitch, w, h, cx, by + 20, "SECRET PASSAGE");
        for (int i = 0; i < 8; i++) {
            int y = by + 36 + i * 14, sel = i == m->sel;
            char t[24]; if (i < 7) snprintf(t, sizeof t, "LEVEL %d", i + 1); else snprintf(t, sizeof t, "BACK");
            if (sel) for (int yy = y - 3; yy < y + 10; yy++)
                for (int xx = cx - 50 + (int)(noise(2, yy) % 2); xx < cx + 50 - (int)(noise(3, yy) % 2); xx++) px(fb, pitch, w, h, xx, yy, 9);
            font_draw(fb, pitch, w, h, cx - font_text_width(t) / 2, y, t, sel ? 1 : 0, -1);
        }
        return;
    }
    if (m->page == 4) {
        int bh = CH_COUNT * 12 + 88, by = 136 - bh / 2;
        scroll(fb, pitch, w, h, bx, by, bw, bh);
        heading(fb, pitch, w, h, cx, by + 20, "CHEATS");
        for (int i = 0; i < CH_COUNT; i++) {
            int y = by + 34 + i * 12 + (i == CH_COUNT - 1 ? 6 : 0), sel = i == m->sel;
            if (sel) for (int yy = y - 2; yy < y + 9; yy++)
                for (int xx = bx + 6 + (int)(noise(2, yy) % 2); xx < bx + bw - 6 - (int)(noise(3, yy) % 2); xx++) px(fb, pitch, w, h, xx, yy, 9);
            font_draw(fb, pitch, w, h, bx + 12, y, ch_labels[i], sel ? 1 : 0, -1);
            value(s, CH_LIVES + i, v, sizeof v);
            if (v[0]) font_draw(fb, pitch, w, h, bx + bw - 12 - font_text_width(v), y, v, sel ? 7 : 9, -1);
        }
        const char *note = "NO ACHIEVEMENTS WHILE ON", *note2 = "ALL OFF AT EVERY START";
        int ny = by + 34 + CH_COUNT * 12 + 10;
        font_draw(fb, pitch, w, h, cx - font_text_width(note) / 2, ny, note, 9, -1);
        font_draw(fb, pitch, w, h, cx - font_text_width(note2) / 2, ny + 10, note2, 9, -1);
        return;
    }
    int bh = IT_COUNT * 12 + 62, by = 136 - bh / 2;
    scroll(fb, pitch, w, h, bx, by, bw, bh);
    heading(fb, pitch, w, h, cx, by + 20, "PAUSED");
    {   /* which version this is, small, at the foot of the scroll */
        char ver[24]; snprintf(ver, sizeof ver, "V%s", FLIMBO_VERSION);
        font_draw(fb, pitch, w, h, bx + bw - 12 - font_text_width(ver), by + bh - ROLL_H - 10, ver, 9, -1);
    }
    for (int i = 0; i < IT_COUNT; i++) {
        int y = by + 34 + i * 12, sel = i == m->sel;
        if (sel) {                                                      /* an inked band, ragged at the ends */
            for (int yy = y - 2; yy < y + 9; yy++)
                for (int xx = bx + 6 + (int)(noise(2, yy) % 2); xx < bx + bw - 6 - (int)(noise(3, yy) % 2); xx++)
                    px(fb, pitch, w, h, xx, yy, 9);
        }
        font_draw(fb, pitch, w, h, bx + 12, y, labels[i], sel ? 1 : 0, -1);
        value(s, i, v, sizeof v);
        if (i == m->armed) snprintf(v, sizeof v, "PRESS AGAIN");
        if (v[0]) font_draw(fb, pitch, w, h, bx + bw - 12 - font_text_width(v), y, v, sel ? 7 : (i == m->armed ? 2 : 9), -1);
    }
}
