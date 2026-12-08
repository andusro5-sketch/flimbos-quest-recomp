# Custom levels (mods)

Flimbo's Quest was built with a level editor written by its programmer, Laurens van der Donk, in 1989-90. He has
published it, with the source and the original levels, at
[github.com/lvanderdonk/FlimboLevelEditor](https://github.com/lvanderdonk/FlimboLevelEditor). It runs in VICE.
The port loads what that editor saves, so a level made with it can be played here.

## Making a level

1. In the editor, load a level (`L`, e.g. `LEVEL3`), change it, and save it (`S`) under a new name.
   The editor writes three files: `LV> NAME`, `CH> NAME` and `CO> NAME`.
2. Copy them off the disk image (for example with VICE's `c1541`) and rename them for the level they replace:

   | Editor file | Name it | What it holds |
   |---|---|---|
   | `LV> NAME` | `level3.lv` | the map (400 x 18 tiles), the parallax background, the level's colours |
   | `CH> NAME` | `level3.ch` | the 256 tiles |
   | `CO> NAME` | `level3.co` | each tile's colour, and which tiles you can stand on ("bump data") |

   `level1` to `level7`; upper or lower case, with or without `.prg` on the end. The files may keep the two-byte
   load address the C64 puts in front, or not.
3. Put them in a folder of their own under `mods`, for example `mods/My Castle/`.

## Examples

`python3 tools/make_example_levels.py <folder> --preview` draws two levels from scratch, in code: *The Elder Kingdom*
(castles, towers and old forests, as level 1) and *Mega Mall* (shopfronts, mezzanines and escalators, as level 2).
Its comments explain the parts a hand-made level needs: a platform under each of the level's 16 standing spots,
the shop door at the last one, and the parallax tiles in consecutive runs.

## Where `mods` is

- With RecompLauncher: the game's page has **Open Mods Folder**. (It is `mods` in the launcher's data folder.)
- Started on its own: a `mods` folder next to the program. It is made on the first start, with a short how-to.

## How mods are applied

- When the game loads a level from the cassette, the parts a mod has for that level are laid over it. The rest
  of the level (creatures, items, the shop, letters and timer) stays the original's, so keep the paths the
  creatures walk and the places you start and enter the shop usable.
- A mod can replace one, two or all three parts.
- Folders are read in name order; when two replace the same part, the later one wins. Remove a folder to turn it off.
- A file of the wrong size is skipped (and the original is kept).
- A game played on a custom level earns no achievements and goes on no leaderboard, as with unlimited lives.
- For testing: `flimbo-headless flimbo_tape.bin <frames> -mods <folder> -shot <frame>:pic.ppm`.

## Where each part goes (for the curious)

| Part | In the game |
|---|---|
| map | `$A250`, 7200 bytes |
| parallax | `$9990`, 2200 bytes (10 rows of 220) |
| colours | `$A228`: upper multicolour 1, 2, background; lower multicolour 1, 2, background |
| parallax tiles | `$A22E`, `$A22F`: the first tile the game scrolls as parallax, and one past the last |
| tiles | `$C000`, 2048 bytes; the game moves them to `$E000` right after loading |
| tile colours | `$9200`, low nibble; bit 7 set = cannot stand on (the editor's bump data, inverted) |

These match the original levels byte for byte in all seven levels.

The last two bytes of `levelN.lv` (after the six colours) say which tiles are the parallax ones: the game makes
three copies of the tile set and shifts those tiles in each, a pixel at a time, as one long strip in tile-number
order. The editor leaves those two bytes alone (the original levels have `09 00` there), so a level keeps the
original's range unless it brings its own tiles (`levelN.ch`) and sets a sensible range (first at least 1, end
at most 254, at least two tiles). Needs version 0.4.5 or later; older versions keep the original's range.
