# Extras

Additions of this port. None of them changes the game: they watch it. Each can be switched off in the pause
menu (Esc / Start) or in `flimbo.ini`.

| Extra | Where | Setting |
|---|---|---|
| The cassette's loading screen and music when the game starts (press Enter / the confirm button) | | `[extras] intro` |
| Run timer and level split | top-left, above the playfield | `[extras] timer` |
| Level progress bar and mystery-code letters found / needed | top, above the playfield | `[extras] progress` |
| Achievements (29), with a message when one is unlocked; list in the pause menu | top centre | `[extras] achievements` |
| High-score table kept between sessions | the game's own table | `[extras] save_hiscores` |
| Save and continue, from the start of a level | pause menu: SAVE AND QUIT | |
| Scroll hint: an arrow to the creature carrying a scroll, after 60 s (adjustable) without finding one | at the edge of the view, or above the creature | pause menu; `[extras] hint_delay` |
| Widescreen, including a wider status panel | | `[window] widescreen` |
| CRT look (scanlines, soft colour bleed) | | `[window] crt` |
| Whole-number scaling only (sharpest pixels) | | `[window] integer_scale` |

Times are counted in emulated frames (50.12 per second), so they do not depend on how fast the PC is. The run
timer starts when a new game starts and stops when the ending begins. Records, achievements and the high-score
table are kept in `flimbo_save.txt` next to the program (plain text; delete it to start afresh).

## Cheats
The pause menu's **CHEATS** page:

| Cheat | What it does |
|---|---|
| UNLIMITED LIVES | losing a life costs nothing (the original's own hidden switch) |
| DISABLE TIMER | the clock stands still |
| INVINCIBLE | creatures can't hurt Flimbo, and ones he touches are knocked out for points (the protection sold in the shop, kept on). Falling off the bottom of the screen and the clock running out still cost a life |
| ONE-HIT KILLS | the first shot that hits a creature kills it |
| SCROLL HINT | an arrow to the scroll carrier (below) |

They are all off every time the game starts, whatever they were last time, so a game is never played with help
by accident. A game played with any of them earns no achievements, sets no records and goes on no leaderboard.

The game has one clock for the whole quest: 18 minutes at the start, carried from level to level, and every
hourglass bought in the shop adds 2 minutes. When it runs out the game is over, even with unlimited lives.

## Achievements
LEVEL 1-7 CLEARED, QUEST COMPLETE (reach the ending), FLAWLESS (complete a level without losing a life),
SHOPPER (buy something in the shop), SAVINGS (10000 coins at once), HIGH ROLLER (100000 points),
HALL OF FAME (get onto the high-score table), SPEED DEMON (finish the game in under 30 minutes).

## Save and continue

**SAVE AND QUIT** in the pause menu saves the game as it was when the level you are on began, then closes the
game: your score, lives and money from the start of that level, with no scrolls, letters or items collected
yet. The menu shows which level that is. Next time, before the title screen, a scroll offers **CONTINUE LEVEL N**
or **NEW GAME**; continuing puts you at the very start of that level ("GET READY"). The save is kept in
`flimbo_continue.bin` beside the settings (RecompLauncher backs it up with your saves).

- There is one save. Saving again replaces it; choosing NEW GAME deletes it, and so does the continued game
  ending (game over or the ending), so a save is not a way to have endless continues.
- A level counts as begun once the game has set it up for play, after the shop's bonus count for the last one.
  Saving during that count keeps the start of the level you just finished.
- A continued game still earns the achievements for single levels, but not the whole-game ones (Speed Demon,
  Iron Flimbo, Full Set, Miser, Purist), and it sets no best time for the whole game and is not sent to the
  Fastest Quest leaderboard: retrying a level from a save would make those too easy.

## Scroll hint
Off at every start. Once the arrow has come up, that game counts like one with unlimited lives: it earns no achievements,
sets no best times and goes on no leaderboard (a message says so the first time). Having the hint switched on costs
nothing until the arrow actually appears.

The game picks two creatures per level, at random, that can carry a scroll; the first of them to come to life
while no scroll is being carried becomes the carrier and flashes. When the hint is due, the arrow points at the
carrier if it is alive, otherwise at the nearest of the two creatures' places in the level. Blinking arrows at
the left or right edge mean "that way"; an arrow pointing down marks the creature (or its place) on screen.
The delay restarts at the start of each level and whenever a letter is found. Pause menu: off, at once, 30 s,
60 s, 2 min or 5 min.

## Achievements
LEVEL 1-7 CLEARED, QUEST COMPLETE, FLAWLESS (a level without losing a life), SHOPPER, SAVINGS (10000 coins),
HIGH ROLLER (100000 points), HALL OF FAME, SPEED DEMON (the game in under 30 minutes), NO HELP NEEDED (a level
cleared before the hint arrow comes up, with the arrow switched on), SHARP EYES (a scroll within 60 seconds of a
level starting), CODE BREAKER (a level with no letters bought), FULL SET (the game without buying a letter),
AGAINST THE CLOCK / PHOTO FINISH (a level cleared with under 1 minute / 10 seconds left), IRON FLIMBO (the game
without losing a life), PURIST (the game in 4:3 with the hint arrow off), WINDOW SHOPPER (into the shop with no
money), BIG SPENDER (5000 coins spent in one game), MISER (the game without buying anything), RICH PICKINGS
(1000 coins collected on one level), SECOND WIND (lose a life on a level, then clear it on your last), PERSISTENCE
(10 games) and NIGHT OWL (playing between midnight and 4am).

A letter counts as bought when it arrives right after money was spent. With any cheat on, no achievements or records are given.

