# PINMANTIS tools

Everything here runs on a PC. Nothing in `tools/` is compiled into the firmware.

## Tables (art + physics from one source)
`python3 tools/tables/pool.py` defines the BREAK SHOT geometry once and writes:
- `src/gen/pool_table.h`: colliders, pockets, flippers, lamps, and the pre-rendered deck as a JPEG in flash
- `tools/out/pool_deck.png`: preview of the baked 3D deck
- `tools/host/assets/pool_deck.rgb565`: the same image, decoded, for the PC harness

Needs Python 3 with numpy, scipy and Pillow.

## Fonts
`python3 tools/fontgen.py` writes `src/gen/fonts.h` (antialiased UI fonts and the 5x7 DMD font).

## PC harness
`tools/host/build.sh` then `tools/host/pinhost /tmp/out 30 1`

This runs the real engine and tables with scripted touches and an autoplay flipper, and writes every frame (PPM) plus `audio.wav`, the synthesized sound for the whole session. `tools/host/stubs/` lets you syntax-check `src/main.cpp` without the ESP32 toolchain.

### Harness switches (environment variables)

- `TABLE=n` picks the table (0 BREAK SHOT … 7 THE TOWER). `VARIANT=n` forces a table variant.
- `RDT=0.08` renders with a device-like frame time (the Core2 runs well under 30 fps). Use it
  to catch anything in the renderer that only misbehaves at long frame times.
- `VARIANT=88 TABLE=2 HOLES=1000` audits BACK NINE: it generates holes and plays them with real
  physics. Balls dropped all over each course must come home or finish (traps), and real
  flipper shots (every contact point, incoming speed and tap length) must sink at least once.
- `VARIANT=88 TABLE=7 FLOORS=600` audits THE TOWER's generated floors for traps.
- `VARIANT=71 TABLE=7` forces a climb to test the tower's ascend and fall flow.

### Layout rules for generated courses (BACK NINE holes, TOWER floors)

1. Nothing is fixed to the side rails and nothing spans the table. Every obstacle stands free
   with 18 px of open ground all round it.
2. Nothing is flat. Bars lean at least 25 degrees, so a ball that lands on one rolls off.
3. The cup keeps a clear apron. Only a deliberate two-post gate may stand in front of it, and its
   opening is wider than the ball.
4. The lower green, the ball's way home to the flippers, stays empty.
5. There is always a real line from the flippers to every target: straight, through a gate or
   the windmill, or off a rail. Layouts that fail are redrawn.
6. Hills, bunker rims and pond edges never beat the table's slope on open ground, so no hollow
   can hold a ball. Water only costs a stroke, and sand slows the ball but never stops it.

## Flow study and test lab
- `tools/study/build.sh && tools/study/study tools/out/study && python3 tools/study/report.py`: the first flow study (bare table, loose-ball flow, single-obstacle sweeps). Notes: `tools/study/STUDY.md`.
- `tools/study/build_lab.sh && tools/study/lab tools/out/lab [experiment]`: the test lab. It is a configurable test table on the real engine with a player model (cradle aim, live flips, plunges, human timing error). Experiments: physics, aim, entrances, orbits, combos, skill, bumpers, scoops, banks, returns, checker. `python3 tools/study/lab_report.py` draws the aim atlas.
- `tools/study/PLAYBOOK.md`: the design playbook built from the lab's numbers. Every table is checked against it with `lab ... checker`.

## Brand
- `python3 tools/brand/mascotgen.py`: MantisCore mascot (`tools/brand/mascot.png`) -> `src/gen/mascot.h`
- `python3 tools/brand/wordmark.py`: dot-matrix PINMANTIS wordmark -> `website/img/wordmark.svg`

## Sound stems

`tools/host/export_sounds.sh <out_dir>` renders every sound the game makes with the real synth
(`src/engine/audio.cpp`) to 16 kHz WAV files: shared foley in `shared/`, and per table its
cabinet hits, pop bumper, cup, drain, rolling loop, its five jingles, its feature sounds and a
16-second scripted gameplay demo. `INDEX.csv` says what each file is in the game.

## Tuning handles, the studio, drop-in art

- `src/engine/tuning.h` holds every physics, camera, rules and sound handle with its default.
  The game reads `/pinmantis/tuning.json` from the SD card at boot (see `tools/studio/README.md`).
- `tools/studio/studio.py` is the Tuning Studio: the real engine in a window with sliders for
  every handle, sound auditioning, the TEST LAB table, and tuning.json export.
- `tools/art/` holds THE TOWER's boss art and the converter (`tools/art/README.md`).
- `tools/design/bosses.py` draws the boss contact sheets; `--figures` exports the chosen designs.
- PC harness extras: `TUNING=file.json`, `DUMP_TUNING=1`, `TABLE=8` (TEST LAB), `FLOOR=n` (tower start floor).
