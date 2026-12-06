# Drop-in boss art (THE TOWER)

Every third floor of THE TOWER has a boss: floor 3 the cockatrice, 6 the skeleton mage,
9 the sorcerer, 12 the tower wyrm (then round again, tougher). Their art lives here:

    tools/art/bosses/boss1_cockatrice.png   + boss1_cockatrice.json
    tools/art/bosses/boss2_skeleton_mage.png + .json
    tools/art/bosses/boss3_sorcerer.png      + .json
    tools/art/bosses/boss4_wyrm.png          + .json

The PNGs here are the chosen "A" designs, drawn by `tools/design/bosses.py --figures`.

## Replacing the art

The easy way: the **Boss art** tab in the Tuning Studio (`python3 tools/studio/studio.py`) does all
of this in one window, including writing the SD card. By hand:


1. Paint your boss at any size on a **transparent** background, feet on the bottom edge, and
   save it over the PNG (keep the file name). It is fitted into 112 x 128 pixels with 255
   colours, so bold shapes and strong contrast read best on the Core2.
2. Open the JSON next to it and put the hit circles where they belong on your art, in your
   PNG's own pixels (`x`, `y`, `r`). Each circle has:
   - `role`: `core` (beat every core to win), `guard` (all guards must break before a core
     takes damage), `stun` (freezes the boss for 2.5 s), `bonus` (points)
   - `hp`: hits it takes; `whileStunned`: true if it only counts while the boss is stunned
   - top level: `height` (how tall it stands on the table, in table pixels), `move`
     (side-to-side speed), `teleport` (jumps somewhere new when a core is hit), `name` (shown on the DMD)
3. Then either
   - **No rebuild**: `python3 tools/art/make_boss_art.py --sd <SD card folder>` writes
     `/pinmantis/art/boss1.pmi` .. `boss4.pmi`; the game loads them over the built-in art at boot.
   - **Make it the default**: `python3 tools/art/make_boss_art.py` rewrites `src/gen/boss_art.h`;
     build and flash the firmware.

To see it without the Core2: `FLOOR=3 TABLE=7 tools/host/pinhost /tmp/out 20 1` starts the PC
harness on floor 3 (use 6, 9 or 12 for the others) and writes frames to /tmp/out.
