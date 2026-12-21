# GBANOID

A modern brick breaker for the Game Boy Advance: 50 stages, 19 capsules, portals,
mirrors and magnets, and a deck of 22 mutators that reshuffles the rules before
every stage. Written from scratch in plain C with no SDK, engine or libraries.

![gameplay](demo.gif)

- **Runs anywhere a GBA game runs** - emulators, the Analogue Pocket, flash carts
  on real hardware.
- **Every stage plays differently** - three random mutators are dealt each time
  (upside down, no walls, blackout, wind...), and some pairs combine into a
  synergy with its own bonus.
- **Up to 40 balls at 60 fps**, with hit stop, screen shake, slow motion and
  hand-built sound effects on the GBA's four tone channels.
- **Small and readable** - about 3,500 lines including the art, which is drawn
  in code. The ROM is 53 KB.

## Play it

Download `gbanoid.gba` from the
[latest release](https://github.com/gorkunov/gbanoid/releases/latest), then:

- **Emulator** - open the file in [mGBA](https://mgba.io) (or any GBA emulator).
- **Analogue Pocket** - copy it to `Assets/gba/common/` on the SD card and start
  it from openFPGA > GBA (needs a GBA core installed).
- **Real GBA / DS** - put it on a flash cart like any other ROM. The best score
  is kept in battery-backed SRAM.

## Controls

| Button | Action |
| --- | --- |
| D-pad left/right | move the paddle |
| B | slow motion for two seconds: everything crawls except your paddle. 10 charges per stage, shown next to the hourglass |
| R (hold) | move faster |
| A | launch the ball, release a caught ball, fire lasers |
| START | pause and list the active mutators (SELECT while paused quits to the title) |
| Title screen | up/down picks a menu line; left/right changes the starting stage (1-50, hold to run through) or turns mutators on/off |

## How it plays

Clear every breakable brick to finish a stage. You start with 5 lives; lose the
last ball and you lose one. Broken bricks sometimes drop capsules - catch them
with the paddle. Green, blue and gold ones help, red and purple ones hurt.

## Bricks

Coloured bricks take one hit. Silver takes two and steel three, cracking as they
go. Gold is unbreakable. Striped bricks explode and take their eight neighbours
with them, chaining through other explosives. Consecutive bricks without touching
the paddle build a combo: the chime climbs a scale and the score multiplier grows.

Special blocks:

- **Portal** (two colours) - a ball entering one comes out of its partner, still
  on the same heading. Unbreakable.
- **Regenerator** (`+`) - regrows broken bricks around it, one every few seconds,
  so it has to go first. Two hits.
- **Shield generator** - every brick within two cells is outlined and cannot be
  hurt until the generator itself (two hits) is destroyed.
- **Mirror** (`/` and `\`) - turns the ball through 90 degrees. Unbreakable.
- **Magnet** - bends the path of balls passing nearby, with rings showing its
  field while it pulls. Two hits.
- **Hidden** - only visible while a ball is close.

## Capsules

Good (green, blue, gold): wide paddle, multi ball, breaker (ball ploughs through
everything breakable), laser, catch, slow ball, extra life, shield (saves one
ball), blast ball (every hit explodes), double score, divider (every brick hit
splits the ball, up to 40 balls), gravity ball (capsules fly to the ball, which
collects them, and the ball leans towards the nearest brick), mirror paddle (a
twin paddle on the opposite side of the field).

Bad (red, purple): shrink, fast ball, reverse controls, ghost ball (flickers out
of sight), heavy paddle, death.

Lives and score sit in the top-right corner; the best score is shown on the
game-over and ending screens.

## Mutators

Three random mutators are dealt before every stage (switch them off on the title
screen; START during play lists the active ones).

| Mutator | Effect |
| --- | --- |
| Moving bricks | rows slide sideways and wrap around the field |
| Wind | pushes the ball sideways, changing direction now and then |
| Upside down | the field is flipped: paddle on top |
| No walls | the ball leaves one side and returns on the other; out of the top, it comes back from below |
| Regrowth | broken bricks return after 20 seconds |
| Armor +1 | every brick takes one more hit |
| Fragile | every brick breaks in one hit |
| Inertia | the paddle accelerates and coasts |
| Elastic paddle | shrinks on every paddle hit, grows on every brick broken |
| Double drops | twice as many capsules |
| Mystery drops | every capsule shows `?` until collected |
| Trajectory | a dotted line shows where the ball is heading |
| Turbo | ball 30% faster |
| Heavy ball | the ball's path curves downwards |
| Blackout | only the area around the ball is lit |
| Volatile | any brick may explode when broken |
| Triple serve | three balls on every serve |
| High stakes | score x3, more bad capsules |
| Erratic | bounces are slightly random |
| Armed | the laser is always on |
| Frenzy | capsules fall twice as fast |
| Ball rain | an extra ball drops in every ten seconds |

Certain pairs form a synergy with a bonus of its own:

| Pair | Synergy | Bonus |
| --- | --- | --- |
| Double drops + Mystery drops | Jackpot | drops x10 |
| Turbo + Erratic | Overdrive | score x3 |
| Moving bricks + Regrowth | Living wall | +2 lives |
| Inertia + Elastic paddle | Momentum | giant paddle |
| Wind + Heavy ball | Calm | slow ball |
| Blackout + Trajectory | Night vision | wider light |
| Armor +1 + Armed | Arms race | laser damage x2 |
| No walls + Upside down | Void | shield that recharges |
| Volatile + Ball rain | Firestorm | many more explosions |
| Triple serve + High stakes | All in | five-ball serve |
| Fragile + Frenzy | Glass rush | drops x3 |

## Game feel

Hit stop on heavy hits, screen shake on explosions, laser fire and lost balls,
slow motion as a ball closes in on the last brick, a flash and burst when it
goes, and a ball that squashes on every bounce.

## Build from source

You need `arm-none-eabi-gcc` and `python3`. On macOS:

    brew install arm-none-eabi-gcc
    make            # writes build/gbanoid.gba
    make run        # opens it in mGBA (brew install --cask mgba-app)
    make deploy     # copies it to a Pocket SD card at /Volumes/ANALOGUE (POCKET=... to override)

On Linux, install your distribution's `gcc-arm-none-eabi` package and run `make`.

## How it is put together

There is no devkit, libc or engine: the build links only `libgcc`, and the game
makes a single BIOS call (wait for vertical blank).

| File | What it is |
| --- | --- |
| `src/main.c` | the whole game |
| `src/sfx.c` | sound effects as note lists, and the sequencer that plays them |
| `src/crt0.s`, `gba.ld`, `src/gba.h` | startup code, linker script, hardware registers |
| `levels.txt` | stages 1-10 as ASCII grids (the legend is at the top of the file) |
| `tools/gen.py` | draws all pixel art and palettes in code, and generates stages 11-50 from a fixed seed |
| `tools/gbafix.py` | writes the cartridge header |

Things to try:

- Edit `levels.txt` and run `make`. The build rejects a stage whose breakable
  bricks cannot be reached.
- Add a mutator: add an entry to the `M_...` list and the `mut_name` table in
  `src/main.c`, then test for it with `MUT(...)` wherever it should change the rules.
- Change a sound in `src/sfx.c` - each one is a short list of notes.

The GBA has no divide instruction and slow cartridge reads, so the inner loops
(ball physics, sprites, particles) are ARM code copied to internal RAM and avoid
division. That is what keeps 40 balls at 60 fps.

## Headless testing

`tools/harness.c` runs the ROM in a libretro core from the command line, with
scripted input, an auto-play bot, screenshots, audio capture and memory
peek/poke. Put `mgba_libretro.dylib` from the libretro buildbot in `tools/core/`,
then:

    make build/harness
    ./build/harness tools/core/mgba_libretro.dylib build/gbanoid.gba run 60 tap START run 200 shot out.bmp

To record a GIF, add `rec frames.rgb 3` to the script and convert with
`python3 tools/mkgif.py frames.rgb out.gif 2 5` (2x scale, 20 fps).
