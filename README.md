# Flimbo's Quest — native PC port

![Flimbo's Quest - unofficial PC port](art/readme_banner.png)

An unofficial native Windows/Linux port of **Flimbo's Quest** (System 3, 1990; C64 version by Laurens van der
Donk, music by Johannes Bjerregaard, loader music by Reyn Ouwehand).

> **This repository contains no game data.** You need your own copy of the original cassette.
> The port reads what it needs from your two `.tap` images the first time you run it.

- **Exact:** the game runs on a cycle-exact C64 core, so it plays exactly like the 1990 tape. A static
  recompiler can also turn the game's 6502 code into C that performs every bus cycle the original does
  (verified byte for byte); that generated code is made from your own copy and is not published here.
- **Sound:** reSID, the reference SID chip emulation (6581 or 8580).
- **Modern controls:** any controller or keyboard, jump on a button, remappable in `flimbo.ini`.
- **Widescreen** 16:9 (on/off), enemies shown across the whole wider view, with a wider status panel — the game itself is unchanged.
- **Extras** (all optional): save and continue from the start of a level, run timer and splits, level progress,
  achievements, saved high scores, a hint arrow to the scroll-carrying creature, CRT filter, integer scaling and
  a pause menu.

See [`docs/EXTRAS.md`](docs/EXTRAS.md), [`docs/WIDESCREEN.md`](docs/WIDESCREEN.md) and
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Playing (Windows)

1. Download `FlimbosQuest-<version>-Windows-x64.zip` from the [Releases](../../releases) page and unzip it.
2. Put **your own images of the original System 3 cassette** (the two `.tap` files, side A and side B,
   any names) in the same folder as `Flimbos Quest.exe`, and start `Flimbos Quest.exe`. The first time, the port plays the
   tape internally (a progress bar shows; about a minute) and creates `flimbo_tape.bin` and `flimbo_loader.bin`.
   (Dragging the two files onto `Flimbos Quest.exe`, or running `"Flimbos Quest.exe" side_a.tap side_b.tap`, works too, as does `--game <folder>` pointing at a folder that holds both.)
3. After that, just run `Flimbos Quest.exe`. Controls, sound and window options are in `flimbo.ini`
   (created on first start, see [`docs/CONTROLS.md`](docs/CONTROLS.md)).

You can also extract separately: `flimbo-extract-tape side_a.tap side_b.tap`.

### With RecompLauncher
The release ships a [`recomplauncher.json`](recomplauncher.json), so [RecompLauncher](https://recomplauncher.com)
can install it, ask for the two `.tap` files (with a "verified" badge for the known dumps below), and show
every setting (display, extras, sound, key and button bindings) on the game's page. Under the launcher,
settings, saves and the prepared game data live in the launcher's `recompdata` folder
(`--data <folder>` or `RECOMPLAUNCHER_DATA`); started on its own, the game keeps them next to the program.
The launcher reads the cassette once during setup (`--prepare --data <folder> <side A> <side B>`, no window),
so the first start is instant.

### Requirements
- Windows 10 or 11, 64-bit.
- No Visual C++ Redistributable needed (the runtime is linked statically).
- Graphics: any GPU with Direct3D 11 or OpenGL 2.1 (SDL2 picks automatically). No separate DirectX install.
- `SDL2.dll` is included in the zip.
- Any XInput / DirectInput / PlayStation / Switch Pro controller supported by SDL2, or keyboard.
- A sound device is optional (without one the game runs silently at the correct speed).

## Supported game images

The port is built on the **original 1990 System 3 cassette release**. It runs that tape's own boot
code, loaders and copy protection on a cycle-exact C64 core to obtain the game, so no cracked copy is needed.

| Image | SHA-1 | MD5 | CRC32 | Notes |
|---|---|---|---|---|
| Side A (`-FLIMBO'S QUEST-`) | `3d09c114cb27a28de0d13941364d3a5b7284c9f2` | `88b64b66a0c96da16f28d3c776144234` | `1fea8796` | revision 1 |
| Side A, alternate dump (`FLIMBO'S QUEST`) | `651ffeb8cfb3dede5e1841eef6f2212eaa5c7e08` | `9248586ece98196d69fed12884443bea` | `4e5d16af` | revision 2 (small loader fix) |
| Side B | `1e84aafb6988b07df93f522d9f6d105e4fbcce21` | `51f739c28100ed92bd884efba696960f` | `2ad01295` | levels |
| Side B, alternate dump | `1f541047c7269bec9adba6ec08ffcb3ac05e595c` | `8268df5dcf8fa9535adfa7d5c21f8c25` | `f093ea76` | levels (identical data) |

Other recordings of the same tape should work too; the extractor reports a fingerprint:
`c4af018d` (revision 1) or `81b9f525` (revision 2). Both play identically.

Disk images of later cracked releases (`.d64`) are still accepted as a fallback, but they contain a
different, later build of the game (e.g. different item texts) and are not the reference.

## One fix to the original game
The port runs the 1990 game's own code unchanged, with one exception. When Flimbo appears, the game can read one
entry past the end of a table and set a flag it never clears again (not even with a new game). From then on the
enemies stay invisible while still moving and hurting you, the target picture shows garbage, and the hint arrow
points at nothing. The port clears that flag once the moment has passed and puts the game's sprite order back
(`hostio_frame_fixes` in `src/game/hostio.c` explains the details). In normal play it never changes anything.

## Steam Deck

The Linux build runs on the Steam Deck, from RecompLauncher or on its own. On a Deck it starts fullscreen, and
the whole game plays on the Deck's controls (Start opens the pause menu). The window never opens bigger than the
screen, and the build carries a current SDL2 (built from source), which handles the Deck's controls and its game
mode display.

## Custom levels

Levels made with the original level editor (published by the game's programmer) can be put in a `mods` folder;
see [docs/MODS.md](docs/MODS.md). RecompLauncher shows an **Open Mods Folder** button for it.

## Achievements in RecompLauncher

The 29 achievements in the Extras menu are also reported to [RecompLauncher](https://recomplauncher.com)'s
Recomp Achievements, using the [RecompAchievements](https://github.com/elripalda/RecompAchievements) library
(fetched at build time, pinned to one commit). The list it uses is `docs/recomp-achievements-list.json`, with two
leaderboards: high score and fastest quest. Achievements you already had in your save are sent as earlier unlocks,
and a game with unlimited lives or the timer disabled counts as casual. Outside the launcher the library does nothing. Set
`RL_ACH_TEST=docs/recomp-achievements-list.json` to see what would be sent, or build with
`-DFLIMBO_RECOMP_ACHIEVEMENTS=OFF` to leave it out.

## Controls
See [`docs/CONTROLS.md`](docs/CONTROLS.md). In short: D-pad/stick to move, **A / Cross to jump**,
**X / Square to shoot**, Start to pause. Jump is a separate button: up on the stick no longer jumps,
and up/down only move the cursor in the shop and menus.

## Building

Requirements: CMake 3.16+, a C11/C++11 compiler (Visual Studio 2019+, GCC, Clang), Git.

```sh
git clone <this repo> && cd flimbo-port
cmake -S . -B build -DFLIMBO_FETCH_SDL=ON     # on Windows SDL2 is fetched automatically
cmake --build build --config Release
```

- **SDL2**: found via `find_package`, or downloaded and built with `-DFLIMBO_FETCH_SDL=ON` (default on Windows).
- **reSID** (SID sound emulation, GPL): downloaded from `github.com/daglem/reSID` by default, or point
  `-DFLIMBO_RESID_DIR=<dir>` at any reSID source folder containing `sid.cc` (for example VICE's `src/resid`).
- Without SDL2, only `flimbo-extract` and `flimbo-headless` are built (useful for tests and CI).

### Tests
```sh
ctest --test-dir build -C Release
```
`test_input` always runs. The lockstep test, which checks the native code against the interpreter, needs your
own extracted data: set `FLIMBO_TEST_ASSETS=path/to/flimbo_assets.bin` and `FLIMBO_TEST_LEVELDIR=<folder with
level1.prg .. level8.prg extracted from your disk>` before configuring.

### Headless runs
`flimbo-headless flimbo_assets.bin 3000 -i input.txt -shot 1500:frame.ppm -sidlog sid.txt` runs the game without
a window, with scripted input, saving frames and SID register logs. See the comment at the top of `src/main_headless.c`.

## Contributing
Porting a routine: write the C version, register it in `src/game/ported.c`, and add a lockstep test
showing identical machine state against the interpreter. Never commit game data, memory dumps or
disassembly listings containing the game's bytes; `.gitignore` blocks the common file types.

## Licence
GPL-3.0-or-later (see `LICENSE`); reSID is GPL as well. Flimbo's Quest itself is © System 3. This project
is not affiliated with or endorsed by System 3 or any rights holder, and distributes none of their data.
