# Widescreen

`widescreen` in `flimbo.ini` (F9 switches while playing):

| Setting | Picture | Game |
|---|---|---|
| `off` | original 4:3 | original |
| `on` | 16:9: 8 more character columns of the level each side, enemies shown everywhere in the wider view | original |

With widescreen on the game runs exactly as the original: after any session the whole C64 memory is
byte-identical to a 4:3 session with the same input. Only what the extra columns show differs.

## How it works
The playfield is a 39-column window onto a level map 400 characters wide (row r at `$A250 + 400*r`). The
middle ten rows fall back to a background layer that scrolls at half speed (`$9990 + 220*row + scroll/2`),
and every character's colour comes from a table at `$9200`. The extra columns are drawn from the same data
with the same rules, at the same fine scroll. Which map column is on screen is found by matching the displayed
screen against the map (the game double-buffers, so its scroll variable can be one step ahead of the picture);
when the screen is not showing the level (title, shop, ending) the sides stay border-coloured, and so do
columns past either end of the level.

The game already keeps enemies alive about 12 columns beyond each edge of its screen. Its sprite positions are
9-bit two's complement values, so the renderer reads x 368-511 as left of the screen. The sprite multiplexer
(`$17A5`) parks every object whose position does not fit in one byte at x=368, behind the right border, which
is inside the new right-hand columns. Widescreen watches the multiplexer's
sprite-x write and draws the object at its real position (`$0366:$0360`).
