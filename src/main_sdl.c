/* Flimbo's Quest - native port, SDL2 front end.
 *
 * First run: looks for flimbo_assets.bin next to the executable; if missing and a D64 is given
 * on the command line (or dropped onto the exe / window), extracts it (see README).
 *
 * Keys: F11 = fullscreen, F10 = toggle 6581/8580 SID, F9 = widescreen on/off, Alt+Enter = fullscreen. Controls: see input.h.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include "c64/machine.h"
#include "c64/vic.h"
#include "mods/mods.h"
#include "game/checkpoint.h"
#include "game/game.h"
#include "game/hostio.h"
#include "input.h"
#include "audio/resid_shim.h"
#include "assets/tape.h"
#include "game/recomp.h"
#include "settings.h"
#include "game/widescreen.h"
#include "game/session.h"
#include "game/hint.h"
#include "frontend/menu.h"
#include "hud/font.h"
#include "frontend/icon_data.h"

void platform_input_open(void);
void platform_input_configure(const Settings *s, char *warn, int warnlen);
void platform_input_event(const SDL_Event *e);
void platform_input_poll(int to_game);
const InputDevice *platform_input_last(void);
const char *platform_confirm_label(void);

#define SAMPLE_RATE 48000
#define MAX_SIDW 8192

static GameAssets A;
static TapeAssets TA;
static int tape_build;
static struct { uint64_t cyc; u8 reg, val; } sidw[MAX_SIDW];
static int nsidw;
static ResidShim *sid;
static int sid_model = 6581;

static void on_sid_write(u8 reg, u8 val, uint64_t cyc) {
    if (nsidw < MAX_SIDW) { sidw[nsidw].cyc = cyc; sidw[nsidw].reg = reg; sidw[nsidw].val = val; nsidw++; }
}
static void on_trap(const char *why, u16 pc) {
    char msg[160]; snprintf(msg, sizeof msg, "Emulation trap: %s at $%04X", why, pc);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Flimbo's Quest", msg, NULL);
}

static int ends_with(const char *s, const char *e) { size_t n = strlen(s), m = strlen(e); return n >= m && !SDL_strcasecmp(s + n - m, e); }
/* first-run extraction plays the whole cassette through the emulator (about a minute): show progress */
static SDL_Window *win; static SDL_Renderer *ren;
/* bottom-right corner of the progress screen */
static void dedication(void) {
    static const char *text = "FOR MY FRIEND RICHARD FLANAGAN";
    static uint8_t px[5][200]; memset(px, 0, sizeof px);   /* small print, as on the loading screen */
    int w = font_small_width(text), x0 = 360 - 6 - w, y0 = VIC_FB_H - 6 - 5;
    font_draw_small(&px[0][0], 200, 200, 5, 0, 0, text, 1);
    SDL_SetRenderDrawColor(ren, 0x78, 0x69, 0xC4, 255);   /* C64 light blue */
    for (int gy = 0; gy < 5; gy++) for (int gx = 0; gx < w; gx++)
        if (px[gy][gx]) { SDL_Rect p = { x0 + gx, y0 + gy, 1, 1 }; SDL_RenderFillRect(ren, &p); }
}
static void progress(const char *what, int pct) {
    char t[128]; snprintf(t, sizeof t, "Flimbo's Quest - reading your cassette (first run only): %s %d%%", what, pct);
    SDL_SetWindowTitle(win, t);
    SDL_PumpEvents();
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren);
    SDL_Rect frame = { 40, VIC_FB_H / 2 - 8, 280, 16 }, bar = { 42, VIC_FB_H / 2 - 6, 276 * pct / 100, 12 };
    SDL_SetRenderDrawColor(ren, 0x6C, 0x5E, 0xB5, 255); SDL_RenderFillRect(ren, &frame);   /* C64 light blue on black */
    SDL_SetRenderDrawColor(ren, 0x35, 0x28, 0x79, 255); SDL_RenderFillRect(ren, &bar);
    dedication();
    SDL_RenderPresent(ren);
}

/* Game data: flimbo_tape.bin (original cassette, preferred) or flimbo_assets.bin (disk image).
 * First run: pass the two .tap files (side A, side B) or a .d64, or drag them onto the exe. */
/* the .tap files in a folder (the program's own folder: no need to drag files onto it) */
#ifdef _WIN32
#include <windows.h>
static int list_taps(const char *dir, char out[][1024], int max) {
    char pat[1100]; snprintf(pat, sizeof pat, "%s*.tap", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int n = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n < max) snprintf(out[n++], 1024, "%s%s", dir, fd.cFileName); } while (FindNextFileA(h, &fd));
    FindClose(h); return n;
}
#else
#include <dirent.h>
static int list_taps(const char *dir, char out[][1024], int max) {
    DIR *d = opendir(dir); struct dirent *e; int n = 0;
    if (!d) return 0;
    while ((e = readdir(d)) && n < max) if (ends_with(e->d_name, ".tap")) snprintf(out[n++], 1024, "%s%s", dir, e->d_name);
    closedir(d); return n;
}
#endif

/* find side A among the .tap files, then the side B that goes with it; returns 0 and fills TA */
static int extract_from_folder(const char *dir, char *err, int errlen) {
    static char taps[16][1024]; int n = list_taps(dir, taps, 16);
    for (int a = 0; a < n; a++) {
        if (!tape_is_side_a(taps[a])) continue;
        for (int b = 0; b < n; b++) if (b != a && !tape_is_side_a(taps[b]))
            if (!tape_extract(taps[a], taps[b], &TA, progress, err, errlen)) return 0;
    }
    if (n && !err[0]) snprintf(err, (size_t)errlen, "the .tap files there are not the Flimbo's Quest cassette");
    return 1;
}

static void make_dir(const char *p) {
#ifdef _WIN32
    _mkdir(p);
#else
    mkdir(p, 0755);
#endif
}

/* RecompLauncher's one-time setup step: --prepare --data DIR side_a.tap side_b.tap
 * reads the cassette into DIR without opening a window, reporting "progress <0..1> <text>" lines;
 * a tape that is not right is reported as "wrong-input <id> <reason>" with a non-zero exit */
static void prepare_progress(const char *what, int pct) {
    printf("progress %.2f Reading your cassette: %s\n", pct / 100.0, what); fflush(stdout);
}
static int prepare(const char *data, int argc, char **argv) {
    char tpath[1024], lpath[1024], err[256] = "", err2[256] = "";
    snprintf(tpath, sizeof tpath, "%sflimbo_tape.bin", data);
    snprintf(lpath, sizeof lpath, "%sflimbo_loader.bin", data);
    const char *taps[2] = {0}; int nt = 0;
    for (int i = 1; i < argc; i++) if (ends_with(argv[i], ".tap") && nt < 2) taps[nt++] = argv[i];
    if (nt < 2) {
        printf("wrong-input %s both sides of the cassette are needed (two .tap files)\n", nt ? "side_b" : "side_a");
        return 3;
    }
    if (!tape_assets_load(tpath, &TA) && (tape_loader_load(lpath), tape_loader_valid)) {
        printf("progress 1 Already built\n"); return 0;
    }
    printf("progress 0 Reading your cassette\n"); fflush(stdout);
    if (tape_extract(taps[0], taps[1], &TA, prepare_progress, err, sizeof err) &&
        tape_extract(taps[1], taps[0], &TA, prepare_progress, err2, sizeof err2)) {   /* either order */
        /* "side A: ..." is about the first file; anything later is about the level data on side B */
        const char *bad = strstr(err, taps[0]) ? "side_a" : strstr(err, taps[1]) ? "side_b"
                        : !strncmp(err, "side A", 6) ? "side_a" : "side_b";
        printf("wrong-input %s %s\n", bad, err);
        return 3;
    }
    if (tape_assets_save(tpath, &TA) || tape_loader_save(lpath)) { printf("could not write to %s\n", data); return 4; }
    printf("progress 1 Ready to play\n");
    return 0;
}

static int load_or_extract(const char *base, const char *data, int argc, char **argv) {
    char tpath[1024], dpath[1024], err[256];
    snprintf(tpath, sizeof tpath, "%sflimbo_tape.bin", data);
    snprintf(dpath, sizeof dpath, "%sflimbo_assets.bin", data);
    char lpath[1024]; snprintf(lpath, sizeof lpath, "%sflimbo_loader.bin", data);
    const char *taps[2] = {0}; const char *d64 = NULL; int nt = 0;
    const char *gdir = NULL;   /* --game <folder>: a folder holding both .tap files (--game <file.tap> works too) */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--game") && i + 1 < argc && !ends_with(argv[i + 1], ".tap") && !ends_with(argv[i + 1], ".d64")) { gdir = argv[++i]; continue; }
        if (ends_with(argv[i], ".tap") && nt < 2) taps[nt++] = argv[i]; else if (ends_with(argv[i], ".d64")) d64 = argv[i];
    }
    if (gdir && nt < 2) {
        static char gd[1024]; size_t L = strlen(gdir);
        snprintf(gd, sizeof gd, "%s%s", gdir, (L && (gdir[L-1] == '/' || gdir[L-1] == '\\')) ? "" : "/");
        if (!tape_assets_load(tpath, &TA) && (tape_loader_load(lpath), tape_loader_valid)) { tape_build = 1; return 0; }
        err[0] = 0;
        if (!extract_from_folder(gd, err, sizeof err)) { tape_assets_save(tpath, &TA); tape_loader_save(lpath); tape_build = 1; return 0; }
        char msg[1400]; snprintf(msg, sizeof msg, "Could not find both sides of the cassette (.tap files) in:\n%s\n\n%s", gdir, err[0] ? err : "No .tap files were found there.");
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Flimbo's Quest", msg, win); return 1;
    }
    if (nt == 2 && !tape_assets_load(tpath, &TA) && (tape_loader_load(lpath), tape_loader_valid)) {
        tape_build = 1; return 0;   /* read on an earlier start (a launcher passes the tapes every time) */
    }
    if (nt == 2) {
        if (tape_extract(taps[0], taps[1], &TA, progress, err, sizeof err) &&
            tape_extract(taps[1], taps[0], &TA, progress, err, sizeof err)) {   /* either order */
            char msg[400]; snprintf(msg, sizeof msg, "Could not read the cassette images:\n%s", err);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Flimbo's Quest", msg, win); return 1;
        }
        tape_assets_save(tpath, &TA); tape_loader_save(lpath); tape_build = 1; return 0;
    }
    int have = !tape_assets_load(tpath, &TA);
    if (have) tape_loader_load(lpath);
    /* not read yet, or read by an older version without the loading screen: look for the cassette images
     * next to the program */
    if (!have || !tape_loader_valid) {
        err[0] = 0;
        if (!extract_from_folder(base, err, sizeof err)) { tape_assets_save(tpath, &TA); tape_loader_save(lpath); tape_build = 1; return 0; }
    }
    if (have) { tape_build = 1; return 0; }
    if (!assets_load(dpath, &A)) return 0;
    if (d64 && !assets_extract_d64(d64, &A, err, sizeof err)) { assets_save(dpath, &A); return 0; }
    {   /* nothing to start from: say exactly what is needed and where */
        static char taps[16][1024]; int ntap = list_taps(base, taps, 16);
        char msg[2600];
        snprintf(msg, sizeof msg,
            "Flimbo's Quest needs your own copy of the original 1990 System 3 cassette.\n\n"
            "WHAT TO DO\n"
            "1. Get the two tape image files of the cassette (.tap files): one for side A and one for side B.\n"
            "   The file names do not matter.\n"
            "2. Put both .tap files in this folder:\n\n   %s\n\n"
            "3. Start Flimbo's Quest again. The first start reads the tapes (about a minute);\n"
            "   after that the game starts straight away.\n\n"
            "%s%s%s"
            "This program contains no game data, so it cannot run without them.\n"
            "Details and the checksums of known good files: README.md",
            base,
            ntap ? "Found .tap files here, but they could not be used:\n   " : "No .tap files were found in that folder.\n\n",
            ntap ? (err[0] ? err : "they are not both sides of the Flimbo's Quest cassette") : "",
            ntap ? "\n\n" : "");
        fputs(msg, stderr); fputs("\n", stderr);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Flimbo's Quest - game files needed", msg, win);
    }
    return 1;
}

int main(int argc, char **argv) {
    char *base = SDL_GetBasePath(); if (!base) base = SDL_strdup("./");
    {   /* inside an AppImage the program's folder is a read-only mount: use the folder the AppImage is in */
        const char *ai = getenv("APPIMAGE"); const char *sl = ai ? strrchr(ai, '/') : NULL;
        if (sl) { size_t l = (size_t)(sl - ai) + 1; char *b = SDL_malloc(l + 1); memcpy(b, ai, l); b[l] = 0; SDL_free(base); base = b; }
        else if (getenv("APPDIR")) {   /* the same folder unpacked (started through its AppRun): use its top */
            const char *ad = getenv("APPDIR"); size_t l = strlen(ad); char *b = SDL_malloc(l + 2);
            memcpy(b, ad, l); b[l] = '/'; b[l + 1] = 0; SDL_free(base); base = b;
        }
    }
    /* where settings, saves and the prepared game data go: --data DIR, else RecompLauncher's data folder,
     * else next to the program (portable) */
    static char data[1024]; const char *dd = getenv("RECOMPLAUNCHER_DATA");
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--data")) dd = argv[i + 1];
    if (dd && *dd) {
        size_t l = strlen(dd); int sep = dd[l - 1] == '/' || dd[l - 1] == '\\';
        snprintf(data, sizeof data, "%s%s", dd, sep ? "" : "/");
        make_dir(data);
    } else snprintf(data, sizeof data, "%s", base);
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--prepare")) { int rc = prepare(data, argc, argv); fflush(stdout); return rc; }   /* no window */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    static Settings cfg; char ini[1024]; int bad = 0;
    settings_default(&cfg);
    snprintf(ini, sizeof ini, "%sflimbo.ini", data);
    if (settings_load(ini, &cfg, &bad) < 0) settings_save_default(ini);
    sid_model = cfg.sid_model;
    S.show_timer = cfg.show_timer; S.show_progress = cfg.show_progress; S.achievements = cfg.achievements; S.save_hiscores = cfg.save_hiscores;
    hint_opt.enabled = cfg.hint; hint_opt.delay_seconds = cfg.hint_delay;
    {   /* custom levels: <data>/mods/<any folder>/level3.lv etc. (made with the original level editor) */
        char md[1024], how[1100]; snprintf(md, sizeof md, "%smods", data); make_dir(md);
        snprintf(how, sizeof how, "%s/HOW TO ADD LEVELS.txt", md);
        FILE *hf = fopen(how, "r");
        if (hf) fclose(hf);
        else if ((hf = fopen(how, "w"))) {
            fputs("Custom levels for Flimbo's Quest\n"
                  "================================\n\n"
                  "Put each mod in its own folder here, for example:\n\n"
                  "    mods/My Castle/level3.lv\n"
                  "    mods/My Castle/level3.ch\n"
                  "    mods/My Castle/level3.co\n\n"
                  "These are the three files the original Flimbo's Quest level editor saves (LV>, CH> and CO>),\n"
                  "renamed: levelN.lv is the map, background and colours; levelN.ch the tiles; levelN.co the tile\n"
                  "colours and where you can stand. N is the level it replaces, 1 to 7. A mod can replace any of\n"
                  "the three; the rest of that level, with its creatures and items, stays the original's.\n\n"
                  "Folders are read in name order, so a later folder wins. Remove a folder to turn its mod off.\n"
                  "A game played on a custom level earns no achievements and goes on no leaderboard.\n\n"
                  "The editor: https://github.com/lvanderdonk/FlimboLevelEditor\n", hf);
            fclose(hf);
        }
        int n = mods_scan(md, NULL);
        if (n) fprintf(stderr, "mods: custom versions of %d level%s\n", n, n == 1 ? "" : "s");
    }
    char savep[1024]; snprintf(savep, sizeof savep, "%sflimbo_save.txt", data);
    /* save and continue: the start of the level you were on, written by SAVE AND QUIT */
    char contp[1024]; snprintf(contp, sizeof contp, "%sflimbo_continue.bin", data);
    int asked_continue = 0, was_running = 0;
    session_init(savep);

    /* the window: the scale asked for, but no bigger than the screen (the Steam Deck's is 1280x800, and 3x is
     * 816 high); on a Steam Deck, or in its game mode (gamescope), start fullscreen */
    int win_scale = cfg.scale, wbase = cfg.widescreen ? 480 : 360;
    SDL_Rect usable;
    if (!SDL_GetDisplayUsableBounds(0, &usable))
        while (win_scale > 1 && (wbase * win_scale > usable.w || VIC_FB_H * win_scale > usable.h)) win_scale--;
    const char *deck = getenv("SteamDeck"), *steamos = getenv("SteamOS");
    if ((deck && deck[0] == '1') || (steamos && steamos[0] == '1') || getenv("GAMESCOPE_WAYLAND_DISPLAY")) cfg.fullscreen = 1;
    win = SDL_CreateWindow("Flimbo's Quest", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           wbase * win_scale, VIC_FB_H * win_scale,
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (win) {   /* window icon (the .exe icon is set by flimbo.rc on Windows) */
        SDL_Surface *ic = SDL_CreateRGBSurfaceWithFormatFrom((void *)flimbo_icon_rgba, 64, 64, 32, 64 * 4, SDL_PIXELFORMAT_RGBA32);
        if (ic) { SDL_SetWindowIcon(win, ic); SDL_FreeSurface(ic); }
    }
    if (win) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (win && !ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);   /* no GPU driver: still playable */
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, VIC_WFB_W, VIC_FB_H) : NULL;
    SDL_Texture *crt_tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, VIC_WFB_W, VIC_FB_H * 3) : NULL;
    if (crt_tex) SDL_SetTextureScaleMode(crt_tex, SDL_ScaleModeLinear);   /* the soft part of the CRT look */
    if (!tex) {
        char msg[300]; snprintf(msg, sizeof msg, "Could not open a window: %s", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Flimbo's Quest", msg, NULL); return 1;
    }
    /* PAL C64 pixels are slightly narrow (aspect ~0.936): 384 px wide shows as ~360 square px,
     * the 512 px widescreen picture as ~480 (16:9 at 272 lines). */
    widescreen_set(cfg.widescreen);
    SDL_RenderSetLogicalSize(ren, cfg.widescreen ? 480 : 360, VIC_FB_H);
    SDL_RenderSetIntegerScale(ren, cfg.integer_scale ? SDL_TRUE : SDL_FALSE);
    if (load_or_extract(base, data, argc, argv)) return 2;   /* exit code 2: game files missing (see recomplauncher.json) */
    SDL_SetWindowTitle(win, "Flimbo's Quest");

    SDL_AudioSpec want = {0}, have = {0};
    int have_audio = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;   /* no sound device: the game still runs (timer pacing) */
    want.freq = SAMPLE_RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
    SDL_AudioDeviceID dev = have_audio ? SDL_OpenAudioDevice(NULL, 0, &want, &have, 0) : 0;
    sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
    if (dev) SDL_PauseAudioDevice(dev, 0);

    platform_input_open();
    {   /* report flimbo.ini problems once, without stopping the game */
        static char warn[2048]; platform_input_configure(&cfg, warn, sizeof warn);
        if (bad) { size_t l = strlen(warn); snprintf(warn + l, sizeof warn - l, "%d line(s) not understood.\n", bad); }
        if (warn[0]) { fputs(warn, stderr); char msg[2300]; snprintf(msg, sizeof msg, "Some settings in flimbo.ini were ignored:\n\n%s", warn);
                       SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Flimbo's Quest", msg, win); }
    }
    hostio_install();
    int intro = tape_build && cfg.intro && tape_loader_valid;
    if (tape_build) { game_boot_tape(&TA); recomp_install(); } else game_boot(&A);
    session_after_boot();
    if (intro) {   /* the cassette's loading screen: the loader keeps waiting for the tape, its music keeps playing */
        M = tape_loader_snapshot; machine_tape_insert(NULL, 0, 0); machine_tape_play(0); machine_hooks_off = 1;
    }
    vic_reset();
    machine_interp_instr = 0;   /* count from game start (first-run extraction is emulated) */
    H.end_of_line = vic_end_of_line; H.sid_write = on_sid_write; H.trap = on_trap;

    static int16_t abuf[SAMPLE_RATE / 25];
    uint64_t frame_start_cycle = M.cycles;   /* SID writes are timed against this */
    /* pacing without an audio device: 50.12 Hz from the performance counter */
    double frame_ticks = (double)SDL_GetPerformanceFrequency() * PAL_CYCLES_PER_FRAME / PAL_CPU_HZ, next_tick = (double)SDL_GetPerformanceCounter();
    /* automated smoke test: FLIMBO_SMOKE_FRAMES=n runs n frames and exits (FLIMBO_SMOKE_SHOT=file.ppm saves the last frame) */
    const char *smoke = SDL_getenv("FLIMBO_SMOKE_FRAMES"); long smoke_frames = smoke ? atol(smoke) : 0, frames_run = 0;
    const char *smk2 = SDL_getenv("FLIMBO_SMOKE_START"); long smoke_start = smk2 ? atol(smk2) : 0;   /* test: 'press' start at this frame */
    int running = 1;
    static Menu menu; static uint8_t shown[VIC_FB_H][VIC_WFB_W];
    static Uint32 argb[VIC_FB_H * 3][VIC_WFB_W];
    int menu_was_held = 0;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            platform_input_event(&e);
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                SDL_Keycode k = e.key.keysym.sym;
                if (tape_build && !intro && !S.running && !menu.open) {   /* title screen */
                    static const unsigned char seq[5] = { 0x4E, 0x41, 0x4B, 0x5A, 0x5C };
                    static int at;
                    at = (k < 128 && ((unsigned)k ^ 0x2F) == seq[at]) ? at + 1 : ((k < 128 && ((unsigned)k ^ 0x2F) == seq[0]) ? 1 : 0);
                    if (at == 5) { at = 0; menu_open_page(&menu, 2); menu.prev = *platform_input_last(); }
                }
                if (tape_build && !intro && S.running && !menu.open) {
                    static const unsigned char seq[3] = { 0x4D, 0x49, 0x48 };
                    static int at;
                    at = (k < 128 && ((unsigned)k ^ 0x2F) == seq[at]) ? at + 1 : ((k < 128 && ((unsigned)k ^ 0x2F) == seq[0]) ? 1 : 0);
                    if (at == 3) { at = 0; M.ram[0x3F] |= 0x02; session_mark_this_game(); }
                }
                if (k == SDLK_F11 || (k == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                    cfg.fullscreen = !cfg.fullscreen;
                    SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                }
                if (k == SDLK_F9) {   /* widescreen on/off */
                    cfg.widescreen = cfg.widescreen == WS_FULL ? WS_OFF : WS_FULL;
                    widescreen_set(cfg.widescreen);
                    SDL_RenderSetLogicalSize(ren, widescreen_mode() ? 480 : 360, VIC_FB_H);
                }
                if (k == SDLK_F12) {   /* problem report: the whole machine and the picture, for the developer to load */
                    char sp[1100]; time_t now = time(NULL); struct tm *lt = localtime(&now);
                    snprintf(sp, sizeof sp, "%sflimbo_report_%04d%02d%02d_%02d%02d%02d.bin", data, lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday, lt->tm_hour, lt->tm_min, lt->tm_sec);
                    FILE *f = fopen(sp, "wb");
                    if (f) {
                        uint32_t sz = sizeof M, ver = 1;
                        fwrite("FLIMBOSN", 1, 8, f); fwrite(&ver, 4, 1, f); fwrite(&sz, 4, 1, f); fwrite(&M, sizeof M, 1, f);
                        fwrite(&cfg, sizeof cfg, 1, f); fwrite(shown, sizeof shown, 1, f);
                        { char vtag[24] = {0}; snprintf(vtag, sizeof vtag, "FLIMBOV:%s", FLIMBO_VERSION); fwrite(vtag, 1, sizeof vtag, f); }   /* which version made it */
                        fclose(f);
                        char msg[1300]; snprintf(msg, sizeof msg, "Saved a problem report:\n%s\n\nPlease send this file to the developer.", sp);
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Flimbo's Quest", msg, win);
                    }
                }
                if (k == SDLK_F10) { sid_model = cfg.sid_model = sid_model == 6581 ? 8580 : 6581; resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                    for (int r = 0; r < 25; r++) resid_write(sid, (u8)r, M.sid[r]); }
            }
            if (e.type == SDL_DROPFILE) SDL_free(e.drop.file);
        }
        platform_input_poll(!menu.open && !intro);
        const InputDevice *in = platform_input_last();
        if (intro && !menu.open) {   /* any of confirm / jump / shoot starts the game */
            static int was = 1;
            int now = in->btn_confirm || in->btn_jump || in->btn_shoot || (smoke_start && frames_run == smoke_start);
            if (now && !was) {
                intro = 0; machine_hooks_off = 0;
                game_boot_tape(&TA); recomp_install(); session_after_boot();
                vic_reset(); frame_start_cycle = M.cycles;
                resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                for (int r = 0; r < 25; r++) resid_write(sid, (u8)r, M.sid[r]);
            }
            was = now;
        }
        if (tape_build && !intro && !S.running && !menu.open && !asked_continue) {   /* first time at the title: a save? */
            asked_continue = 1;
            int lv = checkpoint_peek(contp);
            if (lv >= 0) { menu_open_page(&menu, 3); menu.info = lv; menu.prev = *in; }
        }
        if (!menu.open && in->btn_menu && !menu_was_held) { menu_open(&menu); menu.prev = *in; }
        else if (menu.open) {
            int r = menu_update(&menu, &cfg, in);
            if (r & MENU_CHANGED) {   /* apply at once */
                if (widescreen_mode() != cfg.widescreen) { widescreen_set(cfg.widescreen); SDL_RenderSetLogicalSize(ren, cfg.widescreen ? 480 : 360, VIC_FB_H); }
                SDL_RenderSetIntegerScale(ren, cfg.integer_scale ? SDL_TRUE : SDL_FALSE);
                SDL_SetWindowFullscreen(win, cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                if (cfg.sid_model != sid_model) { sid_model = cfg.sid_model; resid_destroy(sid); sid = resid_create(PAL_CPU_HZ, SAMPLE_RATE, sid_model);
                    for (int rr = 0; rr < 25; rr++) resid_write(sid, (u8)rr, M.sid[rr]); }
                S.show_timer = cfg.show_timer; S.show_progress = cfg.show_progress;
                hint_opt.enabled = cfg.hint; hint_opt.delay_seconds = cfg.hint_delay;
            }
            if (r & MENU_RESET) {
                if (tape_build) { game_boot_tape(&TA); recomp_install(); } else game_boot(&A);
                session_after_boot(); S.running = 0; S.finished = 0; hint_reset();
                intro = 0; machine_hooks_off = 0;
                vic_reset(); frame_start_cycle = M.cycles;
            }
            if ((r & MENU_PICKED) && menu.page == 3) {       /* the saved game: continue it, or start afresh */
                CheckpointInfo ci;
                if (menu.picked == 1 && !checkpoint_restore(contp, &ci)) {
                    intro = 0; machine_hooks_off = 0; hint_reset();
                    for (int rr = 0; rr < 25; rr++) resid_write(sid, (u8)rr, M.sid[rr]);
                    vic_reset(); frame_start_cycle = M.cycles;
                    session_continue(&ci); was_running = 1;
                } else if (menu.picked == 1) {
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Flimbo's Quest", "The saved game could not be read.", win);
                } else checkpoint_delete(contp);
            } else if ((r & MENU_PICKED) && tape_build) {   /* start the next game further on */
                game_boot_tape(&TA); recomp_install(); session_after_boot(); S.running = 0; S.finished = 0; hint_reset();
                if (menu.picked > 1) { M.ram[0x02A7] = (u8)(menu.picked - 1); tape_next_start_file = menu.picked - 1; session_mark_next_game(); }
                vic_reset(); frame_start_cycle = M.cycles;
            }
            if (r & MENU_SAVE_QUIT) {
                char msg[1300];
                if (!checkpoint_write(contp)) running = 0;
                else { snprintf(msg, sizeof msg, "Could not save the game to:\n%s", contp);
                       SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Flimbo's Quest", msg, win); }
            }
            if (r & MENU_QUIT) running = 0;
            if (r & (MENU_CLOSED | MENU_QUIT)) settings_save(ini, &cfg);
        }
        menu_was_held = in->btn_menu;

        int na = 0;
        if (!menu.open) {
            nsidw = 0;
            widescreen_frame();
            if (tape_build && !intro) {
                M.ram[0x7F] = cfg.unlimited_lives ? 1 : 0;
                /* time limit off: the clock counts a second each time zero page $2A runs out ($2898); keep it full */
                if (cfg.stop_clock) M.ram[0x2A] = 0x30;
                session_set_unlimited_lives(cfg.unlimited_lives || cfg.stop_clock);
            }
            session_set_extras_on(cfg.widescreen != WS_OFF || cfg.hint);
            hostio_frame_fixes();   /* repairs a stuck state of the original (invisible enemies), see hostio.c */
            hostio_door_guard_begin();
            int frame_ok = machine_run_frame() >= 0;
            hostio_door_guard_end();
            if (!frame_ok) break;
            session_frame();
            hint_frame();
            if (was_running && !S.running && S.continued) checkpoint_delete(contp);   /* a continued game has ended */
            was_running = S.running;

            /* audio: replay this frame's SID writes at their cycle positions */
            uint64_t t = frame_start_cycle;
            for (int i = 0; i < nsidw; i++) {
                int dc = (int)(sidw[i].cyc - t);
                if (dc > 0) na += resid_clock(sid, dc, abuf + na, (int)(sizeof abuf / 2) - na);
                resid_write(sid, sidw[i].reg, sidw[i].val); t = sidw[i].cyc;
            }
            if (M.cycles > t) na += resid_clock(sid, (int)(M.cycles - t), abuf + na, (int)(sizeof abuf / 2) - na);
            frame_start_cycle = M.cycles;
            if (cfg.volume < 100) for (int i = 0; i < na; i++) abuf[i] = (int16_t)(abuf[i] * cfg.volume / 100);
        } else {
            na = SAMPLE_RATE / 50; memset(abuf, 0, (size_t)na * 2);   /* silence keeps the pacing steady */
        }
        if (dev) SDL_QueueAudio(dev, abuf, (Uint32)na * 2);

        /* video: the emulated picture, then the port's extras on top (never in the C64's own picture) */
        int w = vic_wide ? VIC_WFB_W : VIC_FB_W, x0 = vic_wide ? VIC_WIDE_EXT : 0;
        for (int y = 0; y < VIC_FB_H; y++) memcpy(shown[y], vic_wide ? vic_wfb[y] : vic_fb[y], (size_t)w);
        if (intro) {   /* the loader's two text lines (loading time, story) give way to the start prompt */
            char msg[48]; snprintf(msg, sizeof msg, "PRESS %s TO PLAY", platform_confirm_label());
            for (int y = 35; y <= 49; y++) memset(&shown[y][x0 + VIC_FB_X0], 0, 320);
            int tw = font_text_width(msg) * 2;
            font_draw_scaled(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0 + VIC_FB_X0 + 160 - tw / 2, 39, msg, 4, 2, 1);
            /* the dedication, in the border under the picture, bottom right */
            static const char *ded = "FOR MY FRIEND RICHARD FLANAGAN";
            font_draw_small(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0 + VIC_FB_X0 + 320 - font_small_width(ded), VIC_FB_H - 11, ded, 14);
        }
        session_draw(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0);
        hint_draw(&shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0, vic_wide ? VIC_WIDE_EXT / 8 : 0);
        if (menu.open) menu_draw(&menu, &cfg, &shown[0][0], VIC_WFB_W, w, VIC_FB_H, x0);
        SDL_Texture *use = cfg.crt && crt_tex ? crt_tex : tex;
        int lines = use == crt_tex ? VIC_FB_H * 3 : VIC_FB_H;
        if (use == crt_tex) {
            /* CRT: each line becomes two bright lines and a dark one; colours bleed a little sideways.
             * All 16x16x16 (left, centre, right) mixes are worked out once. */
            static Uint32 mix[4096][2]; static int mix_ready;
            if (!mix_ready) {
                for (int i = 0; i < 4096; i++) {
                    Uint32 c = vic_palette[i >> 8], l = vic_palette[(i >> 4) & 15], r = vic_palette[i & 15], o = 0;
                    for (int sh = 0; sh < 24; sh += 8) o |= (Uint32)((((c >> sh) & 255) * 6 + ((l >> sh) & 255) + ((r >> sh) & 255)) / 8) << sh;
                    mix[i][0] = 0xFF000000u | o;
                    mix[i][1] = 0xFF000000u | (((o >> 1) & 0x7F7F7Fu) - ((o >> 3) & 0x1F1F1Fu));
                }
                mix_ready = 1;
            }
            for (int y = 0; y < VIC_FB_H; y++) {
                const uint8_t *row = shown[y];
                for (int x = 0; x < w; x++) {
                    int i = (row[x] & 15) << 8 | (row[x > 0 ? x - 1 : x] & 15) << 4 | (row[x + 1 < w ? x + 1 : x] & 15);
                    argb[y * 3][x] = argb[y * 3 + 1][x] = mix[i][0];
                    argb[y * 3 + 2][x] = mix[i][1];
                }
            }
        } else {
            for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) argb[y][x] = 0xFF000000u | vic_palette[shown[y][x] & 15];
        }
        SDL_Rect src = { 0, 0, w, lines };
        SDL_UpdateTexture(use, &src, argb, (int)sizeof argb[0]);
        SDL_RenderClear(ren); SDL_RenderCopy(ren, use, &src, NULL); SDL_RenderPresent(ren);

        /* pacing: the C64 runs at 50.12 Hz; keep about 3 frames of audio queued */
        if (dev) while (SDL_GetQueuedAudioSize(dev) > (Uint32)(SAMPLE_RATE / 50 * 2 * 3)) SDL_Delay(1);
        else {
            next_tick += frame_ticks;
            double now = (double)SDL_GetPerformanceCounter();
            if (next_tick > now) SDL_Delay((Uint32)((next_tick - now) * 1000.0 / (double)SDL_GetPerformanceFrequency()));
            else if (now - next_tick > frame_ticks * 5) next_tick = now;   /* fell far behind: don't race to catch up */
        }
        if (smoke_frames && ++frames_run >= smoke_frames) {
            const char *shot = SDL_getenv("FLIMBO_SMOKE_SHOT");
            FILE *f = shot ? fopen(shot, "wb") : NULL;
            if (f) {
                int w = vic_wide ? VIC_WFB_W : VIC_FB_W;
                fprintf(f, "P6\n%d %d\n255\n", w, VIC_FB_H);
                for (int y = 0; y < VIC_FB_H; y++) for (int x = 0; x < w; x++) {
                    u32 c = vic_palette[shown[y][x] & 15];   /* the picture as shown, extras included */ fputc((int)(c >> 16) & 255, f); fputc((int)(c >> 8) & 255, f); fputc((int)c & 255, f); }
                fclose(f);
            }
            fprintf(stderr, "smoke test: %ld frames, audio device %u (%d Hz), %s build, recompiled %.2f%%\n", frames_run, (unsigned)dev, have.freq,
                    tape_build ? "tape" : "disk", 100.0 * recomp_native_fraction());
            running = 0;
        }
    }
    session_save();
    resid_destroy(sid);
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
