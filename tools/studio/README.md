# PINMANTIS Tuning Studio

A desktop tool to feel, hear and tune the game with the **real engine code**, then hand the
numbers to the Core2 on the SD card, or back to Claude to become the new defaults.

```
python3 tools/studio/studio.py
```

## What you get

- **The game, playable**: any of the 8 tables, or the **TEST LAB** (table 8, only in the studio).
  The TEST LAB is a plain maple field with three pop bumpers, a pair of rubber posts, a stone
  block, a 30° and a 60° wooden bank and a steel rail at fixed places. Its DMD shows the ball's
  speed, the last flipper shot's exit speed and the peak speed.
- **Every handle** (434 of them) on sliders, with an exact-value box and a reset button.
  Hover one to see what it does. Changed settings turn orange.
  - *Ball & table*: gravity, rolling drag, speed cap, **massRecoil** (how much a heavy ball slows a swinging flipper), shove strength, ramp ride speed.
  - *Flippers*: swing acceleration and speed, rebound, grip, dead catch.
  - *Materials*: bounce (e) and grip (f) for every surface, and the sling and pop bumper kicks.
  - *Camera*: sideways follow, pan, roll, up/down tilt, follow springs, look-ahead, shake.
  - *This table*: the rules of the table you are playing: pool masses, cloth and cushions, pin
    weight, golf cup size and course rules, labyrinth tilt response and axis signs, arcade mushroom field.
  - *Sound*: pick a table voice; set its cabinet (panel and box resonances, wood knock), switch its
    instrument, and shape the instrument (envelope, octave, level, and that instrument's own knobs:
    FM index and tremolo, drawbars and leslie, filter sweep and laser drop, pipe ranks and chiff...).
    Every sound has a **Listen** button, plus rolling on wood / steel / wire at any speed and all five jingles.
- **Boss art**: pick a boss and *Load picture...* (any PNG with a transparent background). Then
  set its targets right on the picture:
  - drag on an empty spot to draw a new target (it gets the role picked in the role bar);
  - drag a target to move it, drag its rim (the small square) to resize it, or use the mouse wheel;
  - click a target, then a role button (core / guard / stun / bonus) or hits - / + to change it;
  - right-click a target for role, hits, "only counts while stunned", rename and delete; Delete key removes it.
  Each target shows its hits (x3) and S if it only counts while stunned. Below the picture, a
  top-down view shows where the targets land on the table under the flippers' reach, and marks in
  red any gap too narrow for the ball. *See it on the table* plays that boss's floor right away.
  *Write all bosses to SD card...* writes `/pinmantis/art/boss1.pmi .. boss4.pmi` (loaded at boot,
  no rebuild); *Make them the built-in art* saves them into the project for the next firmware build.
  The small picture at the bottom is exactly what the game draws (112 x 128, 255 colours).
- **Save / load**: *Write tuning.json to SD card* writes `/pinmantis/tuning.json` with your changes.
  *Copy changes* puts the same JSON on the clipboard to paste to Claude.

Physics changes restart the table (untick the box to keep playing). Camera, sound, labyrinth,
golf-cup and arcade changes apply live.

## Keys (click the game view first)

| Key | Does |
|---|---|
| Z or Left Shift | left flipper |
| / or Right Shift or M | right flipper |
| Space or Enter | plunger (hold to pull, release to fire; a quick tap drops the pool cue ball to the flipper) / drop the ball |
| Arrow keys | tilt the device (labyrinth) |
| Q / W / E | shove the cabinet left / forward / right |
| Click the view | touch the screen (menus, pause) |

## Setup

- **Python 3 with tkinter.** Windows and macOS installers from python.org include it.
  Linux: `sudo apt install python3-tk`.
- **A C++ compiler** (the studio builds the engine library on first run, about 10 seconds):
  - Linux: `sudo apt install g++`
  - macOS: `xcode-select --install`
  - Windows: MinGW-w64 `g++` on the PATH, e.g. [w64devkit](https://github.com/skeeto/w64devkit) or MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc`).
  To build it by hand: `python3 tools/studio/build_lib.py`.
- **Pillow** for the Boss art tab: `pip install pillow`.
- **Live game sound** while playing: `pip install sounddevice`. Without it the Listen buttons
  still play through the system player.

## The SD card

- The game reads `/pinmantis/tuning.json` at boot and shows `tuning.json: N settings` for a moment.
- On the first boot with a card it writes `/pinmantis/tuning_defaults.json`: every handle with its
  built-in value. The same file is in this folder as `tuning_defaults.json`.
- The file is one flat JSON object, `"group.name": number`, so it can also be edited by hand.
  Unknown keys are ignored; values are clamped to each handle's range.

## On the PC harness

`TUNING=my.json tools/host/pinhost ...` runs the headless harness with a tuning file;
`DUMP_TUNING=1 tools/host/pinhost` prints every handle.
