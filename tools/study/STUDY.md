# How the ball moves on PINMANTIS: flow study notes

The test table is a bare cabinet (arch, side walls, inlane guides, funnel and two real
flippers, nothing else) running the real engine: gravity 500 px/s², rolling drag 58 px/s²,
flippers 7000 rad/s² up to 36 rad/s. Scale: 1 px ≈ 2.1 mm, so the table is about 1 m long.
`tools/study/build.sh && tools/study/study tools/out/study && python3 tools/study/report.py`
reproduces everything here. The pictures and raw CSVs are in `tools/out/study/`.

## 0. A bug the study found first: the cradle

With a flipper held up, the ball came to rest balanced on top of the flipper's pivot cap,
because the inlane guide ended short of the pivot. Dropping the flipper doesn't move the
pivot, so the ball stayed there, and re-flipping fired a weak 250 px/s shot off to the left.
Drop-and-flip aiming was impossible.

The fix moves the guide's end to 10 px straight above the pivot. Measured after the fix:
- **Cradle position:** the ball rests 5 px out along the flipper's rubber.
- **Drop pass:** dropping the flipper rolls the ball to mid-flipper in 0.39 s, which is real-machine timing.

The pool table had the same flaw and got the same fix.

## 1. Aiming: the drop-and-flip fan (left flipper; the right flipper mirrors it)

| delay after dropping | leaves at x | angle (0 = straight up, + = rightward) | speed px/s | x at y=200 | x at y=100 |
|---|---|---|---|---|---|
| 0.10 s | 78 | −19° | 490 | 38 | – |
| 0.20 s | 91 | 0° | 640 | 92 | 93 |
| 0.30 s | 102 | +10° | 870 | 138 | 160 |
| 0.40 s | 111 | +9° | 1340 | 141 | 160 |
| 0.50 s | 132 | +28° | 1100 | 212 | 189 |

- **Aim range:** a player can steer the left flipper from up the left side, through straight up the middle, to across the table to the right side. The same holds mirrored for the right flipper.
- **Cross shots:** the strongest, most repeatable shots go across the table. The left flipper owns the right half above y≈250, and the right flipper owns the left half.
- **Live shots:** 359 shots, flipped at varied timing without a cradle.
  - **Angle:** median +4°, with 80% between −21° and +70°.
  - **Speed:** median 1170 px/s, 90th percentile 1580.
  - **Reach:** 76% reach the top arch.
- **Design rule:** every major target needs a cradle line from at least one flipper. Lines run from a flipper's sweet spot (x ≈ 90–130, y ≈ 395) to the target. Cross lines are easiest.

## 2. Where the ball goes (`2_up_cyan_down_red.png`)

- **Going up:** shots fan up the middle and across. Most hit the upper arch or the opposite side wall. The arch then throws them around and down the far wall (a natural orbit).
- **Coming down:** falling balls hug the side walls, run onto the inlane guides and reach the flippers. Balls that come down the middle half fall between the flippers.
- **No help:** with nothing on the table, 55% of loose balls go straight down the middle (SDM).

## 3. One obstacle at a time

Each cell below gives the share of shots that hit the obstacle, and the change in straight-down-the-middle drains (negative means it saves balls).

**Posts** (radius 7):
- **Against the side walls:** hit by 30–40% of shots at any height. Those spots sit on the natural wall flow, the classic home for orbits, lanes and standups.
- **Mid-table, above y=200:** hit by only 10–20% of unaimed shots. Targets there must be aimed at; that is fine for featured shots, but they rarely get hit by accident.
- **Upper third (y < 120):** barely change drains (−1 to −3 points). Decoration up there is free.
- **Lower half (y 240–340):** this is where outcomes change. Posts in the lower-middle (x 105–135) save 10–11 points, and posts near the walls save up to 13.

**Leaning bars:**
- **Effect:** they behave like posts with a stronger effect on drains (−10 to −16 points in the lower half).
- **At y=370, centred:** saves up to 20 points, but blocks 80–90% of shots.
- **Design rule:** nothing goes in the flippers' launch window, the band from y ≈ 355 down to the flippers and x ≈ 75–165.

**Lane mouths** (share of unaimed shots that enter):
- **Width:** below 22 px (about 1.7 balls) almost nothing enters. At 26–30 px, side lanes and orbits take 25–35% of shots and centre lanes 15–25%. Aimed shots do much better.
- **Design rule:** lane and ramp mouths are at least 26 px wide (two balls), angled at the flipper that is meant to shoot them, which is usually the opposite one.

**Kickers above the flippers** (two angled kickers, shots hit % / drains %):
- **Classic position (x 45–60, y 325–350):** cuts drains from 55% to 24–40%, but sits in the shot path (80–100% of shots hit it). That is the "blocks everything" problem.
- **Short, against the walls (x 30, y 300, length 30):** cuts drains to 43% with no blocking of aimed shots. That is a fine compromise.
- **Design rule:** save balls with wall kickers, inlane returns and lower-middle rebound posts. Never put anything in the launch window.

## 4. Design rules from the study

1. **Up the table:** give the rising ball branching choices along the measured shot lines.
   - **Centre:** one or two featured shots straight up the middle.
   - **Cross shots:** one per flipper, to the opposite side.
   - **Orbits:** along both walls, fed by the arch.
   - **Gates:** some branches are gated (lit or locked), so the choice matters.
2. **Down the table:** the table pulls the ball to the drain, and the design offers it rebounds on the way.
   - **Wall flow:** wall-hugging balls run home through inlanes onto the flippers (catchable).
   - **Middle:** balls falling down the middle meet rebound posts and kickers in the lower half, but never in the launch window.
3. **Feature tables:** the feature game is the table. Its pieces sit where the shot fan actually goes: the whole width between y ≈ 60 and y ≈ 300, reaching down to the flipper launch window.
4. **Lanes:** at least 26 px wide, aimed at their flipper.
5. **Upper third:** cheap to fill and safe; it barely changes drains.
6. **Lower half:** every obstacle there changes drains, so place each one on purpose.
