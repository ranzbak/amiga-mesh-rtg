# Fast no-FPU engine Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The no-FPU copy of Mesh runs at 15 fps or more in every pattern on a 50 MHz 68030 in AGA mode, with lines drawn by the blitter, and Mesh fits on one bootable floppy.

**Architecture:** The soft copy (`build/soft.o`, C++ with `xfloat`) keeps the story code of `scene.c` but moves geometry to a 32-bit integer world (1/16 m), takes the camera and static geometry from tables the PC writes at build time, and emits a draw list instead of plotting. On AGA the blitter draws that list into 8 bitplanes as three layers; on RTG and on the PC a CPU plotter draws it into the chunky buffer without anti-aliasing.

**Tech Stack:** C/C++ (Bartman GCC 13, `m68k-amiga-elf-`), host gcc/g++, Python 3, AmigaOS graphics.library (QBlit, ScreenBuffers), Shrinkler (askeksa 17cff11), amitools `xdftool` 0.10.2, FS-UAE.

**Spec:** `docs/superpowers/specs/2026-12-22-fast-nofpu-engine-design.md` (approved by Paul 2026-12-22). Read it first.

## Global Constraints

- Work in the worktree `/home/paul/work/fpga/Xilinx/artix7/mesh-amiga-fast`, branch `fast-nofpu`, started from main `df24821`. Commit on that branch after each task; never push, never touch main.
- The 68040 FPU copy and the 68881/68882 copy do not change: PC float frames md5 stays `d3d9e2770b3813bf0a54d0e556ca230e` (`build/host music/mesh.mod 320 256 0 99999 97 | md5sum`), and `objdump -d build/f881.o` stays identical to the baseline from Task 1.
- New engine code goes under `#ifdef SOFT` (not `LEAN`: `LEAN` is also the 68881 copy). `amiga.c` may change only to add the BENCH switch, the STATS lines and the dispatch to the new AGA path; its FPU path behaves as before.
- `build/soft.o` must not reference any `__` helper (the Makefile check stays).
- Story, timing, objects and text stay as they are; `LOWDETAIL` stays off (a last resort, only with Paul's OK).
- No anti-aliasing in the soft copy. AGA no-FPU: 320x256 (200 on NTSC), 8 bitplanes as layers map = planes 0-1, links = planes 2-3, nodes/text/logos = planes 4-7.
- Integer world unit: 1/16 m in `int32`, origin The Hague, y up, as the km world now.
- Speed is measured on the cycle-exact 68030 at 28 MHz (FS-UAE `e4`); the 50 MHz figure is CPU time x 28/50 against blitter time as measured.
- Machine: at most 3 cores, at most 2 heavy jobs at once, everything under `nice -n 19`; one FS-UAE at a time (it uses Xephyr display :13).
- zsh does not split `$VAR` into words: put multi-flag commands in bash scripts. `rm` only with literal paths.
- Tests cost tokens: run the focused check while iterating, the full set once per task.

## Review Focus

1. **Quit while the blitter queue runs** (ESC, F10, mouse, CTRL-C) must wait for the queue before screens and bitmaps are freed: no crash, memory returned. Test in Task 6.
2. **LOOP** must restart the soft copy cleanly: the camera table and visible lists are indexed by tick and the blitter queue must be idle at the restart. Test in Task 6.
3. **Degenerate lines** (zero length, one pixel, horizontal, vertical, all 8 octants, ends on x = 0 / 319 and y = 0 / H-1) must give the same pixels from the blitter set-up as from the PC model. Test in Task 6.
4. **NTSC (H = 200)** and both RTG sizes must work from the same tables: tables store zoom, not focal length. Test in Task 2 and Task 6.
5. **`NOFPU` on a 68040 or 68060 with AGA** takes the same blitter path (copyback cache; the draw list is CPU-read only). Test in Task 9.

---

### Task 1: Baselines and the BENCH switch

**Files:**

- Modify: `src/amiga.c` (ReadArgs template, `run()`)
- Create: `tools/baseline.sh`

**Interfaces:**

- Produces: `Mesh BENCH` prints `bench: 12 frames in N/50 s (fpu F)` and returns; `tools/baseline.sh` writes `build/baseline/{fpu.md5,f881.dis}` and, with `check`, compares against them (exit 1 on any difference).

- [ ] **Step 1:** The worktree exists (created by the main session, with the spec and this plan untracked in it). Build `make Mesh build/host` there.
- [ ] **Step 2:** Add `BENCH/S` to the ReadArgs template. With BENCH, `run()` draws 12 frames at ticks `300 + i * 790` (i = 0..11) with the music stopped, shows each, and prints the line above with the time in 20 ms ticks. This replaces the scratch script `/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/benchify.py` (read it: it is the reference behaviour).
- [ ] **Step 3:** Write `tools/baseline.sh [check]`: builds, stores/compares the float md5 (command in Global Constraints) and `objdump -d build/f881.o`.
- [ ] **Step 4:** Run `tools/baseline.sh` on `df24821` to record the baseline, then `tools/baseline.sh check` after the BENCH change: expected `ok`.
- [ ] **Step 5:** Emulator: `/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/emu/e4/run.sh SECONDS shot-times...` with `MESH=<path to Mesh>`; the command it runs is the `SYS:Mesh ...` line in `e4/hd/Workbench3.1/S/Startup-Sequence` (edit it; `out.txt` gets the output). Run `Mesh BENCH NOFPU` and `Mesh BENCH NOFPU AGA`. Expected RTG: about `786/50 s`. Also `Mesh BENCH` on the 68040 emulator (`.../emu/e1/run.sh`) and on the 68882 config (`.../emu/e4/run882.sh`), for Task 9's check that the FPU copies did not change speed. Record both numbers and `Mesh STATS NOFPU AGA FROM 11` (pattern 11 to the end) in `docs/superpowers/plans/fast-nofpu-log.md`, the running log of every measurement in this plan.
- [ ] **Step 6:** Commit the spec, this plan, the log, BENCH and `tools/baseline.sh`.

### Task 2: Tables from the PC

**Files:**

- Create: `src/pre.h` (table formats, shared), `tools/precalc.c` (host generator)
- Modify: `Makefile` (rule `build/pre.c`, compiled into `build/soft.o` with the SOFT flags), `src/scene.c` (under `SOFT`: take the camera from the table)
- Test: `tools/pre_test.c` (host)

**Interfaces:**

- Produces in `src/pre.h`:

```c
typedef struct { int ex, ey, ez; short ax[9]; short zoom; int fogfar; int alt; short gE[3]; int gLim, gEl, gTan; short lon, lat; } PreCam;
/* ex..ez: eye, 1/16 m; ax: camR, camU, camF in 2.14; zoom 4.12; fogfar, alt, gLim, gEl: 1/16 m;
   gE: unit 2.14; gTan 16.16; lon, lat: 1/100 degree */
extern const PreCam pre_cam[DEMO_TICKS / 2 + 1];          /* even ticks */
extern const int pre_map_nl[][3], pre_map_eu[][3], pre_map_wo[][3];  /* mapinit() points, 1/16 m */
extern const int pre_coast[][3], pre_river[][3], pre_dots[][3];
extern const unsigned char pre_dotn[][2];
extern const short pre_star[][3];                          /* unit 2.14 */
extern const int pre_grid1[][3], pre_grid5[][3], pre_grid15[][3];  /* graticule points */
```

  (Exact sizes are the generator's to fill; keep these names. The 1-degree grid covers only the lon/lat window in which `graticule(1, ...)` is drawn with a level of 1 or more, found by running the scene.)
- Consumes: the float scene's globals after `fly()`: `camE`, `camR/U/F`, `fogfar`, `alt`, `gE`, `gEl`, `gLim`, `gTan`, `gLon`, `gLat`; the zoom passed to `camera()`.

- [ ] **Step 1: Write the failing test** `tools/pre_test.c`: for every 50th even tick, run the float scene to that tick and check that `pre_cam[t/2]` matches within: eye 1 unit (1/16 m) per 2^20 of distance from origin, axes 2 units of 2.14, zoom exact, fogfar 1/1000 relative. And for 1,000 random map points: `pre_map_*` equals `surf()` within 1 unit.
- [ ] **Step 2:** Run it: fails (no tables).
- [ ] **Step 3:** Write `tools/precalc.c`: links `src/gfx.c src/scene.c src/player.c` as a `-DHOST -DPRECALC` float build, steps `mod_tick()` for every tick, runs `scene_draw(t)` into a 64x48 buffer on even ticks, records the camera, then writes `build/pre.c`. Under `PRECALC`, `scene.c` exposes what the generator needs (`fly`'s outputs, the zoom, `mapnl/mapeu/mapwo`, `dotp`, `dotn`, `star`, the grid points); nothing changes for other builds.
- [ ] **Step 4:** Under `SOFT`, `scene_draw` sets the camera from `pre_cam[ticks/2]` (focal = H x zoom) instead of calling `fly()`, keeping every other use of `alt`, `gLon`, `gLat`, `gE`... intact.
- [ ] **Step 5:** Run `tools/pre_test.c`, `tools/test.sh` and `tools/baseline.sh check`: all pass. Check the table size (`build/pre.o` text+data) and note it in the log.
- [ ] **Step 6:** Commit.

### Task 3: Integer world, projection, fog

**Files:**

- Create: `src/fix.h` (SOFT only, included from `gfx.h` under `SOFT`)
- Modify: `src/gfx.c` (SOFT: `proji`, `linepi`), `src/scene.c` (SOFT: the bulk drawers use the tables)
- Test: `tools/fix_test.c` (host, `-DHOST -DSOFT` C++)

**Interfaces:**

- Produces:

```c
typedef struct { int x, y, z; } Vi;   /* world, 1/16 m */
typedef struct { int x, y, z; } P2i;  /* x, y: screen 16.16; z: view depth, 1/4 m (dot30 scale); z <= NEARI: behind */
Vi   tovi(V p);                       /* km xfloat to 1/16 m */
P2i  proji(Vi p);                     /* uses the current camera; shear as proj() */
void linepi(P2i a, P2i b, int hue, int lvl8);   /* lvl8: level x 256; near cut, fog, penw as linep() */
Vi   wobblei(Vi p);                   /* wobble() in integers, sine table */
```

- Consumes: `pre_cam`, the `pre_*` geometry (Task 2).

- [ ] **Step 1: Write the failing test** `tools/fix_test.c`: 100,000 random points at camera distances from 50 m to 60,000 km, through `proji` and the float `proj`: on-screen x, y equal within 0.25 px; z within 0.1%. `linepi` and `linep` give the same fog level within 1/16 of a level for 10,000 random lines.
- [ ] **Step 2:** Run it: fails.
- [ ] **Step 3:** Implement `src/fix.h` and the functions. Projection: `d = p - eye`, the three `dot30`-style products with the 2.30 axes, one reciprocal of z per point (`divs.l` 64/32 or a table, your choice), two multiplies. `outline`, `poly`, `graticule`, `lights`, `space` (stars) read their tables and call `proji`/`linepi` under `SOFT`.
- [ ] **Step 4:** Run `tools/fix_test.c`, then `tools/test.sh` (soft frames vs float within the existing limits) and `tools/baseline.sh check`.
- [ ] **Step 5:** Emulator: `Mesh BENCH NOFPU`, log the number.
- [ ] **Step 6:** Commit.

### Task 4: The draw list and the no-AA plotter

**Files:**

- Create: `src/dlist.h`
- Modify: `src/gfx.c` (SOFT: `line2` appends instead of plotting; `dl_plot`), `src/gfx.h`, `src/scene.c` (SOFT: `layer` set before each group), `tools/cmpframes.py` (new `--noaa` mode), `tools/test.sh`

**Interfaces:**

- Produces in `src/dlist.h`:

```c
enum { LY_MAP, LY_LINK, LY_NODE };
typedef struct { short x0, y0, x1, y1; unsigned char hue, lvl, layer, w; } DLine;  /* pixels; lvl 1..15; w 1..4 */
extern DLine dl[2][DL_MAX];   /* DL_MAX 4096; two lists: one built, one being drawn */
extern int dl_n[2], dl_cur;
extern int layer;             /* set by the scene before each group; LY_NODE by default */
void dl_plot(const DLine *l, int n);   /* chunky, no AA, the brighter level wins, sets cell[] */
```

- Layers by call site in `scene_draw` and its pieces: map, coast, river, grid, polder, seaside, lighthouse, mills, cities, Rotterdam, stars, space rim, static → `LY_MAP`; `links`, `pings`, `lights`' links → `LY_LINK`; nodes, labels, `say`, `words`, logos, landmarks, zoo, rocket, eruption, heart, `lights`' lamps → `LY_NODE`.
- Pen width: `w = round(pen x H / 480)` clamped to 1..4; drawn as `w` parallel one-pixel runs across the line.

- [ ] **Step 1: Write the failing test:** `cmpframes.py --noaa A B`: per frame, the share of float lit pixels (level 4 or more) with no soft lit pixel within 1 px, and the reverse. Limits: median at most 1%, worst at most 4%. Add it to `tools/test.sh` for `build/host_xf`, replacing the AA comparison for the soft copy.
- [ ] **Step 2:** Run it against the current `host_xf`: passes (the AA soft frames are close), then make `host_xf` use the draw list.
- [ ] **Step 3:** Implement the list, `layer`, `dl_plot`; the soft `scene_draw` ends with `dl_plot(dl[dl_cur], dl_n[dl_cur])` on RTG and on the PC; the AGA path (Task 6) takes the list instead.
- [ ] **Step 4:** `tools/test.sh`, `tools/baseline.sh check`; emulator `Mesh BENCH NOFPU` and `Mesh STATS NOFPU` (RTG): log.
- [ ] **Step 5:** Commit.

### Task 5: Profile, integer builders, visible lists

**Files:**

- Modify: `src/scene.c` (SOFT versions of the builders the profile shows), `tools/precalc.c`, `src/pre.h` (visible lists)
- Test: `tools/pre_test.c` (visible lists), `tools/test.sh`

**Interfaces:**

- Produces in `src/pre.h`:

```c
typedef struct { unsigned short first, count; } PreRun;   /* a run of points in one table */
extern const unsigned short pre_vis_at[];   /* per slot of PRE_SLOT ticks: index of its first PreRun */
extern const PreRun pre_vis[];
#define PRE_SLOT 8
```

  Per table (`pre_map_*`, grids, dots, stars) the runs that can be on screen and in front of the horizon at any tick of the slot, with a 10% screen margin.

- [ ] **Step 1:** Profile the current soft copy: the xfloat operation counter of `/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/cnt/` (`cnt.c`, `agg.py`; read them) on `host_xf`, plus STATS on the emulator. Log the top 10 functions.
- [ ] **Step 2: Write the failing test:** in `pre_test.c`, for every tick of 200 random slots, every table point that `proji` puts on screen (with margin) and in front of the horizon lies in one of the slot's runs.
- [ ] **Step 3:** Generate the visible lists in `precalc.c`; the bulk drawers loop over the slot's runs only.
- [ ] **Step 3b: Map simplification per zoom band (Paul, 2026-12-22).** In `precalc.c`, simplify the three map outlines (nl, Europe, world), the coast and the river per band of camera distance: bands are powers of 2 of `alt` over the ranges where each outline is drawn, only the bands the camera table visits. Douglas-Peucker (or similar) in world coordinates; a band's tolerance is 0.5 px at the nearest camera distance of the band for the 640x480 focal length (one table serves 320x256 too). At run time a frame picks its band from `alt`; the visible lists (`PreRun`) index the band's table. `SOFT` only; the FPU copies keep their full maps. **Test:** the soft copy with and without simplification through the same draw list and plotter: share of lit pixels with no counterpart within 1 px, median at most 0.2 %, worst at most 1 %; plus `Mesh BENCH NOFPU`. **Log:** points and lines per frame before and after, for patterns 10-12 and 16-24.
- [ ] **Step 4:** Give the builders on top of the profile integer versions under `SOFT` (expected `node`/`part`, `arc`/`links`, `ring`/`wave`, `box`/`mill`/`city`), one at a time, each followed by `tools/test.sh` and `Mesh BENCH NOFPU` (log). Stop converting when the next one would gain under 3%.
- [ ] **Step 5:** `tools/baseline.sh check`; commit.

### Task 6: AGA: blitter lines in layered bitplanes

**Files:**

- Create: `src/layers.c`, `src/layers.h` (shared by the Amiga and the PC: line set-up and plane values), `src/blit.c` (Amiga only: QBlit queue, clears), `tools/layer_test.c`
- Modify: `src/amiga.c` (dispatch: no FPU and AGA → the blitter path; STATS adds blitter ms), `src/host.c` (mode `layers`: renders through the PC model), `Makefile` (`blit.c`, `layers.c` built `-m68020 -msoft-float`, no FPU code)

**Interfaces:**

- Produces in `src/layers.h`:

```c
int  layer_value(const DLine *l);        /* the 8-bit plane value of a line, 0: not drawn */
void layer_palette(const unsigned char *pal, unsigned char *out768);   /* 256 colours from the 16x16 pal[] */
typedef struct { unsigned short con0, con1, size, apt, amod, bmod; long cpt_off; } BlitLine;  /* one plane's register set */
int  blit_setup(int x0, int y0, int x1, int y1, int bpr, BlitLine *b);  /* 0: nothing to draw */
void model_line(const BlitLine *b, unsigned char *plane, int bpr);      /* the PC model: the blitter's pixels */
```

  In `src/blit.c`: `void bq_start(struct BitMap *bm, const DLine *l, int n, int clear_y0, int clear_y1)`, `int bq_busy(void)`, `void bq_wait(void)`.
- Values (decided in the spec, exact here): map v = lvl >= 11 ? 3 : lvl >= 6 ? 2 : 1, not drawn below lvl 2; link v = hue == RED ? 3 : lvl >= 9 ? 2 : 1, not drawn below 2; node v = 1 + (hue with SEA, LAND, CITY taken as GREY) mapped to 1..13, not drawn below lvl 4. Value of a line = v shifted to its layer's planes.
- Palette: index i with node part n = i >> 4, link part k = (i >> 2) & 3, map part m = i & 3: n ? `pal[hue(n)][13]` : k ? (k == 3 ? `pal[RED][14]` : `pal[TEAL][k == 2 ? 12 : 7]`) : m ? `pal[GREY][{5, 9, 13}[m - 1]]` : black. `pal[]` is the soft `palette()`'s output, so every fade, saturation and kick still works.
- Pen width on AGA: `w` 1 or 2 (`w >= 3` drawn as 2); width 2 = a second line one pixel across.

- [ ] **Step 1: Write the failing test** `tools/layer_test.c`: `blit_setup` + `model_line` against a reference Bresenham for all 8 octants, lengths 0, 1, 2 and 300, horizontal, vertical, ends on x = 0 / 319, y = 0 / 199 / 255: identical pixels (the blitter's own rule; the reference must use the same rule: first pixel drawn, the Hardware Reference Manual's octant table). `layer_value` and `layer_palette` against the table above.
- [ ] **Step 2:** Run it: fails.
- [ ] **Step 3:** Implement `layers.c`. Use `/home/paul/work/amiga/amiga-bootcamp` for the blitter line mode (read it first).
- [ ] **Step 4:** Implement `blit.c`: `OwnBlitter` for the run of the demo is not allowed (the OS still needs it): use `QBlit()` with a `bltnode` whose function programs one blit per call (first the row-band clears of the 8 planes, then one OR line blit per set plane bit) and returns non-zero while work is left. Triple buffering as in the spec: scene N on the CPU while the blitter draws list N-1; then wait for it, show that buffer, queue list N into the next. Memory rule (Paul, 2026-12-22): chip RAM only for what the blitter/copper/DMA touches (bitplanes, copper lists, any blitter source buffer, music, pointer); draw lists, tables, the bltnode and QBlit state in `MEMF_ANY`/static data; the CPU never writes the bitplanes (the blitter clears them); `fbmem`/`cell` allocated only on paths that use them. Check: grep the `AllocMem`/`AllocVec` calls and log each with its flags.
- [ ] **Step 5:** `host layers` mode: the PC renders the whole demo through `layer_value`, `blit_setup`, `model_line` and `layer_palette` into PPM frames. Make a film `build/layers.mp4` of the whole demo (`ffmpeg`, as `make preview`) for Paul.
- [ ] **Step 6:** Emulator, `Mesh NOFPU AGA`: screenshots at 5 fixed ticks (use `FROM` and `BENCH`-style fixed ticks) match the PC model's frames for those ticks (same lit pixels, allowing 1% for timing). PAL and NTSC: also run the host model at 320x200.
- [ ] **Step 7: Review Focus tests:** (a) a Startup-Sequence with `Run >NIL: Mesh NOFPU AGA`, `Wait 20`, `Break 4` (or the CLI number Run printed), `Wait 3`, `Avail`: no guru, memory back to within 1 KB of before; (b) `Mesh NOFPU AGA LOOP FROM 24` for 30 s: it loops at least twice, picture correct after the loop (screenshot).
- [ ] **Step 8:** STATS: per pattern, CPU ms and blitter ms a frame, and the 50 MHz estimate `max(cpu x 28/50, blit)` as fps. Log a full run.
- [ ] **Step 9:** `tools/test.sh`, `tools/baseline.sh check`; commit.

### Task 7: Assembly in the hot loops

**Files:**

- Modify or create: under `SOFT` only, inline asm in `src/fix.h`/`src/gfx.c`/`src/blit.c`, or `src/soft_asm.s` assembled with `m68k-amiga-elf-as` and linked into `build/soft.o`.

- [ ] **Step 1:** From the Task 6 STATS and a fresh profile, list every function over 5% of the CPU frame time; log it.
- [ ] **Step 1b (Paul, 2026-12-22):** before writing asm, read `/home/paul/work/amiga/amiga-bootcamp/17_demoscene/` (`3d_rendering.md`, `timing_optimization.md`, `copper_effects.md`) and use the known demo-scene techniques where the profile points: reciprocal and multiply tables, octant-table blitter line set-up, register-resident loops, keeping the blitter busy without waiting on it. Log which technique each kept change uses.
- [ ] **Step 2:** For each, in order: write the asm version; it must pass the same test as the C (`fix_test`, `layer_test`, `tools/test.sh`); keep it only if `Mesh BENCH NOFPU AGA` improves by 2% or more (log both).
- [ ] **Step 3:** Done when the 50 MHz estimate is 15 fps or more in every pattern, or when no function over 5% is left. If patterns stay below 15 fps at the 50 MHz estimate after the assembly work and the map simplification (Task 5), log which patterns and whether each is CPU- or blitter-bound, and for each whether moving more lines to single-plane values would help it (only if blitter-bound), then stop and report: Paul decides. Fallbacks Paul may choose later, not applied in this plan (Paul, 2026-12-22): moving more lines to single-plane values (the layer values stay as Task 6 has them), streaming precomputed screen coordinates, and `LOWDETAIL` (last resort, only with Paul's OK).
- [ ] **Step 4:** `tools/baseline.sh check`; commit.

### Task 8: Packed Mesh and the floppy

**Files:**

- Modify: `Makefile` (`Mesh.packed`, `Mesh.adf`, `dist`), `.github/workflows/build.yml`, `README.md`, `Mesh.readme`

**Interfaces:**

- `make Mesh.packed`: `Shrinkler -c -h -3 -f DFF180 Mesh Mesh.packed`, fails if the result is over 800 KB (`stat -c %s`). `SHRINKLER ?=` path to the binary.
- `make Mesh.adf`: `xdftool Mesh.adf format Mesh ffs + boot install + makedir S + write <ss> S/Startup-Sequence + write Mesh.packed Mesh`; the Startup-Sequence is one line, `Mesh`. `XDFTOOL ?=` path.
- `dist`: `Mesh.zip` holds the packed `Mesh`; the release also attaches `Mesh.adf`.
- Local tools (already there): Shrinkler `/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/shrinkler/src/build/native/Shrinkler`, xdftool `/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/amitools/bin/xdftool`. CI: clone `https://github.com/askeksa/Shrinkler` at `17cff11` and `make`; `pip install amitools==0.10.2`; cache both like the compiler.

- [ ] **Step 1:** Makefile rules and the size check; `make Mesh.packed Mesh.adf` passes and prints the sizes (log).
- [ ] **Step 2:** The packed Mesh takes its arguments: on `e4`, `Mesh.packed BENCH NOFPU AGA` prints the bench line.
- [ ] **Step 3:** The floppy boots: an FS-UAE config like `e4` but `floppy_drive_0 = Mesh.adf` and no hard disk; a screenshot after 90 s shows the demo (AGA). Log the time to the first picture.
- [ ] **Step 4:** CI and docs: workflow builds and uploads `Mesh.adf` with the release; README build steps name both tools with copy-pasteable setup; Mesh.readme mentions the floppy and the no-FPU AGA look.
- [ ] **Step 5:** Commit. (CI only runs when Paul pushes.)

### Task 9: Final check

- [ ] **Step 1:** `tools/test.sh`, `tools/baseline.sh check`, `make dist Mesh.adf`: all pass.
- [ ] **Step 2:** Full demo on `e4`: `Mesh STATS NOFPU AGA` and `Mesh STATS NOFPU` (RTG); fps per pattern and the 50 MHz estimate per pattern in the log.
- [ ] **Step 3:** `NOFPU AGA` on the 68040 emulator (`/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/emu/e1`, same `run.sh`) for 60 s: correct picture (screenshot), no crash.
- [ ] **Step 4:** FPU copies unchanged on the emulator too: `Mesh BENCH` on `e1` and on `e4/a882.fs-uae` (the 68882 config; `run882.sh`) within 2% of the Task 1 numbers (record those in Task 1 as well).
- [ ] **Step 5:** Summary at the top of the log: per pattern before/after, sizes, what was not reached. Commit.
