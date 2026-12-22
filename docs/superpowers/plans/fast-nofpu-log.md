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

## Task 5: profile, integer builders, visible lists

### Step 1: profile (after Task 4)

xfloat operations a frame at the bench ticks (counter on `host_xf`): 73,349. Top 10 by operations:
operator+ 17.3 %, linep 12.7 %, line2 9.0 %, projview 7.0 %, proj 4.2 %, seaside 4.0 %, links 3.1 %,
place 3.0 %, sub 2.6 %, mul 2.5 % (then text 2.5, sn 2.3, ss 2.2, dot 2.1, sketch 2.0).

The counter attributes an operation to the function that does it, not to the builder that asks for it,
so the time per part of `scene_draw` was measured on the emulator: `Mesh BENCH STATS NOFPU AGA` (e4,
E clock around each part, 12 bench frames; bench 564/50 s). ms a frame at 28 MHz:

| part | ms | part | ms |
|---|---|---|---|
| links | 203.6 | figures | 40.0 |
| seaside + maps (coast, river) | 126.5 | outlines + grid | 36.9 |
| nodes (node, label) | 126.5 | polder | 35.7 |
| plot (chunky, goes on AGA in Task 6) | 72.8 | pings | 29.7 |
| mills + cities | 63.9 | space | 17.6 |
| camera + place | 40.2 | sky 11.9, words 8.4, palette 6.3, lights 2.6 | |

Total 941.5 ms a frame (bench total by the same clock). An xfloat operation costs far more than the
counter's estimate (about 13 us a frame-average operation against 5.7 assumed): the builders, not the
bulk tables, are where the time goes. The 15 fps goal at 50 MHz is 119 ms a frame at 28 MHz.

### Step 4 (done before steps 2-3: the profile puts the builders first): integer builders

Each followed by the soft-against-float frames (`--noaa`, 99 frames: median 0.00 %, worst 1.38 % every
time) and `Mesh BENCH STATS NOFPU AGA` on e4 (ms a frame at 28 MHz, 12 bench frames):

| change | bench (1/50 s) | total ms | part that moved |
|---|---|---|---|
| Task 4 | 564 | 941.5 | |
| `proj(V)` through `proji`, `linep` through `linepi` when both ends are on a 16.16 screen | 531 | 885.3 | all a little |
| `links`: arcs, `vis`, packets in integers (`arci`, `visi`, `leni`) | 459 | 766.3 | links 204 -> 71 |
| `node`: the pose in view space, `npt` in integers | 456 | 760.8 | nodes 127 -> 103 |
| `text`: strokes in 16.16 | 452 | 754.2 | nodes 103 -> 80, labels 15.5 |
| (`-Os` for the soft copy: 953 ms; `-O2`: 764 ms; kept `-Ofast`) | | | |
| `seaside` (waves through `sini`, dunes and grass cached), `polder`, `mill`, `box` (local origin `lo()`) | 374 | 624.8 | seaside 116 -> 41, polder 32 -> 11, mills+cities 56 -> 26 |
| `node` on `P2i` throughout, `sketch` in 16.16, `ring`/`wave`, `sky` | 337 | 563.1 | nodes 80 -> 57, figures 39 -> 24, pings 27 -> 10, sky 12 -> 4 |

Found on the way: the wave phase in 16.16 overflowed past T = 100 (frames 89-98 at 6-13 %); phases are
now taken modulo one turn first (`phase16`).
| rim of the Earth in `space()` through `lo()` | | | space 16 -> 6 (with the runs below) |

### Steps 2, 3, 3b: visible runs and the outlines per zoom band

- `precalc` now runs the demo twice: the camera pass as before, and (in a child process, from a fresh
  start: a second `mod_init` + `scene_init` in the same process does not replay the same demo, alt came
  out at 6 km where the first pass had 128) every tick once more for the visibility.
- Bands: `alt` in [2^b, 2^(b+1)) km, one per slot of 8 ticks (from the slot's lowest alt: the frame's own
  alt could change band within a slot, the runs are per slot). Douglas-Peucker in world coordinates,
  0.5 px at the band's lowest alt for 480 x 1.035 focal (640x480 and the kick zoom). **Result: nothing to
  simplify.** The outlines are already at that resolution: of 32 bands visited, 29 keep every point; NL
  loses 1 and 4 points (bands 10, 11), the world 1 (band 14). Those 3 bands get their own table, the rest
  point at the full one. Test (soft copy with and without, `--limits 0.2 1`): median 0.00 %, worst 0.00 %.
  Lines and vertices a frame (host stats at the middle of each pattern, full | simplified):

  | pattern | 10 | 11 | 12 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|
  | lines | 963/962 | 1979 | 1156 | 1222 | 1293/1292 | 1031 | 886 | 1543 | 1798/1797 | 1031 | 918 | 960 |
  | vertices | 902/901 | 1097 | 836 | 517 | 1047/1046 | 677 | 704 | 1105 | 972/971 | 1023 | 805 | 804 |

- Visible runs: per slot and outline table (nl, Europe, world, coast, river) the runs of points whose
  lines can be on screen (10 % margin, an end behind the eye counts) with both ends in front of the
  horizon: 9,998 runs. Grids, dots and stars have none: the grid is already a window around the
  camera's lon/lat (at most 19 x 13 points), the dots cost 2.8 ms in all, and a star is rejected with
  3 multiplies. `pre_test` checks every tick of 200 random slots (in a child process): 121,614 outline
  points on screen with a drawn neighbour, 0 outside a run. (The test was written with the tables, not
  run failing first.)
- `Mesh BENCH STATS NOFPU AGA`: **329/50 s, 548.5 ms a frame** (outlines+grid 39 -> 33, space 16 -> 6).

### Where Task 5 stops

941.5 -> 548.5 ms a frame at 28 MHz (bench 564 -> 329), soft frames against float unchanged
(median 0.00 %, worst 1.38 %). Not converted, each still worth more than 3 %: what is left of `links`
(74 ms: per link `len`, `ss`, `hash` in xfloat, a square root per segment), `node` (57 ms: the
xfloat mood and pose terms), `place` (with the camera, 40 ms) and the integer pipeline itself
(`proji` + `linepi` + `line2i`, about 2,000 cycles a line: the 500 points of the integer `seaside` still
take 40 ms). They go to Task 7, which profiles again. Without the chunky plot (72 ms, gone on AGA in
Task 6) the CPU frame is 476 ms at 28 MHz: 267 ms at 50 MHz, 3.7 fps; the goal is 66.7 ms.
`Mesh` 1,341,228 bytes (tables: build/pre.c 652 KB of source).

## Task 6: AGA: blitter lines in layered bitplanes

- `tools/layer_test` (written together with `layers.c`): 1,478 lines through `blit_setup` + `model_line`
  (the UAE line algorithm) against a plain Bresenham with the blitter's rule: identical; plane values
  and palette against the design table: ok. In `tools/test.sh`, with `MESH_LAYERS=1 host_xf` at
  320x200 (every 97th tick, every line and its second line inside the screen): ok.
- Film of the whole demo through the PC model (`make layers`): `build/layers.mp4`, 640x512, 9,600
  frames, 192 s, 61 MB.
- Host model at PAL 320x256 and NTSC 320x200, every 7th tick (1,372 frames each): all lines inside the
  screen, rc 0; the NTSC frames look right.
- Emulator e4 `Mesh NOFPU AGA SHOW` (bench ticks, each frame held 4 s) screenshots against the PC
  model's frame (lit pixels without a counterpart, best of +-1 px offset): ticks 14 0.07 %, 18 1.63 %,
  22 1.27 %, 26 0.46 %, 30 0.00 %, 34 0.06 %, 38 0.01 %, 42 0.57 %, 46 0.31 %, 50 0.31 %, 54 0.05 %,
  58 0.05 %. The two over 1 % are the screenshot's 2.65x scaling (diff image: one-row shifts along
  near-horizontal lines; no line missing or extra).
- Quit test (e4, `Run Mesh NOFPU AGA`, `Wait 15`, `Break 2`, `Avail`, twice): no guru, Mesh ends.
  Before the first run chip in use 21,960, fast 415,992; after run 1 and after run 2 both chip 63,520,
  fast 419,528. **Not within 1 KB of before the first run** (+41.5 KB chip, +3.5 KB fast) but the
  same after every run: OS state the first screen open leaves (fonts, layers, the screen mode's
  structures), no per-run leak. Found on the way: CTRL-C was only checked while waiting for a tick, so
  a frame slower than a tick never saw it (old bug, all copies): now checked every frame.
- `LOOP FROM 24` for 30 s: the credits at 10 s, then the demo restarts at tick 0 (beach and hero right
  at 22, 30 and 38 s). "Loops at least twice in 30 s" cannot happen: a loop restarts the whole 192 s
  demo, not the pattern.
- Memory rule: `AllocMem`/`AllocVec` in `amiga.c`: music `MEMF_CHIP` (Paula), pointer sprite `blank`
  12 bytes `MEMF_CHIP|MEMF_CLEAR` (sprite DMA), `was[]` `MEMF_ANY` (only the FPU AGA path),
  `fbmem` and `cell` `MEMF_ANY` (not allocated on the blitter path), bitplanes from
  `OpenScreen`/`AllocScreenBuffer` (OS, chip). Draw lists, the `bltnode` and the queue state are static
  data; `Mesh` has no chip hunk (`hunktool info`: CODE, DATA, DATA, BSS, none CHIP). The CPU never
  writes the bitplanes: the clear is a blitter D-only blit per plane over the rows the list two frames
  before drew.
- `Mesh BENCH STATS NOFPU AGA` (blitter path): **280/50 s, 465.7 ms a frame** (Task 5: 329/50 s,
  548.5 ms, chunky plot + c2p). The chunky plot is gone, but `camera+place` went from 40 to 114 ms:
  the QBlit interrupts land in the first part of the scene. 1,062 blits a bench frame (931 lines;
  host count): about 57-70 us, 1,600-2,000 cycles at 28 MHz, per blit for the interrupt and
  graphics.library's queue. Kept as the plan says; Task 7 looks at it.
- Full demo, `STATS NOFPU AGA` (28 MHz e4; cpu = scene time a frame incl. the blit interrupts,
  blitter = the list's start to its end, both measured; 50 MHz = 10000 / max(cpu x 28/50, blitter)):

  | pattern | fps 28 MHz | cpu ms | blitter ms | fps 50 MHz est. |
  |---|---|---|---|---|
  | 0 | 4.8 | 196 | 47 | 9.1 |
  | 1 | 5.4 | 173 | 31 | 10.4 |
  | 2 | 4.6 | 203 | 36 | 8.8 |
  | 3 | 3.1 | 307 | 49 | 5.8 |
  | 4 | 2.6 | 369 | 68 | 4.8 |
  | 5 | 2.6 | 346 | 72 | 5.1 |
  | 6 | 2.8 | 341 | 41 | 5.2 |
  | 7 | 2.3 | 404 | 64 | 4.4 |
  | 8 | 1.4 | 570 | 134 | 3.1 |
  | 9 | 1.5 | 530 | 92 | 3.3 |
  | 10 | 1.5 | 569 | 97 | 3.1 |
  | 11 | 1.1 | 613 | 103 | 2.9 |
  | 12 | 1.5 | 527 | 106 | 3.3 |
  | 13 | 3.1 | 307 | 52 | 5.8 |
  | 14 | 3.2 | 289 | 44 | 6.2 |
  | 15 | 2.9 | 318 | 56 | 5.6 |
  | 16 | 1.8 | 511 | 121 | 3.4 |
  | 17 | 1.6 | 505 | 107 | 3.5 |
  | 18 | 1.8 | 513 | 144 | 3.4 |
  | 19 | 1.6 | 559 | 114 | 3.1 |
  | 20 | 1.3 | 693 | 133 | 2.5 |
  | 21 | 1.0 | 730 | 163 | 2.4 |
  | 22 | 1.5 | 585 | 133 | 3.0 |
  | 23 | 1.6 | 515 | 112 | 3.4 |
  | 24 | 1.6 | 530 | 120 | 3.3 |

  456 frames in 9,579 ticks. Parts (ms a frame): camera+place 100.4, seaside+maps 50.5, links 49.2,
  nodes 48.1, mills+cities 41.9, outlines+grid 22.7, labels 12.9, polder 11.7, figures 10.5, words 7.5,
  pings 7.1, palette 6.4, sky 4.3, space 3.6, lights 1.1; to the screen (wait + start) 23.
  Every pattern is CPU-bound (cpu x 28/50 > blitter everywhere). The blitter column is wall time and
  holds the per-blit interrupt latency too (CPU-speed dependent), so the chip's own share is less.
  (First full run read 0 ms blitter: `bq_time` was read after the next list had started; it now keeps
  the time of the list before.)
- `tools/test.sh`: all ok (99 frames soft vs float median 0.00 %, worst 1.38 %; layers ok);
  `tools/baseline.sh check`: ok.
