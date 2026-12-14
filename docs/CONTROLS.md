# Controls

The original game used one joystick, where pushing **up** meant both "jump" and "up in the shop".
The port separates these: jump is a button; up on the D-pad or stick enters doorways and the shop, and moves
the cursor in menus.

| Action | Controller (any brand, by position) | Keyboard |
|---|---|---|
| Move left / right | D-pad or left stick | A / D or Left / Right |
| Jump | South button (A / Cross) | W or Up |
| Enter a doorway or the shop | Up on the D-pad or stick (the jump button always jumps, even in a doorway) | W or Up |
| Shoot | West or East button (X / Square, B / Circle) | Space or Ctrl |
| Menu / shop navigation | D-pad or left stick (all four directions) | Arrows, or W/A/S/D |
| Confirm (title, menus, shop) | South button (A / Cross) or Shoot | Enter or Space |
| Pause menu (settings, achievements, restart, quit) | Start | Esc |

In the pause menu, confirm with A / Cross or Enter / Space. RESTART GAME and QUIT ask you to press confirm a second time.
| The game's own pause (was RUN/STOP) | | P |
| Music / sound effects option (was F-keys) | Back / Select | Tab, or F1 / F3 / F5 / F7 |
| Fullscreen | | F11 or Alt+Enter |
| Widescreen on / off | | F9 |
| SID chip 6581 / 8580 | | F10 |

Pressing left and right (or up and down) at the same time cancels out, as on a real joystick.

## Changing the controls: flimbo.ini
On first start the game writes `flimbo.ini` next to `Flimbos Quest.exe`, with every binding listed and commented.
Edit it with any text editor; several keys or buttons per action are separated by commas:

    [keyboard]
    jump  = W, Up, Left Shift
    shoot = Space, Left Ctrl, Right Ctrl

    [controller]
    jump  = a
    shoot = x, b, rightshoulder

Keyboard keys use SDL's key names ("Left Shift", "Keypad 8", "Return"...); controller buttons are named by
their position on an Xbox pad (`a` = bottom, `b` = right, `x` = left, `y` = top, plus `back`, `start`,
`leftshoulder`, `rightshoulder`, `leftstick`, `rightstick`, `dpup`/`dpdown`/`dpleft`/`dpright`), so they mean
the same physical button on PlayStation and Switch pads. Names the game does not recognise are listed in a
message at start-up and skipped. Delete the file to get the defaults back.

Other settings in the file: `up_jumps = 1` restores the original joystick control (pushing up also jumps),
`stick_deadzone`, `sid_model` (6581 or 8580), `volume` (0-100), `fullscreen`, `scale` (window size) and
`widescreen` (`on` or `off`; F9 switches while playing, see docs/WIDESCREEN.md).

**F12** saves a problem report (`flimbo_report_<date>_<time>.bin`, next to your settings): the whole emulated machine at that moment plus the picture. If something goes wrong, press F12 while it is happening and send the file; the developer can load it and see exactly what you saw.
