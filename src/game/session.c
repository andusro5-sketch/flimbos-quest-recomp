/* Run timer, splits, level progress, achievements and saved high scores (see session.h).
 *
 * Game facts used (tape build):
 *   $142D  STY $02AF   new game (lives set)          $15FC  DEC $02AF   a life lost ($FF = game over)
 *   $7632  INC $02A7   next tape file is loaded: file n-1 -> level n-1 starts, level n-2 was completed;
 *                      file 7 is the ending, so $02A7 = 8 means the quest is complete
 *   $998C  level 0..6                   $276F  mystery-code letters collected, $7401+level letters needed
 *   $0F/$10 camera column (0..360)      $02A8-$02AA score, $02AB-$02AD money (BCD), $02AF lives - 1
 *   $2646  STA $15 (= 1)   a door is entered (shop when Flimbo is at $A24F/$A23F)
 *   $84B6  high-score table: 6 x (rank 3, name 3, score 6 screen codes)
 */
#include "session.h"
#include "game.h"
#include "checkpoint.h"
#include "c64/machine.h"
#include "c64/vic.h"
#include "hud/font.h"
#include "game/widescreen.h"
#include "game/hint.h"
#include "game/hostio.h"
#include <time.h>
#ifdef FLIMBO_RL_ACH
#include "rl_achievements.h"
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

Session S;
const AchievementInfo achievement_info[ACH_COUNT] = {
    {"level1", "LEVEL 1 CLEARED", "Complete level 1"},
    {"level2", "LEVEL 2 CLEARED", "Complete level 2"},
    {"level3", "LEVEL 3 CLEARED", "Complete level 3"},
    {"level4", "LEVEL 4 CLEARED", "Complete level 4"},
    {"level5", "LEVEL 5 CLEARED", "Complete level 5"},
    {"level6", "LEVEL 6 CLEARED", "Complete level 6"},
    {"level7", "LEVEL 7 CLEARED", "Complete level 7"},
    {"quest", "QUEST COMPLETE", "Reach the ending"},
    {"flawless", "FLAWLESS", "Complete a level without losing a life"},
    {"shopper", "SHOPPER", "Buy something in the shop"},
    {"savings", "SAVINGS", "Have 10000 coins at once"},
    {"highroller", "HIGH ROLLER", "Score 100000 points"},
    {"halloffame", "HALL OF FAME", "Get onto the high-score table"},
    {"speed", "SPEED DEMON", "Finish the game in under 30 minutes"},
    {"nohelp", "NO HELP NEEDED", "Clear a level before the hint arrow"},
    {"sharpeyes", "SHARP EYES", "Find a scroll within 60 seconds"},
    {"codebreaker", "CODE BREAKER", "Clear a level with no letters bought"},
    {"fullset", "FULL SET", "Finish without buying a single letter"},
    {"againstclock", "AGAINST THE CLOCK", "Clear a level with under 1 minute left"},
    {"photofinish", "PHOTO FINISH", "Clear a level with under 10 s left"},
    {"iron", "IRON FLIMBO", "Finish the game without losing a life"},
    {"purist", "PURIST", "Finish in 4:3 with no hint arrow"},
    {"windowshopper", "WINDOW SHOPPER", "Walk into the shop with no coins"},
    {"bigspender", "BIG SPENDER", "Spend 5000 coins in one game"},
    {"miser", "MISER", "Finish the game without buying"},
    {"richpickings", "RICH PICKINGS", "Collect 1000 coins on one level"},
    {"secondwind", "SECOND WIND", "Lose a life, then clear on your last"},
    {"persistence", "PERSISTENCE", "Play 10 games"},
    {"nightowl", "NIGHT OWL", "Play between midnight and 4am"},
};

enum { HS = 0x84B6, HS_LEN = 72 };
static char save_path[1024];
static u8 hs_saved[HS_LEN]; static int hs_have;
static int life_lost_this_level, prev_money_valid; static long prev_money;
static long frame_counter;
static int lives_cheat;
static int hint_seen_game;        /* the scroll hint arrow has come up in this game: it counts like unlimited lives */
static int next_game_marked;
static int level_start_armed;     /* a level is starting (new game, or its file has just been read) ... */
static int level_start_pending;   /* ... and the game has just set it up for play: take the checkpoint this frame.
                                     (Not when the file arrives: the last level's bonus count in the shop comes first) */
/* per game / per level bookkeeping for the achievements */
static int lost_any_life, extras_used, extras_on_now, bought_letter_level, bought_letter_game, game_letters_prev = -1;
static long spent_game, gained_level, last_spend_frame = -1000000, last_timer_secs = -1;
void session_set_extras_on(int on) { extras_on_now = on; if (on && S.running) extras_used = 1; }
/* zero page $7F: when not 0 the game skips the DEC of the lives counter ($15F8: LDA $7F / BNE) */
void session_set_unlimited_lives(int on) { lives_cheat = on; if (on && S.running) S.cheated = 1; }

static long bcd3(u16 a) {   /* 3 BCD bytes -> number */
    long v = 0;
    for (int i = 0; i < 3; i++) { u8 b = M.ram[(u16)(a + i)]; v = v * 100 + (b >> 4) * 10 + (b & 15); }
    return v;
}

void session_format_time(long f, char *out, int n) {
    long cs = (long)(f * 100.0 / SESSION_FPS + 0.5);
    snprintf(out, (size_t)n, "%ld:%02ld.%02ld", cs / 6000, cs / 100 % 60, cs % 100);
}

static void toast(const char *msg) { snprintf(S.toast, sizeof S.toast, "%s", msg); S.toast_frames = 200; }
static void mark_casual(const char *why) {
#ifdef FLIMBO_RL_ACH
    rl_ach_casual(why);
#else
    (void)why;
#endif
}
void session_mark_next_game(void) { next_game_marked = 1; }
void session_continue(const CheckpointInfo *c) {
    S.running = 1; S.finished = 0; S.continued = 1;
    S.level = c->level; S.run_frames = c->run_frames; S.level_start = c->level_start; S.cheated = c->cheated;
    memset(S.splits, 0, sizeof S.splits);
    life_lost_this_level = 0; prev_money_valid = 0; bought_letter_level = 0; gained_level = 0; last_timer_secs = -1;
    lost_any_life = 1; extras_used = 1; bought_letter_game = 1; spent_game = 1;   /* whole-game feats are off anyway */
    game_letters_prev = -1; hint_reset(); hint_seen_game = 0; level_start_pending = level_start_armed = 0;
    if (S.achievements) toast("CONTINUED FROM YOUR SAVE");
}
void session_mark_this_game(void) {
    if (!S.running) return;
    if (!S.cheated) { mark_casual("start"); if (S.achievements) toast("NO ACHIEVEMENTS THIS GAME"); }
    S.cheated = 1;
}

static void unlock(int a) {
#ifdef FLIMBO_RL_ACH
    if (S.achievements && !S.cheated && !S.unlocked[a]) rl_ach_event(achievement_info[a].id);   /* RecompLauncher */
#endif
    if (!S.achievements || S.unlocked[a] || S.cheated) return;
    S.unlocked[a] = 1;
    char m[48]; snprintf(m, sizeof m, "* %s *", achievement_info[a].name); toast(m);
    session_save();
}

static int hs_valid(const u8 *t) {
    static const u8 rank[6][3] = { {0x31,0x13,0x14}, {0x32,0x0E,0x04}, {0x33,0x12,0x04}, {0x34,0x14,0x08}, {0x35,0x14,0x08}, {0x36,0x14,0x08} };
    for (int e = 0; e < 6; e++) {
        const u8 *p = t + e * 12;
        if (memcmp(p, rank[e], 3)) return 0;
        for (int i = 3; i < 6; i++) if (p[i] > 0x3F) return 0;
        for (int i = 6; i < 12; i++) if (p[i] < 0x30 || p[i] > 0x39) return 0;
    }
    return 1;
}
static long hs_lowest(void) {   /* score of 6th place */
    long v = 0; for (int i = 0; i < 6; i++) v = v * 10 + (M.ram[(u16)(HS + 5 * 12 + 6 + i)] - 0x30);
    return v;
}

/* every write the CPU makes passes here (cheap checks on the instruction address) */
static void watch(u16 a, u8 v) {
    widescreen_observe_write(a, v);
    switch (M.opc) {
    case 0x142D:                                   /* new game */
        if (a != 0x02AF) break;
        S.running = 1; S.finished = 0; S.cheated = lives_cheat; S.run_frames = 0; S.level_start = 0; S.level = 0;
        hint_reset(); hint_seen_game = 0;        /* a new game starts with a clean slate for the hint too */
        if (next_game_marked) {
            next_game_marked = 0; S.cheated = 1; mark_casual("start");
            if (S.achievements) toast("NO ACHIEVEMENTS THIS GAME");
        }
        memset(S.splits, 0, sizeof S.splits); life_lost_this_level = 0; prev_money_valid = 0;
        lost_any_life = 0; extras_used = extras_on_now; bought_letter_level = bought_letter_game = 0; game_letters_prev = -1;
        spent_game = gained_level = 0; last_timer_secs = -1;
        S.continued = 0; level_start_armed = 1;
        S.games_played++; if (S.games_played >= 10) unlock(ACH_PERSISTENCE);
        break;
    case 0x15FC:                                   /* a life lost */
        if (a != 0x02AF || !S.running) break;
        life_lost_this_level = 1; lost_any_life = 1;
        if (v == 0xFF) {                           /* game over */
            S.running = 0; checkpoint_forget(); level_start_pending = level_start_armed = 0;
            long score = bcd3(0x02A8);
            if (score > hs_lowest()) unlock(ACH_HALL_OF_FAME);
#ifdef FLIMBO_RL_ACH
            if (!S.cheated) rl_ach_lboard(1, (int32_t)score);   /* leaderboard 1: high score */
#endif
        }
        break;
    case 0x2B92:                                   /* the level is set up for play: letters cleared */
        if (a == 0x276F && level_start_armed && S.running) { level_start_armed = 0; level_start_pending = 1; }
        break;
    case 0x2646:                                   /* a door is entered ($15 = 1 sends the game there) */
        if (a == 0x15 && S.running && hostio_at_shop_door() && bcd3(0x02AB) == 0) unlock(ACH_WINDOW_SHOPPER);
        break;
    case 0x7632:                                   /* next tape file: a level was completed */
        if (a != 0x02A7 || !S.running || v < 2) break;
        {
            int done = v - 2;
            if (done < 0 || done > 6) break;
            long t = S.run_frames - S.level_start;
            S.splits[done] = S.run_frames;
            if (!S.cheated && (!S.best_level[done] || t < S.best_level[done])) S.best_level[done] = t;
            unlock(ACH_LEVEL1 + done);
            if (!life_lost_this_level) unlock(ACH_FLAWLESS);
            if (hint_opt.enabled && !hint_used_this_level) unlock(ACH_NO_HELP);
            if (!bought_letter_level) unlock(ACH_CODE_BREAKER);
            if (last_timer_secs >= 0 && last_timer_secs < 60) unlock(ACH_AGAINST_CLOCK);
            if (last_timer_secs >= 0 && last_timer_secs < 10) unlock(ACH_PHOTO_FINISH);
            if (life_lost_this_level && M.ram[0x02AF] == 0) unlock(ACH_SECOND_WIND);   /* $02AF = lives - 1 */
            life_lost_this_level = 0; bought_letter_level = 0; gained_level = 0; last_timer_secs = -1;
            S.level_start = S.run_frames; S.level = done + 1;
            if (v < 8) level_start_armed = 1;      /* the next level's file has just been read */
            if (v == 8) {                          /* the ending */
                S.finished = 1; S.running = 0; checkpoint_forget(); level_start_pending = level_start_armed = 0;
                int record = !S.cheated && !S.continued && (!S.best_run || S.run_frames < S.best_run);
                if (record) S.best_run = S.run_frames;
                unlock(ACH_QUEST);
                if (!S.continued) {                /* whole-game feats: not for a game continued from a save */
                    if (!lost_any_life) unlock(ACH_IRON);
                    if (!extras_used) unlock(ACH_PURIST);
                    if (!bought_letter_game) unlock(ACH_FULL_SET);
                    if (!spent_game) unlock(ACH_MISER);
                    if (S.run_frames < (long)(30 * 60 * SESSION_FPS)) unlock(ACH_SPEED);
                }
                if (record && S.toast_frames <= 0) toast("NEW BEST TIME!");
#ifdef FLIMBO_RL_ACH
                if (!S.cheated) {
                    rl_ach_lboard(1, (int32_t)bcd3(0x02A8));                                 /* high score */
                    if (!S.continued) rl_ach_lboard(2, (int32_t)(S.run_frames * 1000 / SESSION_FPS));           /* fastest quest, ms */
                }
#endif
            }
            session_save();
        }
        break;
    }
}

void session_init(const char *path) {
    int keep[4] = { S.show_timer, S.show_progress, S.achievements, S.save_hiscores };
    memset(&S, 0, sizeof S);
    S.show_timer = keep[0]; S.show_progress = keep[1]; S.achievements = keep[2]; S.save_hiscores = keep[3];
    snprintf(save_path, sizeof save_path, "%s", path ? path : "");
    machine_write_observer = watch;
#ifdef FLIMBO_RL_ACH
    { static int once; if (!once) { once = 1; rl_ach_set_info("flimbos-quest-recomp", FLIMBO_VERSION); rl_ach_init("", NULL, NULL); } }
#endif
    FILE *f = path ? fopen(path, "r") : NULL;
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq) continue;
        *eq = 0; char *k = line, *v = eq + 1;
        while (*k == ' ') k++;
        for (char *e = k + strlen(k); e > k && e[-1] == ' '; ) *--e = 0;
        while (*v == ' ') v++;
        if (!strcmp(k, "best_run")) S.best_run = atol(v);
        else if (!strcmp(k, "games_played")) S.games_played = atol(v);
        else if (!strncmp(k, "best_level", 10)) { int l = atoi(k + 10) - 1; if (l >= 0 && l < 7) S.best_level[l] = atol(v); }
        else if (!strcmp(k, "achievement")) {
            for (char *e = v + strlen(v); e > v && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '); ) *--e = 0;
            for (int i = 0; i < ACH_COUNT; i++) if (!strcmp(v, achievement_info[i].id)) S.unlocked[i] = 1;
        } else if (!strcmp(k, "hiscores")) {
            u8 t[HS_LEN]; int n = 0;
            for (char *p = v; n < HS_LEN && p[0] && p[1]; p += 2) { unsigned b; if (sscanf(p, "%2x", &b) != 1) break; t[n++] = (u8)b; }
            if (n == HS_LEN && hs_valid(t)) { memcpy(hs_saved, t, HS_LEN); hs_have = 1; }
        }
    }
    fclose(f);
#ifdef FLIMBO_RL_ACH
    rl_ach_save_loaded();                          /* what the save already had counts, but as earlier */
    for (int i = 0; i < ACH_COUNT; i++) if (S.unlocked[i]) rl_ach_event_earlier(achievement_info[i].id);
#endif
}

void session_after_boot(void) {
    if (S.save_hiscores && hs_have) memcpy(&M.ram[HS], hs_saved, HS_LEN);
}

int session_save(void) {
    if (!save_path[0]) return -1;
    FILE *f = fopen(save_path, "w");
    if (!f) return -1;
    fprintf(f, "# Flimbo's Quest - records, achievements and high scores. Delete to start afresh.\n");
    char t[32];
    if (S.best_run) { session_format_time(S.best_run, t, sizeof t); fprintf(f, "best_run = %ld   # %s\n", S.best_run, t); }
    for (int l = 0; l < 7; l++) if (S.best_level[l]) { session_format_time(S.best_level[l], t, sizeof t); fprintf(f, "best_level%d = %ld   # %s\n", l + 1, S.best_level[l], t); }
    if (S.games_played) fprintf(f, "games_played = %ld\n", S.games_played);
    for (int i = 0; i < ACH_COUNT; i++) if (S.unlocked[i]) fprintf(f, "achievement = %s\n", achievement_info[i].id);
    if (hs_have) { fprintf(f, "hiscores = "); for (int i = 0; i < HS_LEN; i++) fprintf(f, "%02x", hs_saved[i]); fprintf(f, "\n"); }
    fclose(f);
    return 0;
}

#ifdef FLIMBO_RL_ACH
/* RecompLauncher: the "now playing" line, sent when it changes */
static void rl_presence(void) {
    char p[64];
    if (S.running) {
        int lv = M.ram[0x998C], need = M.ram[0x7401 + (lv & 7)];
        snprintf(p, sizeof p, "Level %d of 7, code %d/%d", lv + 1, M.ram[0x276F], need);
    } else if (S.finished) snprintf(p, sizeof p, "Saved Pearly!");
    else snprintf(p, sizeof p, "On the title screen");
    rl_ach_presence(p);
}
#endif

void session_frame(void) {
    frame_counter++;
    if (level_start_pending && S.running) {        /* the level in memory is the one the game says ($998C) */
        level_start_pending = 0;
        if (M.ram[0x998C] < 7) S.level = M.ram[0x998C];
        checkpoint_take(S.level, S.run_frames, S.level_start, S.cheated);
    }
#ifdef FLIMBO_RL_ACH
    rl_ach_frame();
    if (frame_counter % 50 == 0) rl_presence();
    { static int told; if (lives_cheat && S.running && !told) { rl_ach_casual("cheats"); told = 1; } }
#endif
    if (lives_cheat && S.running) S.cheated = 1;
    if (S.running && tape_level_modded && !S.cheated) session_mark_this_game();   /* a custom level: like unlimited lives */
    if (S.running && hint_used_this_level && !hint_seen_game) {
        hint_seen_game = 1;
        if (!S.cheated && S.achievements) toast("HINT USED: NO ACHIEVEMENTS THIS GAME");
        S.cheated = 1;
#ifdef FLIMBO_RL_ACH
        rl_ach_casual("hint");
#endif
    }
    if (S.running) S.run_frames++;
    if (S.toast_frames > 0) S.toast_frames--;
    if (S.running) {
        long money = bcd3(0x02AB);
        if (extras_on_now) extras_used = 1;
        if (prev_money_valid && money < prev_money) { unlock(ACH_SHOPPER); spent_game += prev_money - money; last_spend_frame = frame_counter;
            if (spent_game >= 5000) unlock(ACH_BIG_SPENDER); }
        if (prev_money_valid && money > prev_money) { gained_level += money - prev_money; if (gained_level >= 1000) unlock(ACH_RICH_PICKINGS); }
        prev_money = money; prev_money_valid = 1;
        /* letters: one that comes right after money was spent was bought; otherwise it was found in a scroll */
        int letters = M.ram[0x276F];
        if (game_letters_prev >= 0 && letters > game_letters_prev) {
            if (frame_counter - last_spend_frame < 100) { bought_letter_level = bought_letter_game = 1; }
            else if (S.run_frames - S.level_start < (long)(60 * SESSION_FPS)) unlock(ACH_SHARP_EYES);
        }
        game_letters_prev = letters;
        /* the game's countdown ($25 minutes, $24 seconds, BCD) while the level is on screen */
        int shown = widescreen_level_on_screen();
        if (shown) { u8 mi = M.ram[0x25], se = M.ram[0x24]; last_timer_secs = ((mi >> 4) * 10 + (mi & 15)) * 60 + (se >> 4) * 10 + (se & 15); }
        { time_t now = time(NULL); struct tm *lt = localtime(&now); if (lt && lt->tm_hour < 4) unlock(ACH_NIGHT_OWL); }
        if (money >= 10000) unlock(ACH_SAVINGS);
        if (bcd3(0x02A8) >= 100000) unlock(ACH_HIGH_ROLLER);
    }
    /* keep the high-score table: save it when it has changed and is complete (not while a name is typed) */
    if (S.save_hiscores && frame_counter % 100 == 0 && !S.running && hs_valid(&M.ram[HS]) &&
        (!hs_have || memcmp(hs_saved, &M.ram[HS], HS_LEN))) {
        if (hs_have || frame_counter > 500) { memcpy(hs_saved, &M.ram[HS], HS_LEN); hs_have = 1; session_save(); }
    }
}

/* ---- drawing: the top border above the playfield (raster 16-50) is free in both 4:3 and 16:9 ---- */
void session_draw(uint8_t *fb, int pitch, int w, int h, int x0) {
    if (!S.running && !S.finished && S.toast_frames <= 0) return;
    const int y1 = 12, y2 = 24, sh = 11;
    char t[64];
    int level_shown = S.running && widescreen_level_on_screen();
    if (S.show_timer && (S.running || S.finished)) {
        session_format_time(S.run_frames, t, sizeof t);
        font_draw(fb, pitch, w, h, x0 + 36, y1, t, S.finished ? 7 : 1, sh);
        if (S.running) {
            char lt[24], l[40]; session_format_time(S.run_frames - S.level_start, lt, sizeof lt);
            snprintf(l, sizeof l, "L%d %s", S.level + 1, lt);
            font_draw(fb, pitch, w, h, x0 + 36, y2, l, 15, sh);
        } else if (S.finished && S.best_run) {
            char bt[24], b[40]; session_format_time(S.best_run, bt, sizeof bt); snprintf(b, sizeof b, "BEST %s", bt);
            font_draw(fb, pitch, w, h, x0 + 36, y2, b, 15, sh);
        }
    }
    if (S.show_progress && level_shown) {
        /* progress bar: where the camera is in the level (0..360 columns) */
        int cam = M.ram[0x0F] | (M.ram[0x10] << 8), bx = x0 + 136, bw = 112, by = y1 + 2;
        if (cam > 360) cam = 360;
        for (int x = bx; x < bx + bw; x++) { fb[by * pitch + x] = 12; fb[(by + 2) * pitch + x] = 12; }
        fb[(by + 1) * pitch + bx] = 12; fb[(by + 1) * pitch + bx + bw - 1] = 12;
        int mx = bx + cam * (bw - 4) / 360;
        for (int y = by - 2; y <= by + 4; y++) for (int x = mx; x < mx + 4; x++) if (y >= 0 && y < h) fb[y * pitch + x] = 14;
        int need = M.ram[(u16)(0x7401 + (M.ram[0x998C] & 7))], got = M.ram[0x276F];
        snprintf(t, sizeof t, "CODE %d/%d", got, need);
        font_draw(fb, pitch, w, h, x0 + 348 - font_text_width(t), y1, t, got >= need ? 13 : 7, sh);
    }
    if (S.toast_frames > 0 && (S.toast_frames & 8 || S.toast_frames < 150)) {
        int tw = font_text_width(S.toast);
        font_draw(fb, pitch, w, h, x0 + 192 - tw / 2, y2, S.toast, 13, sh);
    }
}
