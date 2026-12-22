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
