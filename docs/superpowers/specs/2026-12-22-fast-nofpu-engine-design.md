# A much faster Mesh without an FPU

Design, 2026-12-22. Status: for Paul's approval.

## Intent

Mesh was made to show off the 68040/"060" core with FPU, and there it runs well. Without an
FPU it is a slide show: on a 68030 at 28 MHz (FS-UAE, cycle exact) a frame takes about 1.3 s
(12-frame benchmark: 786/50 s), 0.3-1.8 frames a second. Paul wants a no-FPU version that
runs like a demo: the old demo means of simpler maths, precalculation, assembly and the
blitter; and the whole thing on one floppy, as demos come.

## Goals (Paul's)

- **Machine:** an AGA Amiga with a 68030 at 50 MHz and no FPU (an A1200 with a Blizzard
  1230-class card).
- **Speed:** at least 15 fps in the heaviest scenes, about 25 fps in the rest.
- **Look:** no anti-aliasing. The blitter draws the lines, so the CPU is free for the maths.
- **Floppy:** `Mesh` packed fits on one 880 KB floppy, and a bootable floppy image starts
  the demo.

## Non-goals

- The 68040 FPU copy and the 68881/68882 copy are not changed (Paul: "it works perfectly").
- No 68000 or OCS version.
- No content cuts: same story, timing, objects and text. `LOWDETAIL` stays an option, off.
- RTG without FPU: no speed target. It gets the integer maths for free and keeps drawing
  in chunky with the CPU as now (designer's call).
- 68060 without FPU: its 64-bit `muls.l`/`divs.l` trap, as in today's `xfloat` copy; not
  made worse, not addressed.

## Anti-goals

- Any change in the FPU or 68881 copies' output or code.
- A second story to maintain: timing, fades and order of events stay in `scene.c`.
- Visible jitter in near objects (houses, the hero's dune) as the camera moves.

## Constraints

- Build: Bartman GCC 13 (`m68k-amiga-elf-`: gcc, as, ld, objdump), `elf2hunk`, host
  gcc/g++, Python 3 with PIL. GitHub Actions builds `make dist` on Ubuntu with the same
  tools: everything generated at build time must build there too.
- The soft copy is C++ (`-x c++ -std=gnu++20 -fno-exceptions -fno-rtti`, `-m68020
  -msoft-float -DSOFT`), linked `-r` into `build/soft.o`; the Makefile refuses it if it
  references any `__` helper. Inline asm is in use already (`mul16`, `muldiv`, `xfloat`).
- Shared files with `#ifdef SOFT`. `LEAN` is also set for the 68881 copy (`-DF881`), so
  new no-FPU code goes under `SOFT` only. `src/c2p.h` and `amiga.c`'s main path belong to
  the FPU copy: the no-FPU AGA display code is new, beside them, not a change to them.
- The emulator cannot run a 68030 at 50 MHz cycle exact. Measure on the cycle-exact
  68030 at 28 MHz (`e4`), with CPU and blitter time taken separately; the 50 MHz figure is
  the CPU part times 28/50 plus the blitter and chip-RAM part as measured.
- Build PC: at most 3 cores, at most 2 heavy jobs, `nice`.
- Size today: `Mesh` 1,069 KB: `.text` 692 KB (the no-FPU copy about 480 KB, every
  `xfloat` operation inline), `.rodata` 327 KB (the module 269 KB), `.bss` 161 KB.
  `xz -9e` packs it to 339 KB.

## What a frame holds (measured, PC renderer, whole demo, every 25th tick, 320x256)

| per frame | median | heaviest |
|---|---|---|
| points projected | 1,254 | 2,417 |
| of those on screen | 908 | 1,709 |
| lines | 1,002 | 2,188 |
| line pixels | 9,433 | 20,499 |

Some scenes project far more than they show (pattern 6: 1,559 projected, 340 on screen).
At 25 fps a 50 MHz 68030 has 2 million cycles a frame. Estimate with integer maths: about
500 cycles a point and 250 a line set-up, so the heaviest frame needs about 1.8 million
cycles before culling. The blitter runs at the same time.

## Approaches considered

**Where the precalculation runs.** On the PC at build time (**chosen by Paul**): the PC
renderer runs the same float scene code and writes tables into the no-FPU copy; no wait,
and the camera is exactly the FPU copy's camera. Rejected: on the Amiga at start (an
estimated half a minute to minutes for 9,600 camera states without FPU); keyframes from
the PC filled in at start (more code for little gain).

**The form of the fast engine.** An integer geometry core with the story left as is
(**chosen, designer's call**): positions in 32-bit integers, integer projection and line
set-up, static geometry from tables, assembly in the hottest loops; the scene's scalar
timing (`ss`, `win`, envelopes) stays `xfloat`. Rejected: a fixed-point type swapped in
for `V` (positions need km range, directions need fractions; `unit`, `cross` and `dot`
break); a separate 16-bit demo scene (a second story to maintain, anti-goal).

**Zoom levels.** Paul's idea was separate scales with their own origin and unit, so
points fit in 16 bits. One 32-bit unit of 1/16 m already reaches 134,000 km and holds the
whole scene (the farthest object is 13,400 km from the Earth's centre). On a 68030
`muls.l` 32x32 to 64 costs about what 32x32 to 32 costs; 16-bit points with `muls.w` would
save 1-2% of a frame but round near points to about 1 m, which shows as 1-5 pixels of
jitter at street level. **Chosen (designer's call): one 32-bit integer world.** The zoom
level is what selects a frame's tables, its fog scale and its visible lists.

**Drawing on AGA.** Paul chose the blitter over CPU drawing with an assembly
chunky-to-planar. That one would keep 16 fog steps and every colour, at an estimated 22 fps
median and 14-15 in the heaviest scenes; the blitter estimate is about 25 and 20-25, and it
leaves the CPU free.

## The design

### 1. Integer world and projection (`SOFT` only)

- A world point is three `int32` in 1/16 m; origin as now (The Hague, y up, Earth centre
  `GC` below). `d = p - eye` is three integer subtracts.
- The camera axes in 2.30, as `cax[]` now; view coordinates are the high longs of
  `muls.l` products, as `dot30()` does today.
- To the screen with one reciprocal of the depth a point; points behind the near plane keep
  their view coordinates for the clip, as now.
- Dynamic objects the scene builds in `xfloat` are converted to the integer point once (an
  exponent shift per axis) and take the same path. The builders the profile puts on top
  (expected: `node`/`part`, `arc`/`links`, `ring`/`wave`, `box`/`mill`/`city`, `wobble`)
  get integer versions under `SOFT`, in profile order.

### 2. Tables from the PC (build time)

A host tool built from `scene.c`/`gfx.c` in float, alongside `build/host`, writes tables the
soft copy includes:

- **Camera** per even tick (4,800 entries; an odd tick takes the one before): eye, axes,
  focal, fog distance, the horizon terms `vis()` uses (`gE`, `gLim`, `gTan`, `alt`),
  `gLon`/`gLat`. About 30-40 bytes an entry.
- **Static geometry** in the integer world: the three map outlines, coast and river, map
  dots and their neighbours, star directions, graticule points (the 1-degree grid only
  over the window the camera shows it in).
- **Visible lists**: per time slot (for example every 8 ticks), which runs of the static
  tables can be on screen and in front of the horizon, with a margin for the slot's
  camera motion. Points outside them are not transformed.
- The soft copy then skips `fly()`, `scene_init`'s geometry and most of `graticule()`.
- **Map simplification per zoom band (Paul's decision, 2026-12-22):** the PC simplifies the
  three map outlines (nl, Europe, world), the coast and the river per band of camera distance
  (powers of 2 of `alt`, over the ranges where each outline is drawn; only the bands the camera
  table actually visits are generated). Douglas-Peucker in world coordinates, with a band's
  tolerance 0.5 px at the nearest camera distance of that band for the 640x480 focal length
  (stricter than 320x256, so one table serves both). A frame picks its band from `alt`; the
  visible lists index the band's table. Under `SOFT` only: the FPU copies keep their full maps.
- The camera table keeps eye, axes, zoom, lon and lat (36 bytes an entry); `alt`, `fogfar` and
  the horizon terms follow from the eye at run time, as in `fly()`. `gLon` is stored taken into
  [-180, 180) (it reaches -355.7 degrees); the grid windows repeat every 360 degrees.

### 3. Lines as a draw list

The no-FPU scene does not plot. `linep`/`line2` clip, decide the layer and level, and append
a screen-space line (16-bit ends, layer, bit pattern) to a list for the current frame.

- AGA: the blitter draws the list (section 4).
- RTG: a CPU drawer plots the list into the chunky buffer without anti-aliasing (one pixel
  a step; the brighter level wins), then the existing copy to the card.

### 4. AGA: blitter lines in layered bitplanes

- 320x256, 8 bitplanes as three layers:

  | layer | planes | values |
  |---|---|---|
  | map, coastlines, grid | 2 | 3 grey steps by distance |
  | links and pings | 2 | 3 colours or steps |
  | nodes, text, logos | 4 | 15 colours |

- A line sets bits with the blitter's line mode (OR), one blit for each plane whose bit its
  value has. Within the map layer OR gives the brighter step where lines cross. Where node
  lines of different colours cross, a few pixels show a mixed colour (accepted).
- The palette makes the top layer win where layers overlap, and does every fade (scene
  changes, the lonely moment, the grey confusion, saturation): 256 entries computed per
  frame in integers and loaded each frame.
- Distance fog becomes the map layer's 3 steps; per-line levels elsewhere become the
  layer's palette level.
- Triple buffering: the blitter draws into one screen, clears another and the third is
  shown. Clearing only what was drawn (row bands from the draw list), by the blitter
  only: the CPU never writes the bitplanes (Paul, 2026-12-22). The CPU feeds the blitter from a queue
  (blitter-done interrupt or polling between scene steps), so the scene maths of the next
  frame runs while lines of this one are drawn.
- Text, logos and the shear glitch go through the same draw list (the shear moves line
  ends, as now).
- Memory (Paul, 2026-12-22: leave chip RAM bandwidth to the blitter): chip RAM holds only
  what the blitter, copper or other DMA reads or writes: the bitplanes (line mode's C source
  and D destination, the clear targets; the OS allocates them), copper lists, any blitter
  source or pattern buffer if one is added (`MEMF_CHIP`), the music copy and the pointer
  sprite. Line mode needs no chip source buffer: A and B data come from BLTADAT/BLTBDAT.
  What only the CPU touches (draw lists, tables, the bltnode, the QBlit code's state, work
  buffers) is `MEMF_ANY` or static data in the program's `MEMF_ANY` hunks. The chunky
  fb/cell buffers are not used on this path: allocated only on the paths that use them.

### 5. Assembly

Profile first, then where a function takes more than about 5% of a frame: the
transform-and-project loop over table points, the line set-up and blitter queue, the RTG
plot loop. Inline asm in C, or a `.s` file through `m68k-amiga-elf-as`; under `SOFT` only.

### 6. Floppy

- The integer engine should shrink the no-FPU code (inline `xfloat` is most of its 480 KB);
  the tables add an estimated 150-250 KB before packing.
- Pack `Mesh` with Shrinkler (Paul OK'd a cruncher; fetched and built 2026-12-22, commit
  17cff11): `-c` is required, or `AGA`, `NOFPU`, `LOOP` and `STATS` stop working; `-h` merges
  hunks. Today's 1,069 KB `Mesh` packs to 359 KB in 19 s and still runs (FS-UAE, 68030), but
  unpacking delays the first picture by about 20 s on the 28 MHz 68030 (about 11 s at
  50 MHz). The smaller integer engine shortens that. `-f DFF180` flashes the background
  while unpacking, as old demos did. The build checks that the packed file stays under
  800 KB.
- `make adf`: a bootable floppy image with `S/Startup-Sequence` running `Mesh`, which then
  starts in AGA mode (no Picasso96 on a boot floppy).
- Both tools have to be fetched, locally and in CI: Shrinkler built from source, and
  amitools' `xdftool` for the image (not fetched yet).

## Later

Fallbacks Paul may choose after seeing the results; not in this plan:

- Moving more lines to single-plane values (fewer blits a line): helps only where the blitter
  is the limit. The layer values stay as in section 4 until then.
- Streaming precomputed screen coordinates for the busiest patterns.
- `LOWDETAIL`: a last resort, only with Paul's OK.

## Verification

- FPU copy unchanged: PC float frames md5 `d3d9e2770b3813bf0a54d0e556ca230e` (320x256, every
  97th tick); disassembly of all non-soft code identical before and after.
- 68881 copy unchanged: `objdump -d build/f881.o` identical before and after.
- No-FPU picture: a PC model of the layered output (the same draw list, lines plotted with
  the blitter's pixel rule into planes, shown through the per-frame palette) renders the
  whole demo; compare it with the float renderer for missing or misplaced lines (lit-pixel
  positions within a pixel, ignoring the anti-aliasing), and a film for Paul to look at.
  FS-UAE screenshots on the real blitter at a few fixed ticks match the PC model.
- No jitter: a film of the dune and street scenes from the PC model.
- Speed: the 12-frame benchmark on the cycle-exact 28 MHz 68030 in AGA mode after each
  step, CPU and blitter time apart (STATS); at the end the full demo with fps per pattern,
  and the 50 MHz estimate per pattern. Done when every pattern is at least 15 fps at
  50 MHz by that estimate.
- Size: packed size printed by the build; the floppy image boots in FS-UAE (A1200, 68030).

## Left to the builder

The table format (generated C or `incbin`), the integer helpers, which builders to convert
and in which order, the blitter queue mechanics, the time-slot size of the visible lists,
where the asm lives, and how the host tool shares code with `build/host`.

## Before starting

- The N1-N7 optimisations are merged in the main checkout but not committed; they need a
  commit so an implementer's worktree can start from them.
- amitools needs fetching (Paul's go-ahead); Shrinkler is OK'd.
