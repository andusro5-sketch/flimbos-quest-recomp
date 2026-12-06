# Extras

Additions of this port. None of them changes the game: they watch it. Each can be switched off in the pause
menu (Esc / Start) or in `flimbo.ini`.

| Extra | Where | Setting |
|---|---|---|
| The cassette's loading screen and music when the game starts (press Enter / the confirm button) | | `[extras] intro` |
| Run timer and level split | top-left, above the playfield | `[extras] timer` |
| Level progress bar and mystery-code letters found / needed | top, above the playfield | `[extras] progress` |
| Achievements (14), with a message when one is unlocked; list in the pause menu | top centre | `[extras] achievements` |
| High-score table kept between sessions | the game's own table | `[extras] save_hiscores` |
| Scroll hint: an arrow to the creature carrying a scroll, after 60 s (adjustable) without finding one | at the edge of the view, or above the creature | `[extras] hint`, `hint_delay` |
| Widescreen, including a wider status panel | | `[window] widescreen` |
| CRT look (scanlines, soft colour bleed) | | `[window] crt` |
| Whole-number scaling only (sharpest pixels) | | `[window] integer_scale` |

Times are counted in emulated frames (50.12 per second), so they do not depend on how fast the PC is. The run
timer starts when a new game starts and stops when the ending begins. Records, achievements and the high-score
table are kept in `flimbo_save.txt` next to the program (plain text; delete it to start afresh).

## Achievements
LEVEL 1-7 CLEARED, QUEST COMPLETE (reach the ending), FLAWLESS (complete a level without losing a life),
SHOPPER (buy something in the shop), SAVINGS (10000 pounds at once), HIGH ROLLER (100000 points),
HALL OF FAME (get onto the high-score table), SPEED DEMON (finish the game in under 30 minutes).

## Scroll hint
The game picks two creatures per level, at random, that can carry a scroll; the first of them to come to life
while no scroll is being carried becomes the carrier and flashes. When the hint is due, the arrow points at the
carrier if it is alive, otherwise at the nearest of the two creatures' places in the level. Blinking arrows at
the left or right edge mean "that way"; an arrow pointing down marks the creature (or its place) on screen.
The delay restarts at the start of each level and whenever a letter is found. Pause menu: off, at once, 30 s,
60 s, 2 min or 5 min.
