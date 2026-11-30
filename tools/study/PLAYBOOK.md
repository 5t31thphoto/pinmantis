# PINMANTIS table design playbook

Everything here was measured on the real engine with the test lab (`tools/study/lab.cpp`). The
lab is a configurable test table with the real physics, flippers and kit elements, plus a model
of how people flip.

**Player model:**
- **Cradle aim:** catch, drop the flipper, flip at a chosen moment.
- **Live flips:** flipping a moving ball as it comes in.
- **Plunges:** shooter-lane launches at any pull.
- **Timing error:** about 10 ms for an expert ("pro") and 25 ms for an average player ("avg").

**Reproduce:** `tools/study/build_lab.sh && tools/study/lab tools/out/lab && python3 tools/study/lab_report.py`.
`tools/out/lab/lab_numbers.txt` holds every number below, and `aim_atlas.png` is the aim map.
The first-pass flow study (`STUDY.md`) covers loose-ball flow and single-obstacle sweeps.

The audience is a golden-era player who trusts only real machines. Each rule below exists to make
the table read, react and reward the way a real playfield does.

---

## 1. Physics sheet (scale: 1 px = 2.14 mm; the table is 1.03 m)

**Playfield:**
- **Slope:** gravity along the table is 500 px/s² (1.07 m/s²), a 6.4° playfield.
- **Rolling drag:** 58 px/s².
- **Fall time:** a ball let go at the top reaches the flippers in 1.45 s.

**Rebound off each material** (ball in at 600 px/s head-on → out):

| material | out | read |
|---|---|---|
| sling (kicker) | 702 | adds energy (it fires) |
| pop bumper | 640 | adds energy |
| pool cushion | 432 | lively |
| rubber ring | 360 | classic rubber |
| rubber post | 348 | classic rubber |
| brick | 300 | hard, crisp |
| metal guide / rail | 264–276 | steel ball on steel: some life |
| target face | 270 | firm |
| wood | 240 | dead-ish |
| stone | 216 | dead |
| soft | 132 | absorbs |
| one-way gate | 90 | nearly dead |

**Flipper:**
- **Swing:** 7000 rad/s² up to 36 rad/s.
- **Full flip, ball resting on the flipper:** 780 px/s at 20% along it, 1360 at mid-flipper, and about 1250 near the tip.
- **Spread:** shot angle runs from 0° near the base to +23° near the tip (across the table).

**Rubber grip (new):** a ball landing on still rubber skids and grips, keeping 71% of its sliding speed, or 36% on a held-up flipper.

**Catching a ball on a held flipper, by inlane speed:**

| inlane speed | caught |
|---|---|
| ≤ 250 px/s | 100% |
| 400 px/s | 67–89% |
| 600 px/s | 22–33% |

Ramp and wire returns must therefore reach the inlane at ≤ 400 px/s.

**Measured flight:**
- **Off the flipper:** median 1170 px/s (2.5 m/s), 90th percentile 1580 px/s.
- **Reaching the top:** 76% of shots reach the arch, hitting it at a median 1.7 m/s.
- **Timing:** about 0.56 s to the top and about 2 s for the round trip.

**Frame rate:** a 1200 px/s ball moves 80 px per frame at 15 fps, 60 at 20 fps and 40 at 30 fps; the ball is 12.6 px across. Below about 20 fps the ball jumps instead of travelling. Frame rate is part of the feel, so measure it on the device (Settings → Frame rate).

**Physics changes made because of the lab:**
- **Inlane guides:** they end 10 px above the flipper pivot, so the cradle holds the ball on the rubber and drop-and-flip aiming works (before, the ball perched on the pivot).
- **Rubber grip:** still or held flippers grip a landing ball, so inlane traps work.
- **Metal rails:** livelier (0.32 → 0.44), so wall flow keeps moving.

---

## 2. Aiming: what a player can do (`aim_atlas.png`)

**Drop-and-flip fan, left flipper** (the right flipper mirrors it), delay after dropping the flipper → shot:

| delay | shot speed | angle | at y=170 | at y=110 |
|---|---|---|---|---|
| 0.04–0.12 s | 470–580 px/s | −31° to −16° | – | – (a weak shot up its own side) |
| 0.20 s | 620 | 0° | x 87 | x 86 |
| 0.28 s | 780 | +5° | 117 | 124 |
| 0.36 s | 960 | +10° | 145 | 158 |
| 0.44 s | 1340 | +9° | 147 | 157 |
| 0.48 s | 1230 | +19° | 194 | 217 (far wall) |
| 0.56 s | 1160 | +27° | 202 | 185 |
| 0.60 s | 1220 | +35° | 174 | 152 (off the far wall) |

- **Range:** each flipper covers from a weak shot up its own side to a strong shot across to the far wall.
- **Strongest shots:** the cross shots, which are also the most repeatable.
- **Coverage:** 494 of 643 spots can be hit more than half the time by an average player with a 14 px target.
- **Reliable lanes:**
  - **Centre:** a column straight up the middle from x ≈ 100 to 140.
  - **Cross diagonals:** from each flipper to the far side.
  - **Low sides:** the lower outer sides from y ≈ 200 down.
- **Hard spots:**
  - **Upper corners:** the corners beside the arch at y 60–180, near the walls, unless the shot reaches them across the table.
  - **Low corners:** the outer corners at y 300–360, near the walls.

## 3. Shot catalogue (mouth lined up with the shot that goes there; avg / pro)

| shot | width 24 | width 28 | width 32 | misses that drain | entry speed p10/p50/p90 |
|---|---|---|---|---|---|
| **side orbit/ramp mouth (40 or 200, y 170), cross shot** | 76 / 99 | 76 / 99 | 82 / 99 | 24–28% | 410–660 / 790 / 1190 |
| centre (y 96), straight up | 77 / 100 | 85 / 100 | 89 / 100 | 14% | 127 / 447 / 573 |
| centre low (y 200) | 83 / 100 | 90 / 100 | 90 / 100 | 22% | 338 / 618 / 1096 |
| low side (70 or 170, y 230) | 53 / 93 | 79 / 100 | 77 / 100 | 26–29% | 220 / 740 / 1127 |
| left/right-centre (94 or 146, y 100) | 37 / 76 | 53 / 93 | 70 / 99 | 22% | 250 / 840 / 887 |
| upper side (66 or 174, y 120) | 19–23 / 45 | 19–29 / 45–57 | 19–32 / 45–57 | 21% | 100–290 / 330–900 |

- **Width:** at least 24 px, 28 normally, 32 for a forgiving feature shot. Under 22 px is a pro-only shot.
- **Alignment:** a mouth lined up with the real shot line is worth about +40 points over one aimed at the flipper. Each 15° of misalignment costs 0–30 points.
- **Orbits:** vertical wall lanes are poor (27% avg at 25 px wide). An orbit mouth must be angled to the cross-shot line, about 25° off vertical at y ≈ 170.
- **Ramp minimum speed:** set it around 350–400 px/s. That rejects the weakest tenth of shots (which brick and come back, as on a real ramp) and admits the rest.
- **Combos:** two crossing ramps at (90,110) and (150,110), each returning to its own side's inlane at ~270 px/s. Each feeds the other flipper 91% of the time (31 of 34 makes) in 2.8 s, so a ramp-to-ramp combo is real.

## 4. Flow components (measured placement rules)

**Pop bumpers** (triangle of three, radius 9):

| centre | spacing | reached by shots | pops per visit | come back to a flipper |
|---|---|---|---|---|
| y = 90 | 32 | 44% | 1.3 | 86% |
| y = 140 | 32 | 42% | 3.7 | 73% |
| y = 190 | 32 | 53% | 3.3 | 64% |

- **Best cluster:** 30–34 px spacing at y 120–150 is the action spot.
- **Safety:** the higher the cluster, the safer the table but the fewer pops. Lower clusters drain more (around 33% go down the middle).

**Scoops / saucers:**
- **Kickout:** at 380 px/s, kicked 50–70° (toward a side and down a wall), the ball is caught on the near flipper 100% of the time from every position tested.
- **Avoid:** never kick straight down the middle.

**Target banks** (three 12 px targets facing the shooter):
- **Side bank, hit by the cross shot:** 82% any target (pro 100%). The far target is the easy one to pick (74%). After a hit only 9% go down the middle (safe).
- **Centre bank:** 90–100% any target, but 46–55% go straight down the middle after a hit. A centre bank is a risk shot and should pay like one.

**Returns:**
- **Inlane delivery:** wire or ramp returns drop onto the inlane guides at ≤ 400 px/s, which gives a 67–100% catch.
- **Avoid:** returns into the middle get only a 44–56% catch.

**Orbits:**
- **Round trip:** a made orbit always comes home to a flipper (100%), in about 3.7 s.
- **Use:** orbits are the safest repeatable shot. Feed them into features with diverters or gates.

**Skill shot (lane tables):**
- **Current behaviour:** at every plunger pull the ball rides the whole arch and drops down the left wall. The pull currently changes nothing.
- **Design rule:** build the skill shot from top rollover lanes the ball drops through, with flipper lane-change (classic), or from a timed shot right after the launch. Do not count on plunger power alone until a launch-guide geometry is built and measured.

**Drains with nothing on the table:**
- **Bare table:** 55% of loose balls go straight down the middle.
- **Current tables:** 30–39%.
- **Target:** about 30–40% with honest saves, through inlane flow, wall kickers and lower-middle rebound posts. Never put anything in the launch window (y ≥ 355 between the flippers).

## 5. The two directions of flow

**Up the table** (the ball is looking for chances):
- **Choices:** every shot line from the measured fan ends in a choice: lane, ramp, orbit, target or scoop.
- **Branches:** put a gate or diverter on at least two of them, so a lit feature changes where the same shot goes.
- **Centre shot:** the easy, short, rewarding one (scoop or feature).
- **Cross shots:** the long, lively, comboable ones (ramps and orbits).
- **Upper corners:** the pro shots, reserved for the big award.

**Down the table** (the table wants it in the drain):
- **Wall flow:** balls come down the walls into inlanes and onto catchable flippers. Reward the inlane with a lane-light or combo window.
- **Middle:** balls falling down the middle meet the bumper cluster's exit, a lower-middle rebound post, and wall kickers. Those are the honest saves.
- **Centre-bank risk:** after a hit, 55% of balls come straight back down the middle. That risk is part of the shot's value.
- **Launch window:** nothing goes there.

## 6. Progression (golden-era grammar, built on the shots above)

- **Skill shot:** on every plunge, with a big award for the lit lane.
- **Lane and bank completion:** completing lanes or banks lights the next feature. Light it on the cross shot, so finishing work on one side sends you across the table.
- **Bonus multiplier:** inlanes and orbits advance it. The bonus counts at the drain.
- **Combos:** ramp to ramp, or orbit to orbit, inside a 3–4 s window (measured loop: 2.8–3.7 s).
- **Extra ball:** lit after a long chain; the shot is the hard upper-corner one.
- **Special:** the pro-only shot.
- **Multiball:** the payoff for the table's main feature, with a ball save.
- **Feature tables** (pool, golf, bowling, arcade, poker, blackjack): the feature *is* the table. Its pieces sit on the measured shot lines over the whole width from y ≈ 60 to y ≈ 300, reaching down toward the flipper launch window. The pinball grammar above only decorates it.
- **Timers:** modes run 20–40 s; hurry-ups count down 10–15 s.
- **Awards:** score the hard shots several times higher than the easy ones (corner 5×, cross 2×, centre 1×). Wizards play the odds.

## 7. Checking a real table

`tools/study/lab tools/out/lab checker` loads every kit table's real geometry and elements and reports:
- **Hit chance:** how often an average and an expert player hit each element, with the better flipper.
- **Drains:** the table's straight-down-the-middle rate.

**Pass criteria:**
- **Main shots:** every feature or main shot is ≥ 60% avg.
- **Award shots:** they sit at 15–40% avg.
- **Unreachable elements:** nothing is under 10% unless it's deliberately decorative.
- **Drains:** the down-the-middle rate is 30–40%.

**Findings before the redesigns** (from the first checker run):
- **ROYAL DRAW:** the five card standups in a row at y 246 were in front of everything else on the table.
- **LEGEND:** the stone-head scoop was hit 13% of the time by an average player, and the left bumper 13%.
- **TWENTY-ONE:** all its shots were reachable (scoop 90%, ramp 97%). The problem was presentation: the ramp didn't visibly lead anywhere.
- **PIXEL PREY:** the arcade game sat far up the table behind clutter.

**After the redesigns** (average / expert player):

**ROYAL DRAW:**
- **DRAW scoop:** centre-low, nothing in front of it: 86 / 100%.
- **Cards:** on the cross-shot lines: 50–98%.
- **Bumpers:** at the top: 54–99%.
- **Drains:** 35% straight down the middle.

**TWENTY-ONE:**
- **Shots:** unchanged (59–98%).
- **Roulette:** the ramp now drops visibly into a roulette wheel at the top of the table.
- **Display:** the score display always says what the shots do.
- **Drains:** 36%.

**PIXEL PREY:**
- **Arena:** the game fills the whole table down to the ground line just above the flippers, with nothing else in the arena.
- **Pieces:** bigger, and formations start lower.
- **Invaders:** classic shield bunkers act as the lower rebounds.
- **Drains:** 35%.

**LEGEND:**
- **Stone head:** 90 / 100%.
- **Ramps:** bridge and labyrinth ramps on the cross shots, 80–81 / 100%.
- **Bridge loop:** the bridge climbs the left side, crosses the top and returns down the right side onto the right inlane (9 of 9 returns trapped on a held flipper), so it loops.
- **Bumpers:** jungle bumpers top left, 66–83%.
- **Glyph banks:** side banks, 39–93%.
- **Drains:** 29%.

**Wall kickers:**
- **Angle:** they stand at 70°. At 60° under a wall lane, they fired the ball straight back up the lane in an endless loop (caught in a ROYAL DRAW trace).
