# Fast no-FPU engine: measurements

Every measurement of the plan `2026-12-22-fast-nofpu-engine.md`, newest last.
Emulators: `e4` = FS-UAE A1200, 68030 28 MHz cycle exact, uaegfx (RTG) or AGA; `882` = the same with a
68882; `e1` = A4000/040 (not cycle exact: about 2% noise). BENCH = 12 frames at ticks 300 + 790 i.

## Summary (12-23, end of Task 9)

**The 15 fps floor is not reached.** At the 50 MHz estimate (e4 CPU ms x 28/50) the no-FPU AGA copy
runs 2.9 to 12.3 fps (Task 1: 0.5 to 1.1 fps at 28 MHz in patterns 11-24, Task 7: 2.2 to 10.2 at 50 MHz);
every pattern is CPU-bound, the heaviest (11, 20, 21) need 510-600 ms of CPU a frame at 28 MHz against a
budget of 119 ms. The table per pattern is under Task 9.

| change (ms a bench frame of scene CPU at 28 MHz, parts sum) | before -> after | precision |
|---|---|---|
| `sind()` table, `ss()` in 2.30 | 333.1 -> 327.0 (-1.8 %) | unchanged |
| 1: cull objects by the view | 327.0 -> 324.4 (demo scene -4.3 %, patterns 3-7 up to -23 %) | unchanged |
| 4 + 2: line pipeline, seaside and polder in view space | 324.4 -> 311.6 (-3.9 %) | 0.11 / 0.25 % worst vs before |
| (a): the CPU feeds the owned blitter | bench 422-446 -> 395 ms total; CPU a frame 369 -> 332 (-10 %) | the same |
| 6: links in view space | 311.5 -> 297.7 (-4.4 %) | unchanged |
| 7: node pose in view space | 297.7 -> 276.7 (-7.1 %) | unchanged |
| 3b/3c: level of detail for link arcs, far nodes | 276.7 -> 260.9 (-5.7 %) | film diff median 0, worst 0.06 % |
| not kept: 5 (-0.4 %), 9+10 (-0.7 %), 3a (0), (b)+(c) (-1.5 %), `ss` reciprocal (+0.6 %); 8 and 3d not built | | |

Soft against float throughout: median 0.00-0.02 %, worst 1.38 % (frame 49). FPU and 68881 copies
unchanged (`baseline.sh check`, e1 366/50 s, 882 301/50 s). Sizes: Mesh 1,402,644, Mesh.packed 560,816,
Mesh.adf 901,120 bytes; the floppy boots into the demo at 85 s. Left: the line path (`bq_start`,
`line2i`, `linepi`: 36 % of the profile), the copper feed (est. 2-10 ms), streaming, LOWDETAIL, a run
on a real 50 MHz card (e4's fast RAM is Zorro III speed); CI not run (it runs when Paul pushes).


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

## Task 7: the hot loops (stopped at the stop condition: Paul decides)

Read first (Step 1b): `amiga-bootcamp/17_demoscene/3d_rendering.md`, `timing_optimization.md`,
`copper_effects.md`. Techniques that apply here: blitter-CPU interleaving / keeping the blitter busy
without waiting on it, register-resident code (no stack calls), table set-up of the line blits;
reciprocal tables do not (the projection already does one `muls.l`/`divs.l` pair a coordinate in
inline asm, `muldiv`); copper effects have nothing to give this scene.

### Step 1: profile (Task 6 end; bench 458.2 ms a frame at 28 MHz)

- The blitter path's CPU cost: the same bench without starting any blit 371.3 ms, so the blits cost
  87 ms a frame (1,062 blits: 82 us each, in QBlit interrupts).
- Where a blit's cost goes (e4 microbenchmarks, 10,000 each, the 8-plane screen on): a chip register
  read or write 1.09 us; the 17 register writes of a line blit 9.6 us; `WaitBlit` on an idle blitter
  3.8 us; `layer_value` + `blit_setup` (C calls) 34 us. Blitter fed synchronously at the frame end
  (`-DBLITSYNC`) 489.0 ms; the same without writing BLTSIZE (CPU only) 475.1 ms: the blitter's own
  work is about 14 ms of the 115, the rest is the CPU feeding it. PC count: 1,161 blits and 10,800
  pixels a frame, 9.3 pixels a blit.
- xfloat operations (PC counter with 68030 weights, bench ticks): about 140 ms of the frame;
  `operator+` (not inlined) 15.4 % of that, about 6 % of the frame; every other function under 5 %
  of the frame (`place` 8.7 % of the operations, 3.3 % of the frame; `ss` 2.4 %; `linepi` 2.2 %).
- Over 5 % of the frame: the blitter feed (17-19 %) and the xfloat add (about 6 %). Nothing else:
  the rest of the scene is spread over many small functions (links 71-81, nodes 55-66 ms a frame
  in parts, each a mix of xfloat terms and the integer pipeline, already inline asm where it counts).

### Step 2: changes (bench `BENCH STATS NOFPU AGA`, ms a frame at 28 MHz; QBlit runs vary about 2 %)

| change | technique | bench | kept |
|---|---|---|---|
| Task 6 end (QBlit, set-up in the interrupt) | | 458.2 (274/50) | |
| feed from the scene: a poll with every line added, `OwnBlitter`/`DisownBlitter` a blit, no interrupt | keeping the blitter busy without waiting on it | 482.0 (289/50) | no: polls find the blitter busy, the rest is fed at the end (61 ms) |
| same, poll every 8th line | | 481.2 | no |
| same, without Own/Disown (measuring only) | | 475.8 | no (Own/Disown cost 6 ms) |
| xfloat `operator+` always inline (poll feed) | register-resident, no stack call | 470.7 (283/50): -2.3 % | yes |
| `layer_value`, `blit_setup` inline in `layers.h`, row offset by `mulu.w` (poll feed) | octant set-up inline | 455.9 (274/50): -3.1 % | yes |
| all register sets in one tight pass at the frame end, the feed only writes registers (poll feed) | blit table | 443.7 (266/50): -2.7 % | no, see below |
| that table with the QBlit feed | | 398-421 | no: wrong, draws nothing |
| **QBlit feed of Task 6 + the two kept changes** | | **435.0 (261/50), 450.4 (270/50)** | **yes** |

The table with QBlit looked fastest but drew nothing: the node function was called twice a list
(the first two clears) and then the cleanup came (`SHOW` screenshots: stripes, then #80000004; a
counter: 24 calls in 12 frames). Not understood: the same function body fed by polling draws right
(screenshots 0.00-1.63 % as Task 6), the same QBlit set-up with the Task 6 function draws right. The
poll feed with the table and the QBlit feed without it are equal on the bench (443.7 against
435.0/450.4); the plan says QBlit, so QBlit stays and the table goes.

Net: 458.2 -> about 443 ms a frame at 28 MHz (-3 %, inside the noise of one QBlit run). `Mesh`
1,394,320 bytes (1,349,968 without the inlined add: +44 KB).

### Step 3: the stop condition

Full demo, `STATS NOFPU AGA`, e4 28 MHz, the kept build: 475 frames in 9,587 ticks; scene 370 ms a
frame, to the screen 19. Columns: cpu = the scene plus `blitter()` (its passes over the list, the
palettes, any wait; Task 6's table left `blitter()` out), measured; blitter (queue) = the QBlit list
from start to cleanup, interrupts included, measured; blitter alone = the list fed at once at the
frame end (`-DBLITSYNC`, the poll + table build, its CPU feed between blits included), measured;
50 MHz = 1000 / max(cpu x 28/50, blitter alone), estimated.

| pattern | fps 28 MHz | cpu ms | blitter (queue) ms | blitter alone ms | cpu x 28/50 | fps 50 MHz est. | bound |
|---|---|---|---|---|---|---|---|
| 0 | 5.0 | 201 | 44 | 21 | 113 | 8.9 | CPU (5x) |
| 1 | 5.5 | 176 | 30 | 17 | 99 | 10.1 | CPU (6x) |
| 2 | 4.8 | 210 | 34 | 19 | 118 | 8.5 | CPU (6x) |
| 3 | 3.2 | 310 | 46 | 26 | 174 | 5.8 | CPU (7x) |
| 4 | 2.6 | 376 | 64 | 30 | 211 | 4.7 | CPU (7x) |
| 5 | 2.8 | 352 | 68 | 32 | 197 | 5.1 | CPU (6x) |
| 6 | 2.8 | 345 | 39 | 22 | 193 | 5.2 | CPU (9x) |
| 7 | 2.4 | 393 | 52 | 38 | 220 | 4.5 | CPU (6x) |
| 8 | 1.6 | 568 | 117 | 57 | 318 | 3.1 | CPU (6x) |
| 9 | 1.5 | 565 | 112 | 63 | 316 | 3.2 | CPU (5x) |
| 10 | 1.5 | 596 | 106 | 61 | 334 | 3.0 | CPU (5x) |
| 11 | 1.3 | 639 | 99 | 86 | 358 | 2.8 | CPU (4x) |
| 12 | 1.6 | 559 | 116 | 64 | 313 | 3.2 | CPU (5x) |
| 13 | 3.1 | 308 | 47 | 22 | 172 | 5.8 | CPU (8x) |
| 14 | 3.5 | 291 | 42 | 23 | 163 | 6.1 | CPU (7x) |
| 15 | 2.9 | 323 | 52 | 26 | 181 | 5.5 | CPU (7x) |
| 16 | 1.8 | 538 | 109 | 49 | 301 | 3.3 | CPU (6x) |
| 17 | 1.8 | 535 | 128 | 59 | 300 | 3.3 | CPU (5x) |
| 18 | 1.9 | 508 | 118 | 56 | 284 | 3.5 | CPU (5x) |
| 19 | 1.6 | 573 | 117 | 51 | 321 | 3.1 | CPU (6x) |
| 20 | 1.3 | 699 | 126 | 69 | 391 | 2.6 | CPU (6x) |
| 21 | 1.3 | 795 | 176 | 82 | 445 | 2.2 | CPU (5x) |
| 22 | 1.5 | 576 | 115 | 61 | 323 | 3.1 | CPU (5x) |
| 23 | 1.6 | 548 | 125 | 62 | 307 | 3.3 | CPU (5x) |
| 24 | 1.7 | 537 | 111 | 66 | 301 | 3.3 | CPU (5x) |

**Every pattern is below 15 fps at the 50 MHz estimate (2.2 to 10.1 fps), and every one is CPU-bound,
by 4 to 9 times the blitter's time.** No function over 5 % of the frame is left that asm can take on:
the scene's time is spread over thousands of xfloat terms (about 140 ms a frame in all, each operation
already a few instructions: `muls.l`, `bfffo`) and the integer pipeline (`proji` + `linepi` +
`line2i`, inline asm where it multiplies and divides). Single-plane values (Paul's fallback) would
not help any pattern now: none is blitter-bound. In the limit of a fast CPU three patterns would be:
11 (86 ms), 21 (82 ms) and 20 (69 ms) are over the 66.7 ms of 15 fps with the blitter alone at 28 MHz
feeding; there fewer blits (single-plane values, about 1.1 blits a line now) would help, but most of
the blitter-alone time is the per-blit feed (about 14 ms of the 115 on the bench is the blitter's own
work), so a 50 MHz CPU feeding faster helps those more.

What is left is the size of the work: about 389 ms of CPU a frame at 28 MHz (scene 370, `blitter()`
19) against 119 ms at 28 MHz for 15 fps at 50 MHz: 3.3 times too slow in the average frame, 6.7
times in pattern 21. The
options are Paul's: streaming precomputed screen coordinates, `LOWDETAIL`, or converting what is
left of the xfloat scene (links, nodes, place: about 165 ms of the 443 ms bench frame) to the integer world.

Caveat, not verified: e4's 68030 runs its code from Zorro III fast RAM (`zorro_iii_memory`), on an
A1200 a slow bus in cycle-exact mode; a real 50 MHz accelerator has 32-bit RAM on its own bus.
`layer_value` + `blit_setup` took 950 cycles in the microbenchmark, about twice what the instructions
would take with the caches. So the estimates may be pessimistic, perhaps by up to 2 times; an attempt
with processor-slot RAM (`uae_mbresmem_high_size`) did not boot (Kickstart does not add it without
an accelerator ROM). Real hardware or an accelerator config would settle it.

Tests (this task, once): `tools/test.sh` all ok (tables, integer projection, xfloat, frames at all
sizes, soft against float median 0.00 % worst 1.38 %, layers, c2p); `tools/baseline.sh check` ok.
Emulator `BENCH SHOW` screenshots of the kept code against the PC model: 0.07 %, 1.63 %, 1.27 %,
0.46 % (the first four ticks; as Task 6).

## Fixed point (Paul 12-23: replace xfloat, lose a little precision, save cycles)

### A steadier bench: `-DBENCHWAIT`

`BENCH STATS NOFPU AGA` varies by 2 % because the blitter of the last list is fed by QBlit
interrupts while the next scene runs: they land in "camera+place" (97.6 to 112.4 ms in four runs of
the same code). A build with `-DBENCHWAIT` waits for each bench list before the next scene
(`amiga.c`, the bench loop only), so no part holds feed time. Then camera+place is 38.1 ms in both
runs and every part repeats within 0.2 ms. The measure for a change from here on is the sum of the
parts (the scene's CPU time a bench frame, 28 MHz), two runs each; the plain bench total is logged
beside it.

| build | parts sum, run 1 / 2 | plain bench total, run 1 / 2 |
|---|---|---|
| 4a56250 (Task 7) | 333.2 / 333.0 ms | 450.5 / 442.7 ms (BLITSYNC build), 434.9 / 442.6 ms |

### 1. `sind()` from a quarter-wave table, `ss()` in 2.30

`sind()` (the figures and the maps; Taylor series in xfloat) now reads a 1026-entry quarter wave in
2.30, built at start from the old series, linear between entries: about 2 m on the Earth's radius.
`ss()` keeps its one divide, the smooth step is two `mulhi` in 2.30.

| | parts sum | figures | nodes | words |
|---|---|---|---|---|
| before | 333.1 ms | 23.6 | 54.9 | 6.8 |
| after | 327.0 ms | 20.4 | 54.0 | 6.5 |

-6.1 ms (1.8 % of the scene). Precision: soft against float frames median 0.00 %, worst 1.38 %
(frame 49), as before. Kept (the coordinator: what was converted and measured a gain stays; the
figures' `sind()` goes with proposal 5 of `docs/maths-nofpu.md`).

### Paul's maths review: `docs/maths-nofpu.md` (Fable, 12-23)

The coordinator: take its ten proposals (numbered as its ranked table) part by part, measured, before
more one-to-one conversion; links, place, node, crowd/surf and the figures' `sind()` are replaced by
proposals 5-7, not translated.

A tool for this: `-DPROF` (amiga.c) samples the PC 4000 times a second during `BENCH` from CIA-B
timer B (the level 6 frame on the supervisor stack) into `SYS:prof.bin`; a script maps the PCs to the
elf's symbols. First profile (BENCHWAIT bench, 37,340 samples; "supervisor" is the idle wait for
the blitter and the QBlit feed): `line2i` 10.6 %, `links` 5.5, `place` 5.4, `viewi` 4.2, `linepi`
6.3 (two clones), `projvi` 3.0, `arci` 2.9, `seaside` 2.6, `blitter()` 2.4, `node` 2.3, `ss` 1.7,
`bq_start` 1.4, `lo` 1.3, `palette` 1.3, `text` 1.3, `npt` 1.3; supervisor 22.9, ROM 1.8. The
line pipeline (`viewi` .. `line2i`, the list, the feed set-up) is about 30 % of the samples.

### Proposal 1: cull whole objects by the view (run-time form b)

`seeni(p, r, s)`: the object's middle to view space, then a sphere of radius r (with 2r against the
sides' slant) and s pixels of slack (pens, text; the shear's band when shearing) against the four
sides and the near plane. Used for: mills (1.7 x size from the foot, after `lo_set`), cities
(3.25 km), Rotterdam (6.5 km), the nodes' bodies (5 sizes, 64 + H/8 px for the "?" and the hearts;
the label keeps its own test), whole link arcs (the chord from its middle covers the Earth's bend,
the hang and the packets). Link points the Earth hides are not projected; figures whose drawing box
is off screen are not sketched.

Not done of proposal 1: the per-slot object bits from the PC (form a), the graticule window, and
skipping the pose in `place()` for nodes nobody sees (their tips feed the links).

Exactness: the PC renderer (host_xf) against the one before, every 7th tick at 320x256, every 13th
at 640x480, every 29th at 1280x720: all frames the same but 14, 21 and 14 frames where only pixels
were removed, 1-12 of them: a 2 px TEXT diamond. That is the antenna tip of a node behind the eye
(view z -4.8 km, -3.6 km), which `node()` drew at its view coordinates as if they were the
screen's (top left, once mid-screen at 1280x720): an old artefact the cull removes. Soft against
float frames: median 0.00 %, worst 1.38 %, as before.

| | parts sum (BENCHWAIT), run 1 / 2 | mills+cities | links | nodes |
|---|---|---|---|---|
| before (cbbd550) | 327.0 ms | 24.7 | 71.0 | 54.0 |
| after | 324.4 / 324.4 ms | 21.7 | 70.8 | 54.1 |
| + whole link arcs | 324.8 ms | | 71.2 | |

The bench's 12 frames (patterns 0, 2, 4, 6, ...) have their objects on screen: -2.6 ms there
(0.8 %). The whole demo (`STATS NOFPU AGA`, e4, 215 s) shows where it counts, cpu ms a frame
against Task 7's run (which is also before the `sind`/`ss` change, about -2 %):

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Task 7 | 201 | 176 | 210 | 310 | 376 | 352 | 345 | 393 | 568 | 565 | 596 | 639 | 559 |
| now | 200 | 175 | 208 | 291 | 343 | 329 | 266 | 340 | 550 | 586 | 605 | 626 | 556 |
| | -0.5 % | -0.6 % | -1.0 % | -6.1 % | -8.8 % | -6.5 % | **-22.9 %** | -13.5 % | -3.2 % | +3.7 % | +1.5 % | -2.0 % | -0.5 % |

| pattern | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Task 7 | 308 | 291 | 323 | 538 | 535 | 508 | 573 | 699 | 795 | 576 | 548 | 537 |
| now | 304 | 285 | 317 | 502 | 517 | 485 | 553 | 672 | 799 | 570 | 530 | 536 |
| | -1.3 % | -2.1 % | -1.9 % | -6.7 % | -3.4 % | -4.5 % | -3.5 % | -3.9 % | +0.5 % | -1.0 % | -3.3 % | -0.2 % |

Whole demo: scene 370 -> 354 ms a frame (-4.3 %, with the `sind`/`ss` change); mills+cities 41.2 ->
35.0, nodes 46.4 -> 42.3, figures 10.3 -> 8.2 ms. A per-pattern STATS run varies by a few percent
(patterns 9 and 10 went up). Kept: -2 % or better on the demo and up to -23 % in patterns 3-7.

### Proposal 4: the line pipeline (7a-7c, 7e)

- `linepi()` drops a line with both ends off the same side before the fog and the pen (exact: the
  same test `line2i()` makes later); the fog by a reciprocal set once a frame (`mulhi` for the
  `divs.l`, 1 lsb of 16.16); `pen` and `penw` converted only when they change; on the blitter path
  (`dl_keep`) levels the layers do not show (under 4 on the node layer, 2 elsewhere) leave at once
  (`linepi` and `line2i`); `line2i`'s H / 480 is set once a frame.
- `outi()`: the outcode of a view-space point, 8 px out (plus the shear's band), before any divide;
  used by proposal 2.
- Not done: 7d (one reciprocal a point; the smallest).

Frames: the same as before at 320x256 every 7th tick; `fix_test` worst level 0.0113 as before
(7,874 lines counted, was 9,572: the off-screen ones now leave before the level is taken).

| | parts sum (BENCHWAIT), run 1 / 2 |
|---|---|
| before (cccf7ff) | 324.4 / 324.4 ms |
| proposal 4 | 322.6 / 322.6 ms (-0.6 %; links +1.4 ms, seaside -1.5, figures -1.5) |

Whole demo (STATS): scene 354 -> 350 ms a frame (-1.1 %); per pattern -3.8 .. +4.9 %, within the
run-to-run spread of a STATS run. Below the 2 % bar alone; kept with proposal 2, which uses its
outcode and with it gains 3.9 %.

### Proposal 2: seaside, dunes and polder in view space

The shore frame's three axes go to view space once a frame (`shore_view`, 2.30); a row is its base
plus s along the shore by addition, plus d and y by `mulhi` (6 a wave point, 3 a dune point, none
for the polder), summed in 1/4096 m and rounded to 1/16 m. Each point gets its outcode; only points
with a line that can show are divided (`projvi`), and a line with both ends off one side is not set
up. The polder keeps the old path while the map wobbles (`wobon`).

Precision against the frames before: median 0.00 %, worst 0.11 % (seaside) and 0.25 % (polder, every
31st tick); soft against float median 0.00 %, worst 1.38 % (frame 49), as before.

| | parts sum (BENCHWAIT), run 1 / 2 | seaside+maps | polder |
|---|---|---|---|
| proposal 4 | 322.6 / 322.6 ms | 39.2 | 10.7 |
| + seaside rows | 313.6 / 313.7 ms | 29.6 | 10.8 |
| + polder grid | 311.7 / 311.5 ms | 29.6 | 8.6 |

Proposals 4 and 2 together: 324.4 -> 311.6 ms, -12.8 ms (-3.9 %). Kept.

### Paul's "not maths" (a): the CPU cost of a blit

The bench now prints, with `-DBENCHWAIT`, the time of `blitter()` with its wait and of the lists in
it (E clock, `bq_sum`). The same 12 frames, scene parts 311 ms in all runs:

| feed | bench total | blitter() + wait | lists | screenshots (`BENCH SHOW`, 12 frames against the PC model) |
|---|---|---|---|---|
| QBlit, one blit an interrupt (Task 6) | 422.0 / 445.8 / 437.0 ms | 109.9 ms | 88.6 ms | 0.00-1.60 % |
| CPU feed, blitter owned for the list, polled | 396.8 / 396.9 ms | 69.3 ms | 54.4 ms | the same |
| same, with BLTPRI (blitter before the CPU) | 400.9 / 400.9 ms | | | |
| same, no line blit started (CPU only) | 395.2 ms | | | |
| two passes: a set-up table while the blitter clears, then a tight register loop | 400.0 / 400.0 ms | 72.6 ms | 67.1 ms | |
| **CPU feed, the clear range taken in the feed (one pass over the list less)** | **395.0 / 395.0 ms** | **67.8 ms** | **62.2 ms** | **the same** |

Why the earlier polled feed gained nothing: it owned and disowned the blitter for every blit and
fed from inside the scene, where the polls found the blitter busy; and its table version wrote only
the first plane's BLTCON0/1. A line blit leaves its ASH and SIGN in BLTCON0/1, so a further plane of
the same line must write them again: without that the screenshots were 0.57-7.27 % off (frame 4),
with it they are the QBlit's to the pixel. (The QBlit + table case of Task 7 that "drew nothing" is
not explained by this; it is gone with QBlit.)

The CPU's part of a blit is the set-up and the loop, not the register writes nor the wait: without
BLTSIZE the list costs 1.6 ms less. The copper would take the register writes (as MOVEs into chip
RAM, the same chip bus) and the waits off the CPU, about 2-10 ms of the 62; it was not built: the
measurement says the set-up is the cost, and the copper's coexistence with the OS display would put
the quit and the screen buffers at risk for that. The feed now runs in `blitter()` with the blitter
owned (`OwnBlitter` .. `DisownBlitter`, about 60 ms a frame), the music's CIA interrupt goes on, CTRL-C,
F10 and the mouse quit as before (STATS run: rc 0). QBlit stays as `-DBLITQ`.

Whole demo (`STATS NOFPU AGA`, e4), against the run after proposal 4 (before proposal 2):

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu before | 200 | 171 | 206 | 286 | 334 | 322 | 261 | 327 | 566 | 568 | 602 | 655 | 557 |
| cpu now | 169 | 145 | 176 | 251 | 293 | 292 | 244 | 335 | 516 | 534 | 565 | 655 | 511 |
| fps at 50 MHz, est. | 10.6 | 12.3 | 10.2 | 7.1 | 6.0 | 6.1 | 7.3 | 5.3 | 3.4 | 3.3 | 3.1 | 2.7 | 3.4 |

| pattern | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu before | 295 | 276 | 306 | 501 | 512 | 509 | 538 | 695 | 769 | 580 | 554 | 562 |
| cpu now | 252 | 238 | 263 | 457 | 487 | 467 | 497 | 645 | 695 | 519 | 474 | 489 |
| fps at 50 MHz, est. | 7.0 | 7.5 | 6.8 | 3.9 | 3.6 | 3.8 | 3.5 | 2.7 | 2.5 | 3.4 | 3.7 | 3.6 |

Scene 350 -> 274 ms a frame (the parts no longer hold QBlit interrupts), to the screen 19 -> 58 (the
feed is there now): 369 -> 332 ms of CPU a frame, -10 %; 501 -> 576 frames in the demo.

### Proposal 5 of docs/maths-nofpu.md: what never changes (not kept)

The figures' places (`surf()` of 44 figures, the Afsluitdijk's ends, Iceland, Florida) once each
into a table keyed by the figure, and the frame of `wave()` once for its node. Bench parts 311.5 ->
310.3 / 310.4 ms (figures 19.0 -> 18.2): -0.4 %, under the 2 % bar. Since `sind()` is a table
(cbbd550) a `surf()` is about 20 xfloat operations, not the 90 of the report's estimate; the figures'
time is their strokes (`sketch()`, `line2()`), which proposals 8 and (b) are about. The rest of the
proposal (house hashes, `dune(0, 0)`, the link's `cut`, the mill's size) is in parts of under 0.6 %
of the profile each. Reverted; the patch is kept in the scratchpad (t7/p5.patch).

### Proposal 6: links in view space

A link's end `a` and `b - a` go to view space once (`viewi`, `viewd30`); a point is `a + t (b - a)`
there plus the hang along the view's up, or with the Earth's round the scale `(k / r - 1) gRound`
(4.28) times `q = p - centre`, where `r = |q|` comes from Newton steps from the previous point's `r`
(64-bit square by `muls.l`, `divu.l`; stops when a step moves under 2 units of 1/16 m, at most 6). The
visibility test takes the eye's direction and the Earth's centre in view space (`visv`); the jitter
of the confusion runs along the view's y. No `viewi`, no xfloat root and no `muldiv` a coordinate
in a point. The packets use the same points (not interpolated on the polyline: they are 2 points of
76 a link).

| | before | after (2 runs) |
|---|---|---|
| bench parts | 311.5 ms | 297.7 / 297.8 ms (-4.4 %) |
| links | 72.1 ms | 58.6 / 58.7 ms |
| soft vs float (99 frames, no AA) | median 0.00 %, worst 1.38 % (frame 49) | the same |

### Proposal 7: the nodes' pose in view space

`place()` builds the pose in view space, where the camera's axes are the unit axes: `r = nsz (cb ca,
sb, -cb sa)`, `u = nsz (-sb ca, cb, sb sa)`, `f = nsz (sa, 0, ca)` (2.30 sines, 1/16 m), the body's
middle and the antenna tip by additions. Only the foot goes through `viewi`. `node()` no longer turns
the pose (`viewi` + 3 `viewdi`), the links take their ends from the view-space tips (lengths by the
Newton root of proposal 6 from a guess of 0.6 x the sum of the sides, the cull by `seenv`), and
`say()`/`label()` take the tip back to the world (`unviewi`, the transposed axes) when they show. The
world pose is gone from the copy without FPU. The affine projection for far nodes and one fog a
node were not built: measured next with the rest of the node's lines (proposal 3c).

| | before | after (2 runs) |
|---|---|---|
| bench parts | 297.7 ms | 276.7 / 276.8 ms (-7.1 %) |
| camera+place | 37.3 ms | 29.8 ms |
| links | 58.6 ms | 49.7 ms |
| nodes (labels in it) | 54.1 ms | 49.0 / 49.2 ms |
| soft vs float (99 frames, no AA) | median 0.00 %, worst 1.38 % (frame 49) | the same |

A first build had `node()`'s antenna still from the world pose (`tip()`): median 3.25 %, worst
24.28 % (frame 51); the antenna now comes from the view-space tip.

### Proposal 3: level of detail by size on screen

- **3b, link arcs:** `n` from the sagitta `s` on screen (the hang `.16`/`.22 h` plus the Earth's bend
  `gRound h^2 / 8 RE`, at the nearest of the ends and the middle less `s`): 2 segments under 2 px,
  4 under 8 px, else 8; a world link 7 under 24.5 px, else 14. The chord misses the arc by `s / n^2`,
  at most 0.5 px. The values nest (2, 4, 8; 7, 14), so a change of `n` moves no remaining vertex. The
  confusion's jitter (`bad`) keeps the full `n`.
- **3c, far nodes:** the back face and the four depth edges only when a back corner is 0.75 px or
  more (|dx| + |dy|) from its front corner; the antenna's tip diamond as one line when its radius is
  under a pixel.
- **3a, houses (not kept):** one vertical line when the box's half width on screen (`w + d`, as it
  may stand turned) is under 0.5 px. On the bench mills+cities 21.0 -> 21.3 ms, and in the films below
  pattern 16 lost 3 of 1,257 lines: at 640 x 480 a house is a pixel or more wide from 60-100 km.
- **3d, circles:** not built (`space()` is 0.7 % of the profile, `ring()`/`wave()` 0.6 %).

| | before (proposal 7) | 3a + 3b + 3c (2 runs) | 3b + 3c (2 runs) |
|---|---|---|---|
| bench parts | 276.7 ms | 260.4 / 260.9 ms | 260.9 / 261.1 ms (-5.7 %) |
| links | 49.7 ms | 37.4 ms | 37.5 ms |
| nodes | 49.0 ms | 45.3 ms | 45.4 ms |
| mills+cities | 21.0 ms | 21.3 ms | 20.9 ms |
| lists (blitter feed) | 62.1 ms | 58.1 ms | |
| soft vs float (99 frames, no AA) | 0.00 % / 1.38 % | 0.02 % / 1.38 % (frame 49) | |

Film check (host copy without FPU, 640 x 480, every 3rd tick, 128 frames a pattern, with against
without 3a-3c): lit pixels with no counterpart within 1 px, median and worst: pattern 7 0.00 / 0.00 %,
11 0.00 / 0.00 %, 16 0.00 / 0.00 %, 21 0.00 / 0.06 % (frame 24); no frame over 1 %. Popping (pixels
lit in a frame with nothing within 1 px in the frames before and after): the same with and without, to
0.05 % (pattern 21: median 7.53 % against 7.58 %, the camera's motion). Lines and blits a frame (every
12th tick): pattern 11 2,050 / 3,497 -> 2,006 / 3,412, pattern 21 1,696 / 3,434 -> 1,584 / 3,210;
patterns 7 and 16 unchanged with 3a (242 / 450 and 1,257 / 1,619 -> 1,254 / 1,612).

Found on the way, not from these changes: the PC copy without FPU (`build/host_xf`, -O2) stops with
SIGFPE at tick 2784 in `MESH_LAYERS` mode at 640 x 480 (`sqrtr()` in `len()` in `mill()`, a `divu`
by a zero guess). It does so from 4a56250 on; at -O0 it runs through, and the `MESH_RAW` films over
the same ticks run through, so it looks like undefined behaviour the PC's optimiser uses, not a
value the Amiga sees. Not followed further.

Whole demo (`STATS NOFPU AGA`, e4) with proposals 6, 7 and 3a-3c, against the owned feed (a):

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu before | 169 | 145 | 176 | 251 | 293 | 292 | 244 | 335 | 516 | 534 | 565 | 655 | 511 |
| cpu now | 170 | 146 | 173 | 240 | 276 | 276 | 224 | 310 | 430 | 441 | 477 | 561 | 453 |

| pattern | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu before | 252 | 238 | 263 | 457 | 487 | 467 | 497 | 645 | 695 | 519 | 474 | 489 |
| cpu now | 246 | 229 | 251 | 404 | 395 | 384 | 392 | 507 | 589 | 474 | 440 | 447 |

Scene 274 -> 250 ms a frame (-8.8 %); patterns 8-12 and 16-21 -11 to -21 %. rc 0.

### Proposals 8, 9, 10 (not kept)

- **9, mills and houses:** the tower's 24 offsets, the hub and the sails' plane to view space once a
  frame (`frame_no` from `frame_pre()`), a mill's corners and sails by additions and `lo_v()`; a
  house's three axes by 9 `mulhi`, its corners by sums.
- **10:** the space rim's two axes to view space once a ring (`lo_v()` a point instead of `lo()`); the
  sky's points depth first (3 `mulhi`, then x and y only in front). Not built: the palette (6.3 ms;
  `eKick` and `eSnare` change most hues every frame, so a cache rebuilds them anyway, and 768
  `mul16` as `muls.w` save about 0.4 ms), the rings' and the wave's symmetry (0.6 % of the profile),
  the outlines' horizon bit (1.4 % for all of `outliner()`).
- **8, text strokes from pixel tables:** not built. `text()` is already integer (4 integer multiplies
  and a `line2i` a stroke); what costs is the line and its blits, which (b) below takes on.

| | before (proposal 3) | 9 + 10 (2 runs) |
|---|---|---|
| bench parts | 260.9 ms | 259.0 / 259.0 ms (-0.7 %) |
| sky | 3.7 ms | 3.3 ms |
| space | 6.2 ms | 5.8 ms |
| mills+cities | 20.9 ms | 20.5 ms |
| soft vs float | 0.00 % / 1.38 % | 0.02 % / 1.38 % |

Under the 2 % bar: reverted, the patch kept in the scratchpad (t7/p9.patch). On the e4 the profile's
cost a point is mostly the instructions around the multiplies (an instruction takes about 0.7 us
there, with both caches on: `CPU` says "68030 (INST: Cache Burst) (DATA: Cache NoBurst)"), so taking
multiplies out of an integer path saves less than counting them suggests.

### Paul's (b) and (c): fewer blits (not kept)

- **(b) labels as blitter copies:** `glyph_lines()` (gfx.c) gives a character's strokes at the labels'
  size (`H / 48`) rounded as `line2i()` rounds them; at start `amiga.c` draws the 96 characters once
  into chip RAM (`glyph_build()`, the PC model of the line blit, 16 x 9 px each at H 256) and
  `text()` puts a character that lies inside the screen into the list as one item (`w` 0): the feed
  ORs it in with one A-shifted copy a plane (`D = A | C`, then BLTADAT back to 0x8000 for the lines).
  Other sizes, wide pens and characters across an edge keep their strokes. The PC model
  (`layer_draw()`) does the same. Layer frames of patterns 8-12 (every 24th tick) against the strokes:
  every lit pixel within 1 px (worst 0.00 %), 3.2 % of the pixels not the same (the character's
  origin rounded once, not each stroke end). Lines a frame 1,261 -> 1,087, blits 1,697 -> 1,485.
  Emulator screenshots (BENCH SHOW) against the PC model: 0.00-1.60 % as before; the bench quit to
  the shell cleanly.
- **(c) the node layer's values by use:** a value costs a blit for each bit set; counted over the
  demo, TEXT, GREY, AMBER and YELLOW are drawn most, so they get the one-bit values (`node_v[]`,
  `node_hue[]` permuted; the colours are the same, only overlaps of two hues mix differently: 0.41 %
  median, 1.14 % worst of the lit pixels change colour). Node-layer blits over the demo -12.6 %
  (279,803 -> 244,620 by the count); patterns 8-12: blits 1,485 -> 1,399 a frame.

| | before | (b) (2 runs) | (b) + (c) (2 runs) |
|---|---|---|---|
| bench total | 340.6 ms | 335.3 / 335.1 ms | 334.7 / 334.7 ms (-1.7 %) |
| parts with labels | 275.7 ms | 271.7 / 271.6 ms | 271.5 / 271.8 ms (-1.5 %) |
| labels | 14.8 ms | 11.2 ms | 11.1 ms |
| lists | 58.1 ms | 56.8 ms | 56.4 ms |

`STATS NOFPU AGA` with (b) + (c) against proposal 3: scene 250 -> 247 ms (-1.2 %); pattern 9 -6.3 %,
11 -8.2 %, 22 -4.9 %, 4 -3.3 %, 7 -3.9 %; 12 +3.5 %, 16 +4.5 % (the frames a pattern differ between
runs). Under the 2 % bar on the bench: not kept, the patch is in the scratchpad (t7/pbc.patch, 286
lines). Worth taking if Paul weighs patterns 9 and 11 over the bench.

Note on the bench sums: `labels` is its own bucket (PART 16), not part of `nodes`; the sums in the
sections above leave it out (about 15 ms), so their percentages are on a total some 5 % too small.
From here the sums include it.

### Rest of the fixed-point conversion: ss() by a reciprocal (not kept)

`ss(a, b, x)` as an inline wrapper passing `1 / (b - a)` (folded for constant ends, 82 calls) to an
out-of-line step with no divide: bench 340.6 -> 341.7 ms, parts 275.7 -> 277.4 / 277.1 ms (+0.6 %).
The larger code costs more than the divides it saves. Reverted.

### Where it stands: the stop condition

Still CPU-bound: the heaviest patterns take 400-590 ms of CPU a frame at 28 MHz against a budget of
119 ms. The profile of the bench (27,071 samples at 4 kHz, the PROF build):

| part | share |
|---|---|
| the blitter feed (`bq_start`: set-up and register writes a plane) | 15.3 % |
| `line2i` (clip, list entry) | 11.1 % |
| `linepi` (near cut, fog, pen) | 9.7 % |
| `place()` (the nodes' places and poses: xfloat story code, `ss`, `heart`) | 5.9 % |
| `links()` + `arcv` + `visv` | 6.8 % |
| `projvi` + `viewi` | 6.1 % |
| `seaside()` | 3.2 % |
| `node()` + `npt` | 4.8 % |
| `ss` | 2.5 % |
| `text`, `line2`, `linep` (xfloat line entries) | 4.2 % |
| `palette()` | 1.8 % |
| `outliner()` | 1.5 % |

A line costs about the same to get from the scene into the list (`linepi` + `line2i`) as to feed to
the blitter. What is left of the maths is spread thin: no part outside the line path is over 6 %.
On the e4 an instruction takes about 0.7 us with both caches on (fast RAM as Zorro III in the
cycle-exact emulation); a real 50 MHz 68030 card with its own 32-bit RAM may run the same code
noticeably faster than the 28/50 scaling of e4 says, which only a run on that card can show.

## Task 8: packed Mesh and the floppy

- `make Mesh.packed`: Shrinkler 17cff11 `-c -h -3 -p -f DFF180` (`-p` only keeps ANSI progress out of
  the log), stops over 800 KB. Mesh 1,402,644 bytes -> Mesh.packed 560,816 bytes (40 %), 16 s on the PC.
- `make Mesh.adf`: xdftool 0.10.2, FFS, boot block installed, `S/Startup-Sequence` = `Mesh`, the packed
  Mesh as `Mesh`: 901,120 bytes. `make dist`: Mesh.zip now holds the packed Mesh.
- The packed Mesh takes its arguments: on e4 `Mesh.packed BENCH NOFPU AGA` printed
  `bench: 12 frames in 202/50 s (fpu 0)`, rc 0.
- The floppy boots (e4 without hard disk, `floppy.fs-uae`, `runfloppy.sh`): black until 30 s (the
  floppy loading), the DFF180 flicker of the decruncher from about 40 s to between 75 and 85 s, the
  demo (AGA, NOFPU chosen by itself: no FPU in that config) at 85 s; screenshots at 85, 100, 115 s show
  the title, the first node and The Hague. First boot said "Mesh needs Picasso96 or AGA.": without
  SetPatch the chips start as ECS, so `amiga.c` now calls `SetChipRev(SETCHIPREV_BEST)` (graphics
  V39+) when the AA bit is not set, before it gives up. Only that path changes; with SetPatch nothing
  does.
- CI: Shrinkler cloned at 17cff11 and built, cached; amitools by `pipx install amitools==0.10.2` each
  run (a cached pipx venv breaks when the runner's Python moves); `make ... dist Mesh.adf`; the
  artifact and a v* release carry Mesh.zip and Mesh.adf. Not run: CI runs when Paul pushes.
- README: the floppy in the quick start, the build steps for both tools (copy-pasteable, pipx since
  Ubuntu 24.04 refuses `pip --user`), the no-FPU AGA figures. Mesh.readme: the floppy and the no-FPU
  AGA look.

## Task 9: checks and final figures

- `tools/test.sh`: rc 0, all ok (tables, integer projection, xfloat, 640x480 and 1280x720 frames, 99
  frames soft vs float median 0.02 % worst 1.38 %, 1478 lines blitter model, plane values, palette, AGA
  layers 320x200, c2p, 320x256 frames). `tools/baseline.sh check`: ok (FPU and 68881 copies unchanged).
  `make dist`: ok, Mesh.zip with the packed Mesh (560,816 bytes).
- `Mesh STATS NOFPU AGA` (e4): 624 frames in 9593 ticks; ms a frame: scene 250, to the screen 57
  (Task 7: 475 frames, scene 370, to the screen 19). The 50 MHz column is the CPU ms x 28/50.

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| fps 28 MHz, Task 7 | 5.0 | 5.5 | 4.8 | 3.2 | 2.6 | 2.8 | 2.8 | 2.4 | 1.6 | 1.5 | 1.5 | 1.3 | 1.6 | 3.1 | 3.5 | 2.9 | 1.8 | 1.8 | 1.9 | 1.6 | 1.3 | 1.3 | 1.5 | 1.6 | 1.7 |
| fps 28 MHz, now | 5.8 | 6.9 | 5.7 | 4.1 | 3.6 | 3.6 | 4.4 | 3.3 | 2.3 | 2.2 | 2.0 | 1.8 | 2.0 | 4.0 | 4.4 | 4.0 | 2.4 | 2.4 | 2.6 | 2.6 | 1.9 | 1.6 | 2.0 | 2.3 | 2.2 |
| cpu ms, Task 7 | 201 | 176 | 210 | 310 | 376 | 352 | 345 | 393 | 568 | 565 | 596 | 639 | 559 | 308 | 291 | 323 | 538 | 535 | 508 | 573 | 699 | 795 | 576 | 548 | 537 |
| cpu ms, now | 170 | 146 | 175 | 240 | 276 | 274 | 221 | 300 | 423 | 442 | 482 | 563 | 467 | 245 | 228 | 250 | 412 | 396 | 383 | 395 | 512 | 600 | 455 | 439 | 445 |
| blitter ms, now | 29 | 20 | 23 | 30 | 40 | 41 | 26 | 45 | 75 | 82 | 81 | 119 | 90 | 30 | 27 | 34 | 70 | 73 | 79 | 69 | 89 | 107 | 76 | 83 | 87 |
| fps 50 MHz est., Task 7 | 8.9 | 10.2 | 8.5 | 5.7 | 4.7 | 5.0 | 5.1 | 4.5 | 3.1 | 3.1 | 3.0 | 2.8 | 3.1 | 5.8 | 6.1 | 5.5 | 3.3 | 3.3 | 3.5 | 3.1 | 2.5 | 2.2 | 3.1 | 3.2 | 3.3 |
| fps 50 MHz est., now | 10.5 | 12.3 | 10.2 | 7.4 | 6.4 | 6.5 | 8.1 | 5.9 | 4.2 | 4.0 | 3.7 | 3.1 | 3.8 | 7.2 | 7.8 | 7.1 | 4.3 | 4.5 | 4.6 | 4.5 | 3.4 | 2.9 | 3.9 | 4.0 | 4.0 |

- `Mesh STATS NOFPU` (e4, RTG): 419 frames, 1.1 to 4.5 fps (pattern 0 4.1, 1 4.5, 11 1.1, 12 1.1,
  21 1.3); ms a frame: scene 403, to the screen 49, palette 5, plot 122.4.
- `Mesh BENCH NOFPU` (e4, RTG): **314/50 s** (Task 1: 788), rc 0.
- `Mesh NOFPU AGA` on e1 for 70 s: screenshots at 30 and 60 s show a correct AGA picture (ground grid,
  node, links), no crash (the run ended with the demo still running, so no rc).
- FPU copies: `Mesh BENCH` on e1 **366/50 s** (Task 1: 365), on 882 **301/50 s** (Task 1: 301), both
  within 2 %.

## The system taken over on AGA (Paul 12-23)

The usual OS-friendly takeover of the bootcamp notes (`08_graphics/views.md` "restore the system View
first", `copper_programming.md` "games: own COP1LC"), in `amiga.c` `sys_off()`/`sys_on()`:

- Before: the screen, its three buffers and the music opened as before. The screen's own copper list
  (`ActiView->LOFCprList`, 571 moves: the 8 colour banks, BPLCON0-4, DIW/DDF, BPL1MOD/2MOD -8, FMODE 3,
  the plane pointers) is copied three times into chip RAM, a copy a buffer, with its plane pointers,
  the 8 SPRxCTL cleared in front and its top WAIT left out (the colours load from line 0, not 34). So the
  display window, fetch and FMODE are what graphics.library chose, PAL or NTSC. An interlaced view or
  buffers of other layouts keep the OS path.
- Then `LoadView(NULL)` + `WaitTOF` x2, `OwnBlitter` + `WaitBlit`, `Forbid`; INTENA, DMACON, ADKCON,
  INTREQ saved; VBR by `Supervisor()` (68010+); INTENA off, DMA off but the audio channels; level 2
  and 6 vectors ours; COP1LC our list; DMA on: raster, copper, blitter (no sprites); INTENA: PORTS and
  EXTER only.
- Level 2: CIA-A's serial port, the key and its handshake (SPMODE out for 3 lines, 190 us); F10, ESC
  and CTRL-C quit. Level 6: CIA-B, the music's timer (the player's three phases, as before) and the
  clock. When the CIA has no flag set (an expansion on INT2/INT6, e.g. the A1200's IDE) the handler
  jumps on to the OS's vector, so a disk interrupt is still served. CIA flags that are not ours (timer.device
  on CIA-A) are kept and given back with `SetICR()` after `Permit`.
- The mouse buttons (CIA-A PRA bit 6, POTINP bit 10) are sampled in the level 6 handler, 150 times a
  second: polled once a frame a 150 ms click was missed (a frame is 150-600 ms).
- A frame is shown by writing its palette into its list (the bank and LOCT moves the list has) and
  COP1LC: it shows from the next vertical blank, palette and planes together. No VBL handler.
- STATS and BENCH time with the second CIA-B timer (continuous, 0xffff, its underflows counted in the
  level 6 handler); `timer.device` is not used while the OS is off. BENCH's 20 ms figure comes from it
  then (DateStamp does not run). Everything is printed after `sys_on()`.
- `sys_on()` (also from `cleanup()`, so every way out): interrupts off, blitter idle, the clock stopped,
  vectors, COP1LC = `GfxBase->copinit`, DMACON, ADKCON, INTREQ, INTENA back, `Permit`, the CIA flags,
  `LoadView(saved)` + `WaitTOF` x2, `RethinkDisplay`, `DisownBlitter`. The caches are not touched.
- `OSAGA` keeps the OS-friendly path; `-DPROF` builds use it (the sampler takes CIA-B timer B through
  the OS).
- Found on the way, also in the OS path: a Shell runs Mesh in its own process and Mesh never gave its
  two signals back; the 8th run in one Shell said "No signal.". `cleanup()` frees them now.

Pictures: `BENCH SHOW NOFPU AGA` on e4, 12 screenshots, own vs OSAGA: 0 differing pixels in all 12 (the
PC model: 0.00-1.66 %, as before). `BENCH SHOW AGA` (the FPU c2p path) on e1: 11 of 12 identical, the
12th caught both runs while the bench draws into the shown buffer (two different moments of the same
frame; the bench's c2p draws into the visible buffer by design).

Speed (e4, whole demo `STATS NOFPU AGA`): 624 -> 639 frames; scene 250 -> 244 ms a frame; cpu ms a frame
per pattern -0.7 to -5.8 % (one +2.2 %, pattern 16, within a STATS run's spread), median -2.9 %:

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| cpu ms, OS | 170 | 146 | 175 | 240 | 276 | 274 | 221 | 300 | 423 | 442 | 482 | 563 | 467 | 245 | 228 | 250 | 412 | 396 | 383 | 395 | 512 | 600 | 455 | 439 | 445 |
| cpu ms, own | 170 | 145 | 170 | 232 | 268 | 265 | 216 | 290 | 416 | 430 | 464 | 547 | 449 | 238 | 224 | 243 | 421 | 387 | 367 | 380 | 496 | 565 | 437 | 427 | 436 |
| fps 50 MHz est., own | 10.5 | 12.3 | 10.5 | 7.7 | 6.6 | 6.7 | 8.3 | 6.1 | 4.3 | 4.1 | 3.8 | 3.2 | 3.9 | 7.5 | 8.0 | 7.3 | 4.2 | 4.6 | 4.8 | 4.7 | 3.6 | 3.1 | 4.0 | 4.1 | 4.0 |

`BENCH NOFPU AGA` e4: 202 -> 198/50 s. FPU copies on AGA (c2p, 8 planes), two runs each: e1 (68040)
297, 297 -> 292, 292/50 s (-1.7 %); 882 (68030 + 68882) 245, 245 -> 241, 241/50 s (-1.6 %).

Quit tests (FS-UAE driven by xdotool, `initial_input_grab`; a Startup-Sequence runs Mesh 9 times in one
Shell, `C:Avail` after each; Workbench: LoadWB with 9 copies in WBStartup, run one after the other):

| | e4 (A1200, 68030, no FPU: blitter path) | e1 (A4000/040: FPU c2p path) |
|---|---|---|
| Shell: ESC x3, CTRL-C x3, mouse x3 | 9 of 9 quit, rc 0; chip free 2,032,608 after every run (2,074,168 before the first: the same step the OS path has), fast the same; typing in the Shell afterwards works | 9 of 9, rc 0; chip 2,013,608 after every run; typing works |
| Workbench (no Picasso96 board, so AGA): the same 9 | 9 of 9; Workbench redraws, the pointer moves | 9 of 9; the same |
| `LOOP FROM 24` | pattern 24, then the demo from the top, ESC: rc 0 | |
| Mesh.adf (packed Mesh with this change) | boots into the demo, a click quits, the CLI takes keys | |

No guru in any run. F10: FS-UAE in Xephyr passes F10 from xdotool only now and then, in the OS path
just as in ours (1 of 3 in both, also held 0.3 s); ESC goes through the same branch of the handler
(`key()`), so F10 is not shown separately. Run 8 of the first Shell test said "No signal.": the signals
fix above. `tools/test.sh` and `baseline.sh check`: ok.

## 4 bitplanes on the no-FPU AGA path

Paul's call: 3 planes (one plane a layer) were too ugly; the 3-plane screenshots
($S/p3/cmp_p*.png) had every node in one hue (the title MESH amber, all cities yellow, the heart all
red) and one map grey. Next: 4 planes, 16 colours, priority stays in the palette.

Two layouts, blits a frame from the PC model (every 16th tick, `layer_draw` counted per plane):

| | 8 planes | A: map 1, links 1, nodes 2 | B: map 2, links 1, nodes 1 |
|---|---|---|---|
| mean blits a frame | 1102 | 885 | 882 |
| pattern 11 | 2232 | 1876 | 1807 |
| pattern 21 | 2208 | 1557 | 1668 |

The blits are the same, so the look decided: A. In A the node planes hold three colours a frame:
the white/grey group (GREY, TEXT, SEA, LAND, CITY, TEAR) as value 8, the hue most nodes have as 4, the
second hue as 12 (two blits), the rest fall to 4. So the title and the faces stay white, the words stay
white, and two node hues show. B keeps three map greys but makes the title amber and all nodes one hue.
The map in A is one grey at the map lines' mean level; the links are red when red links outnumber the
rest 2:1, else teal. `layer_palette()` builds the 16 colours from the frame's draw list and is called
before the list is drawn. Screenshots (8 planes | A | B) of patterns 0, 6, 11, 21, 24:
`$S/p4/cmp_p{0,6,11,21,24}.png`. The FPU copies stay at 8 planes.

Emulator pictures: `BENCH SHOW NOFPU AGA` with A vs the PC model: 0.00-1.46 % (the same as 8 planes).

Speed (e4, whole demo `STATS NOFPU AGA`): 639 -> 662 frames; to the screen 56 -> 46 ms a frame; blitter
per pattern -10 to -25 %; cpu -1 to -6 % (fewer planes to clear, set up and wait on):

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| fps at 28 MHz | 6.2 | 7.1 | 6.1 | 4.5 | 3.7 | 3.9 | 4.8 | 3.7 | 2.4 | 2.3 | 2.2 | 1.8 | 2.2 | 4.2 | 4.6 | 4.2 | 2.4 | 2.7 | 2.7 | 2.6 | 2.0 | 1.8 | 2.3 | 2.3 | 2.4 |
| cpu ms, 4 planes | 162 | 138 | 162 | 222 | 260 | 259 | 206 | 275 | 405 | 422 | 453 | 541 | 443 | 231 | 216 | 235 | 396 | 374 | 365 | 371 | 486 | 550 | 434 | 417 | 424 |
| fps 50 MHz est. | 11.1 | 12.9 | 11.1 | 8.0 | 6.8 | 6.8 | 8.6 | 6.4 | 4.4 | 4.2 | 3.9 | 3.3 | 4.0 | 7.7 | 8.3 | 7.6 | 4.5 | 4.7 | 4.9 | 4.8 | 3.6 | 3.2 | 4.1 | 4.2 | 4.2 |

`BENCH NOFPU AGA`: 198 -> 193, 193/50 s. `tools/test.sh` (new `layer_test` cases for the values and
the palette) and `baseline.sh check`: ok.

Paul confirmed A afterwards (no B needed). How the old hues and levels go onto A's 16 colours
(`layer_palette()`, `layers.c`): the priority is the palette's, value 4-15 (a node bit) shows the node
colour of its pair of node bits, else 2-3 (the link bit) the link colour, else 1 the map grey, 0 black.
- map (value 1): GREY at the mean level of the frame's map lines;
- links (2, 3): RED level 14 when red link lines are more than twice the others (the confusion), else
  TEAL at level 12 if the links' mean level is 9 or more, else 7;
- nodes, text, logos, figures: the frame's lines are counted per hue; the white group (GREY, TEXT,
  SEA, LAND, CITY, TEAR) is value 8 (TEXT level 13), the most used other hue is value 4 (that hue,
  level 13), the second most used is value 12 (that hue, level 13), every further hue goes to value 4
  (drawn in the main hue). Without any coloured hue everything is white. The levels (fades) of single
  node lines are not kept: a node line is on or off.
Screenshots 8 planes | A, the PC model at the same ticks: `$S/p4/cmpA_p{0,6,11,21,24}.png`.

## STATS: the parts per pattern

`STATS` without FPU now prints, under each pattern, the ms a frame of every part (in `parts()`'s order:
sky, space, lights, camera+place, seaside+maps, outlines+grid, polder, mills+cities, figures, links,
pings, nodes, words, palette, plot, -, labels). CPU minus the parts is `blitter()`: the CPU feeding the
list to the blitter (it waits on every blit). 4 planes, e4, ms a frame:

| pattern | cpu | camera+place | seaside | outlines+grid | mills+cities | figures | links | nodes | labels | feed |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 162 | 21 | 71 | 0 | 0 | 0 | 4 | 8 | 0 | 32 |
| 8 | 407 | 31 | 0 | 73 | 12 | 15 | 52 | 77 | 50 | 73 |
| 11 | 540 | 28 | 0 | 122 | 0 | 18 | 60 | 64 | 82 | 123 |
| 16 | 404 | 28 | 19 | 6 | 178 | 0 | 27 | 32 | 1 | 78 |
| 20 | 487 | 27 | 0 | 36 | 0 | 36 | 134 | 35 | 57 | 93 |
| 21 | 556 | 41 | 0 | 67 | 0 | 88 | 85 | 96 | 14 | 102 |
| 24 | 425 | 31 | 70 | 0 | 0 | 1 | 55 | 126 | 1 | 85 |

(all patterns: `$S/lod/stats_pp.txt`). Lines a frame per part from the PC model (`$S/lod/parts.c`):
pattern 11 1763 lines (outlines+grid 622, labels 463, nodes 247), pattern 16 1081 (mills+cities 736),
pattern 24 1125 (nodes 425, seaside 294, links 195). 15 frames a second at 50 MHz needs 119 ms of CPU
at 28 MHz; camera+place alone is 21-41 ms of it, the feed 0.07 ms a line.

## Streaming precomputed data: computed, not built

The budget: Mesh.packed about 563 KB, ADF room about 300 KB, 20 KB kept: about 280 KB, all of it.
- Screen coordinates or the draw list per tick (9,600 ticks): 115-172 MB. The static points' view
  coordinates per tick: 128 MB. Neither fits, by 400 times.
- What is left that is a pure function of the tick and small is camera+place: per node and tick 11
  values (feet, fades, age, size, joy, tip), 55 nodes: 11.6 MB a demo; at keyframes every 8 ticks
  1.45 MB; only the posed nodes in patterns 8-12 and 16-24 about 384 KB raw, about 150 KB packed
  (estimate). It would save at most what place() takes there: camera+place is 27-41 ms, of which
  about 21 ms is also there with no node posed (patterns 0-1), so 7-20 ms of 400-556 ms: 2-4 %. And
  the poses sway at up to 11 rad/s, 8 ticks apart is too far to interpolate them linearly.
Choice: not built. Half the floppy's room for 2-4 % is the wrong trade; the frame is the line count
(lines x the scene's cost per line + 0.07 ms a line to feed the blitter), which LOWDETAIL cuts.

## LOWDETAIL: less detail, behind a switch

Every pattern was under 15 frames a second at the 50 MHz estimate, so it touches all 25. `LOWDETAIL`
was a compile time define for a look; it is now Mesh's option (`Mesh LOWDETAIL`, `sc_lod` in the soft
copy, `MESH_LOD` for `host_xf`), off by default. Only the copy without FPU looks at it (`LOD` stays 0
in the float and 68881 builds: `baseline.sh check` ok). What it leaves out, per part:

| part | dropped | where it counts (patterns) |
|---|---|---|
| outlines (Holland, Europe, world) | every second point of a run (its ends kept) | 8-12, 17, 18, 21 |
| 5 and 15 degree grids | every second line (as before) | 8-12, 17-21 |
| Earth's rim, stars | every second rim point (32 of 64), half the stars | 11, 12, 18-21 |
| lights (the dots) | one link to a neighbour instead of two | 19-21 |
| seaside | 6 of 11 wave rows with 13 of 25 points, 3 of 6 dune rows with 14 of 27, 11 of 22 grasses | 0-2, 13-15, 22-24 |
| polder | every second long ditch | 2-7, 13-16 |
| mills, cities | a three sided tower, no slats on the sails; 3 of a city's 6 houses | 3-7, 12, 13-16, 22 |
| figures (zoo, landmarks, rocket) | every second point of a stroke, its ends kept | 8-12, 17-21 |
| big heart | 12 of 24 points a ring | 19-20 |
| links | the level of detail allows 2 px and 16 px off (not 1 and 8), a world link 7 segments; one packet on a bad link, not 3 | all with links |
| pings | every second point of the rings and waves | 0-2, 8-12, 17-20 |
| nodes | no back face and depth edges, an eye is one stroke, the mouth 3 segments, the beat's tip a + | all |
| names | only while new (coloured, age < .4); the grey names go | 4-11, 19, 20 |

Kept: the faces (a version that hid them under 10 px took the hero's heart with it), the hearts, the
"?", the words and logos, the title. Lines a frame (PC model): 39-63 % of the full set.

Speed (e4, whole demo `STATS NOFPU AGA LOWDETAIL`): 662 -> 928 frames; scene 243 -> 177 ms a frame, to the
screen 47 -> 29. CPU falls less than the lines (camera+place, 21-41 ms, and the per object set up stay).

| pattern | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 | 16 | 17 | 18 | 19 | 20 | 21 | 22 | 23 | 24 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| fps at 28 MHz, LOWDETAIL | 9.7 | 10.4 | 9.3 | 6.2 | 5.7 | 4.8 | 6.1 | 4.6 | 3.3 | 3.5 | 3.3 | 2.9 | 2.9 | 6.1 | 6.5 | 5.8 | 3.5 | 3.5 | 3.6 | 3.5 | 2.8 | 2.4 | 2.9 | 3.2 | 3.1 |
| cpu ms, 4 planes | 162 | 138 | 162 | 222 | 260 | 258 | 206 | 279 | 407 | 422 | 455 | 540 | 432 | 231 | 216 | 235 | 404 | 376 | 366 | 373 | 487 | 556 | 443 | 417 | 425 |
| cpu ms, LOWDETAIL | 102 | 95 | 107 | 159 | 176 | 205 | 163 | 216 | 295 | 278 | 305 | 333 | 321 | 164 | 155 | 168 | 283 | 289 | 274 | 289 | 340 | 407 | 331 | 315 | 318 |
| fps 50 MHz est., 4 planes | 11.1 | 12.9 | 11.1 | 8.0 | 6.8 | 6.9 | 8.6 | 6.4 | 4.4 | 4.2 | 3.9 | 3.3 | 4.1 | 7.7 | 8.3 | 7.6 | 4.4 | 4.7 | 4.9 | 4.8 | 3.6 | 3.2 | 4.0 | 4.2 | 4.2 |
| fps 50 MHz est., LOWDETAIL | 17.5 | 18.8 | 16.9 | 11.2 | 10.2 | 8.7 | 10.9 | 8.3 | 6.0 | 6.4 | 5.8 | 5.3 | 5.5 | 10.9 | 11.6 | 10.6 | 6.3 | 6.2 | 6.5 | 6.2 | 5.2 | 4.4 | 5.4 | 5.6 | 5.6 |

`BENCH NOFPU AGA`: 194/50 s without the switch (193 before: the switch costs nothing), 140/50 s with it.
Patterns 0-2 pass 15; the rest stay at 4.4-11.6. To reach 15 the heavy patterns (8-12, 16-24) need
their CPU at 119 ms, 2.3-3.4 times less than LOWDETAIL leaves; that is not less detail any more but
another picture. Left: the per object cost that does not scale with lines (camera+place 21-41 ms; the
xfloat in crowd(), bigheart(), label(), place()), the feed (0.07 ms a line, the copper could take it),
and the e4 caveat above (its fast RAM is Zorro III in cycle exact mode; a real 50 MHz card may do
better).

Pictures: full | LOWDETAIL, PC model, patterns 0, 4, 6, 8, 11, 16, 20, 21, 24:
`$S/lod/stills2/lod_p*.png`. Film of the whole demo, full | LOWDETAIL side by side, 25 frames a
second, with the music: `$S/lod/lowdetail_full_vs_lod.mp4` (1280x512, 192 s). The node colours can
differ between the two: A's palette votes on the frame's node lines, and LOWDETAIL changes the count.

Sizes: Mesh 1,407,836 bytes, Mesh.packed 563,520, Mesh.adf free 325,632 (318 KB). `tools/test.sh` and
`baseline.sh check`: ok.
