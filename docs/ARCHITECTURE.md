# How the port works

## Runtime
The game runs on a cycle-exact C64 core (`src/c64/machine.c`): every CPU bus access takes one cycle
(including the 6510's dummy accesses), devices are clocked every cycle, interrupts are sampled as on the
real chip, and the CIA timers follow the pipeline measured by Wolfgang Lorenz's test programs. The VIC-II
halts the CPU during badlines and sprite fetches. Also modelled: the 6510 I/O port and a cassette deck.
There are no ROM images: the game runs with all ROMs banked out. A line-based renderer draws the screen.

The accuracy is not decoration: the original cassette's copy protection decrypts its code with keys taken
from CIA timer reads at exact cycles, so it only runs on a cycle-exact machine. It runs on this one.

## Recompiled code (static recompiler)
**Not in the public repository.** `src/game/recomp_gen.c` is the game's own code, translated, so it is generated
locally from your own copy of the game (commands below) and ignored by git. Without it the build uses
`recomp_none.c` and the game runs on the cycle-exact 6502 core: the results are identical byte for byte, and it
runs at about 8x real time on a modest PC, so release builds do not need it.

`tools/recomp.py` translates the game's 6502 code into C (`src/game/recomp_gen.c`): every known instruction becomes
a labelled C block that performs exactly the bus cycles the 6502 performs (fetches, dummy accesses, reads, writes,
the double write of read-modify-write), through the same machine functions the emulator core uses. So VIC stalls,
I/O timing and interrupt decisions are identical, and native execution is cycle-identical to the original:
on every one of the 7 levels, in the shop, on level completion, when the timer runs out, through the ending, game
over and high-score entry, and on both tape revisions, the whole 64K RAM afterwards matches a pure-6502 run byte for
byte (`tools/identity_check.sh`), with 100.00% of instructions native (a few hundred interpreted instructions per
session, out of tens of millions). Native code stops at exactly the instruction where the emulator would end a frame,
so the two can be compared at any frame.

Safety rules: each instruction checks its opcode byte (self-modified code); operands are read from memory when
executed; branch/JSR/JMP targets must match; JSR keeps the real return address on the C64 stack and stack tricks
hand control back to the emulator; a branch, JMP or JSR whose operand the game rewrote (the game dispatches
through self-modified branch offsets) is executed with the operand found in memory and continues at the destination; unknown code (not yet covered) is emulated. `-verify` replays every native chunk
on the emulator and compares the whole machine (RAM, registers, flags, I/O, raster position, cycles).

Entry points that have hand-written native replacements (`$7660` cassette load, `$5077` tape-button wait) are never
translated, so a translated `JSR` to them returns to the dispatcher and the native hook runs.

To regenerate after improving coverage, collect one RAM image + coverage map per situation (each level's code is
loaded into the same area, so each level needs its own pair; pairs listed first win):

    flimbo-headless flimbo_tape.bin 3000 -level N -p 5:7994=0N -r SEED -noport -cov cov_N.bin -dumpram ram_N.bin
    python3 tools/recomp.py src/game/recomp_gen.c ingame.bin cov.bin ram_0.bin cov_0.bin ... ram_6.bin cov_6.bin

Situations random play does not reach (shop, ending, high-score entry...) are collected with
`MODE=cov OUT=dir tools/identity_check.sh flimbo-headless flimbo_tape.bin`; pass each `dir/NAME.img dir/NAME.cov` as
another pair (the .img holds the instruction bytes as they were executed, so overlay code that is no longer in
memory at the end of the run is still captured).

Then check: `-verify` must report 0 mismatches, and a `-noport` run and a recompiled run with the same `-r` seed must
dump identical RAM (`-dumpram`).

## Native code replaces 6502 code routine by routine
`machine_set_hook(address, function)` replaces the 6502 routine at `address` with a C function.
The interpreter runs whatever has not been ported yet, so the game is playable at every step.
A routine is only switched to its C version after a lockstep test shows identical machine
state against the interpreter for the same inputs (`tests/lockstep_*.c`).

Already native:
- **Cassette loading** (tape build, hook at $7660): applies exactly what System 3's loader writes for
  file X (captured during extraction), instantly. Verified by `tests/lockstep_tape.c` against the
  original loader playing the real tape: identical RAM, VIC, SID, colour RAM, registers and CIA
  configuration (only the free-running counters and time-of-day clocks differ, as no time passes).
  The game's own level code ($7500 load, $7503/$75B9 relocation) still runs as the original.

## Input
The game reads the joystick in several places, each meaning something different. The runtime
picks the input context from the address of the reading instruction (`src/game/hostio.c`), so
jump and "menu up" can be separate buttons. See `docs/CONTROLS.md`.

## Sound
SID register writes are recorded with their exact CPU cycle and replayed into reSID once per frame.

## Game data
Nothing from the game is in this repository. `flimbo-extract-tape` (also built into the game) plays the
player's own cassette images on the core, answering the game's tape prompts (STOP, REWIND, STOP, PLAY) like
a person would, and records:
- the machine state at the game's first level-load call ($7500): all of side A loaded, protection passed;
- for each of the 8 files on side B (7 levels + ending): every byte the original loader writes.
The result is `flimbo_tape.bin`.

## Notes for contributors
- The main game logic runs inside a chain of raster interrupts (main handler at $16AD).
- Many instruction operands are rewritten at runtime (self-modifying code): in C these become
  named variables.
- The game contains a copy-protection check that reads the CIA2 serial data register through a
  mirror address and quietly corrupts the game if the value is wrong. The runtime keeps that
  register's restored value; a native port of that routine should simply take the "passed" path.
- The title screen times itself with the CIA2 time-of-day clock, which the runtime emulates.
