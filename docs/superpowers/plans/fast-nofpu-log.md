# Fast no-FPU engine: measurements

Every measurement of the plan `2026-12-22-fast-nofpu-engine.md`, newest last.
Emulators: `e4` = FS-UAE A1200, 68030 28 MHz cycle exact, uaegfx (RTG) or AGA; `882` = the same with a
68882; `e1` = A4000/040 (not cycle exact: about 2% noise). BENCH = 12 frames at ticks 300 + 790 i.

## Task 1: baselines (df24821 + BENCH)

- FPU frames md5 `d3d9e2770b3813bf0a54d0e556ca230e`; `build/f881.o` disassembly 39,783 lines (build/baseline/).
- `Mesh BENCH NOFPU` (e4, RTG): **788/50 s** (15.8 s, 1.3 s a frame)
- `Mesh BENCH NOFPU AGA` (e4): **688/50 s**
- `Mesh BENCH` on 882 (68030 + 68882): **301/50 s**
- `Mesh BENCH` on e1 (68040): **365/50 s**
- `Mesh STATS NOFPU AGA FROM 11` (e4):

| pattern | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| fps | 0.5 | 0.5 | 1.1 | 1.1 | 1.1 | 0.7 | 0.6 | 0.6 | 0.7 | 0.6 | 0.5 | 0.6 | 0.9 | 0.8 |

  85 frames in 5361 ticks; ms a frame: scene 1154, to the screen 115, palette 5, show and clear 0.

## Task 2: tables from the PC

- `build/pre.c` from `tools/precalc.c` in 0.3 s; `.rodata` 214,524 bytes: camera 4,801 x 36 = 172,836
  (eye, axes before roll, roll, lon, lat), grids 2,444 points (1 degree: 27 x 65, 5: 26 x 14, 15: 25 x 13)
  = 29,328, maps/coast/river/dots 882 points = 10,584, stars 1,560.
- Deviations from the plan's `PreCam`, each for a measured reason:
  - `alt`, `fogfar`, `gE`, `gEl`, `gLim`, `gTan` follow from the eye at run time (36 instead of 62 bytes).
  - An odd tick takes the midpoint of its two even ticks, not the one before: with the one before, 8 of 99
    test frames differed by 90-150 % (fast camera near the ground).
  - No `zoom` field; the kick's zoom and the wobble's roll change every tick, so the soft copy adds them
    (with the stored spline roll, through the same sine table as `camera()`), else the roll steps of the
    1,024-entry table made odd ticks differ by up to 42 %.
  - `gLon` stored taken into [-180, 180).
- `pre_test`: eye 0.44 units, axes 0.5, lon/lat 0.5/100 degree, fogfar 1e-4, map points 0.5, stars 0.5,
  grid 0.5: all within limits. Soft frames vs float (`cmpframes.py`): median 0.26 %, worst 1.83 %
  (Task 1: 0.46 %, 0.8 %).
- `Mesh` 1,227,120 bytes. `Mesh BENCH NOFPU` (e4, RTG): 789/50 s (the camera was never the cost).
- Profile of the soft copy at the bench ticks (xfloat operations, `cnt/`), the baseline for Tasks 3-5:
  operator+ 18 %, linep 11 %, line2 8 %, projview 6 %, sind 5 %, proj 3 %, seaside 2.5 %; about
  100,000 xfloat operations a frame outside `scene_init`.

## Task 3: integer world, projection, fog

- `proji`/`linepi` (src/fix.h, gfx.c); outline, poly (coast, river), graticule, lights and the stars read
  the tables and run in integers. Deviations: view coordinates in **1/16 m**, not 1/4 m (at 1/4 m a point
  90 m ahead was off by 0.7 px: jitter near the camera); the dot product keeps its 64-bit sum and rounds
  once (`dotv`, 3 `muls.l` + `add`/`addx`). `P2i` has a fourth field, `far` (in front but over 2^sfar
  focal lengths off-axis: kept in view space, the line takes the xfloat path).
- `fix_test` compares with the same camera in double precision (xfloat keeps about 27 bits: 30 cm at
  22,000 km, too coarse as a reference): 74,715 points, worst 0.138 px, depth 0.038 %; 9,572 lines,
  worst fog level 0.011. Soft frames vs float: median 0.27 %, worst 2.87 % (limits 0.5 %, 3 %).
- `Mesh BENCH NOFPU` (e4 RTG): **681/50 s** (788). `Mesh BENCH NOFPU AGA`: **587/50 s** (688).
- Profile (xfloat operations a frame at the bench ticks): 73,353 (about 100,000 before). Top: operator+
  17 %, linep 13 %, line2 9 %, projview 7 %, proj 4 %, seaside 4 %, links 3 %, place 3 %.
- `Mesh` 1,260,080 bytes.

## Task 4: the draw list, no anti-aliasing

- Every line of the soft copy ends in `line2i`: clipped as before, rounded to pixels, appended to `dl[dl_cur]`
  (`src/dlist.h`); `scene_draw` plots the list into the chunky buffer (`dl_plot`, Bresenham, w runs across)
  unless `dl_keep` is set (AGA, Task 6). The scene sets `layer` per group as the plan lists.
- `host` writes raw 8-bit frames with `MESH_RAW=1`; `cmpframes.py --noaa`: a lit pixel (level 4+) of either
  stream needs a pixel of the other, of any level, within 1 px (anti-aliasing shares a level over two
  pixels, so a counterpart may be dimmer than 4; with "level 4+ on both sides" the AA float frames
  scored a 10.8 % median against themselves without AA). Sensitivity: the float frames against
  themselves 2 ticks later: median 3.6 %, worst 69 %.
  - against the Task 3 (anti-aliased) soft frames: median 0.00 %, worst 0.59 %
  - against the draw-list soft frames: **median 0.00 %, worst 1.26 %** (limits 1 %, 4 %)
- `Mesh BENCH NOFPU` (e4 RTG): **624/50 s** (681). `Mesh` 1,257,232 bytes.
- `Mesh STATS NOFPU` (e4 RTG, whole demo): 202 frames in 9,588 ticks; ms a frame: scene 897, to the
  screen 51, palette 5.

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| fps | 2.0 | 1.9 | 1.8 | 1.1 | 0.9 | 1.3 | 1.0 | 1.1 | 0.7 | 0.7 | 0.7 | 0.6 | 0.7 | 1.3 | 1.3 | 1.1 | 0.7 | 0.7 | 0.9 | 0.9 | 0.6 | 0.7 | 0.7 | 0.7 | 0.9 |
