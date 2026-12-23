# Mesh without FPU: less to compute

For Paul and the implementer. Written 2026-12-23 against commit 4a56250 (line numbers are
that commit's; `src/scene.c` is being changed right now, so go by the function names).
No project code was changed. This report is about the maths and the amount of work, not the
number format: the fixed-point conversion is the implementer's and is not repeated here,
nor is anything from `docs/optimise-nofpu.md`.

## The short version

1. **A fifth of the points belong to objects that draw nothing**, and 41 % of all projected
   points are off screen. Objects are only culled by fog distance, never by the view. In
   patterns 3-7 half to 84 % of the points are wasted this way.
2. **The seaside projects 504 points and 290-500 of them are off screen.** Its rows are
   straight lines: step along them in view space with additions and skip what is outside.
3. **A third to a half of the lines in the heavy patterns are 2 pixels long or less**
   (houses, far nodes, link arcs, label strokes). Each still costs a full line set-up and
   a blit. Level of detail by size on screen removes them with an error under 0.5 px.
4. **The blits, not the points, are the floor in patterns 8-12 and 16-24**: 1,200-2,400
   blits a frame at 82 us each is 100-200 ms at 28 MHz, against a budget of 119 ms for the
   whole frame. Every trick that removes a line counts twice. This part is not maths, but
   the numbers say it has to be said (section "Not maths").
5. Several things are computed every frame that never change (the figures' places on the
   globe: 4 sine series each, 44 figures) or are the same for every object (the mill's
   shape in view space).

Honest total: the proposals overlap, so they do not add up. My estimate for all of them
together is 100-130 ms of the 389 ms average frame at 28 MHz, and 150-250 ms in the heavy
patterns. With the implementer's conversion (the 140 ms of xfloat) the light patterns come
within reach of 15 fps at 50 MHz; the map and globe patterns do not unless the blit count
or the cost of a blit also drops.

## How this was measured

Counts are from two instrumented copies of the renderer built in my scratch directory
(nothing in the worktree was built or run): the float PC renderer with a counter per
object, and the no-FPU PC renderer (`host_xf`, `MESH_LAYERS=1`) with a tag per draw-list
line. Whole demo, 320x256, every 7th tick (1,372 frames). The object counts are from the
float path, so the outlines there are without the visible runs the no-FPU copy has.

Milliseconds are estimates from those counts and the unit costs of `fast-nofpu-log.md`:

| unit | cost at 28 MHz | from |
|---|---|---|
| a point with its line through `proji` + `linepi` + `line2i` | 80 us (2,200 cycles) | seaside: 40 ms for 500 points |
| a blit (QBlit feed) | 82 us | Task 7 step 1 |
| an xfloat operation | about 13 us | Task 5 step 1 |

68030 instruction times used (user's manual, cache hit, no effective address): `muls.w` 28,
`muls.l` 44, `divs.l` 90, `divu.l` 78 cycles. `muldiv` is 134, `dotv` about 170, so a
`proji` is about 800 cycles of arithmetic; the emulator measures about twice the sum of
the instructions (the log's caveat on Zorro III RAM).

### Points, per pattern (float path, a frame)

| pattern | points | in objects that drew nothing | off screen | `linep` calls |
|---|---|---|---|---|
| 0-2 | 670-850 | 10-50 | 380-590 | 680-840 |
| 3 | 1,286 | 660 | 967 | 1,257 |
| 4 | 1,427 | 611 | 837 | 1,444 |
| 5 | 1,085 | 368 | 589 | 967 |
| 6 | 1,504 | 1,052 | 1,249 | 1,437 |
| 7 | 1,359 | 475 | 633 | 1,496 |
| 8-12 | 1,130-1,440 | 44-153 | 263-480 | 1,270-1,620 |
| 13-15 | 1,035-1,130 | 146-169 | 677-754 | 1,090-1,180 |
| 16 | 1,642 | 347 | 641 | 1,754 |
| 17-21 | 940-1,600 | 66-319 | 45-362 | 620-1,560 |
| 22-24 | 1,350-1,630 | 80-276 | 497-638 | 1,260-1,620 |

Whole demo: 1,228 points a frame, 235 (19 %) in objects that drew nothing, 503 (41 %) off
screen; 1,241 `linep` calls, about 590 of them rejected after both ends were projected and
the fog and pen were worked out; only 21 a frame are rejected by the fog.

By object, whole-demo average a frame (points / of those in objects that drew nothing):
mills 98 / 55, cities 86 / 34, Rotterdam 24 / 12, nodes 170 / 38, links 206 / 30,
seaside 219 / 25 (but 160 off screen), polder 66 / 1 (31 off screen), sky 37 (35 off
screen), graticule 88 (46 off screen).

### Lines in the draw list, per pattern (no-FPU path, a frame)

| pattern | lines | blits | 2 px or shorter | hidden under earlier lines | of the lines: labels / nodes / links / houses+mills |
|---|---|---|---|---|---|
| 0-6 | 190-600 | 230-620 | 12-171 | 0-99 | small |
| 7 | 1,027 | 1,203 | 581 | 358 | 188 / 132 / 98 / 569 |
| 8 | 1,290 | 1,558 | 528 | 204 | 237 / 378 / 247 / 113 |
| 9 | 1,299 | 1,693 | 523 | 92 | 313 / 218 / 339 / 0 |
| 10 | 1,364 | 1,615 | 528 | 122 | 183 / 233 / 246 / 0 |
| 11 | 1,932 | 2,407 | 652 | 155 | 440 / 287 / 274 / 0 |
| 12 | 1,330 | 1,749 | 448 | 211 | 82 / 278 / 164 / 177 |
| 13-15 | 300-430 | 360-490 | 8-39 | 32-42 | small |
| 16 | 1,127 | 1,241 | 470 | 361 | 0 / 144 / 95 / 814 |
| 17 | 1,234 | 1,529 | 393 | 118 | 0 / 265 / 256 / 0 |
| 18 | 1,286 | 1,456 | 430 | 90 | 18 / 115 / 245 / 0 |
| 19 | 986 | 1,305 | 289 | 53 | 134 / 91 / 118 / 0 |
| 20 | 1,360 | 1,897 | 481 | 107 | 117 / 73 / 304 / 0 |
| 21 | 1,734 | 2,417 | 635 | 202 | 14 / 336 / 407 / 0 |
| 22-24 | 1,120-1,200 | 1,630-1,810 | 350-391 | 48-112 | 0 / 375-406 / 199-208 / 0-126 |

"Hidden under earlier lines": every pixel of the line was already set in all its planes,
so its blit changes nothing. Exact duplicates (same two ends) are only 0-87 a frame, so a
duplicate filter is not worth it; the hidden lines come from objects smaller than their
own detail.

## Proposals

The sections are grouped by subject; the ranking by milliseconds saved for the effort is
the table at the end. "Independent" means it does not touch code
the implementer is converting, or it is pure skip logic; "overlaps" means it replaces maths
the implementer would otherwise translate one to one, so it is worth telling him first.

### 1. Cull whole objects by the view

- **Where:** `scene.c: scene_draw()` (mill loop 2115-2121, city loop 2122-2127, node loop
  2152-2167), `mill()` 880, `city()` 968, `rotterdam()` 1002, `node()` 1173, `place()`
  1088, `links()` 1674, `ring()`/`wave()` 1782/1792, `label()` 1398, `graticulei()` 506.
- **Now:** the only object test is the fog distance, in xfloat with a square root
  (`len(sub(at, camE)) > fogfar`). A mill behind the camera gets its 76 points and 100
  lines; every line is then rejected on its own in `line2i`. `city()` is called for 53
  towns and takes `town()` and a `len()` for each before it looks at `grow <= 0`.
  `place()` builds the pose (8 sines, about 40 multiplies) of every node with `nfade > 0`.
  `links()` projects the points the Earth hides (`f1 = visi(w); q = proji(w)`): in patterns
  19 and 20, 270 and 214 of the 426 and 621 link points a frame.
- **Trick, two forms:**
  - **(a) From the PC, as the visible runs are (preferred):** `tools/precalc.c` already runs
    every tick once more for the runs. Let it record per slot of 8 ticks one bit per
    object (11 mills, 53 cities, Rotterdam, 55 nodes, 55 "pose needed", 105 links, the 12 + 6
    pings, 44 figures, 17 seaside rows): "drew a line in this slot on a screen 10 % larger".
    About 300 bits x 1,200 slots = 45 KB before packing, mostly zeros. The same pass gives
    the graticule's window per slot (the 1-degree window is 19 x 13 points; in patterns 8
    and 9, 216-233 of its 247 points are off screen).
  - **(b) At run time:** the object's centre to view space (9 `muls.l`, needed anyway for
    `lo_set`), then reject on `z + r < near`, `|x| > 0.6875 z + 1.25 r`,
    `|y| > 0.53 z + 1.14 r` (shifts and compares; the slack covers a 4 px pen), and on the
    squared distance against the squared fog limit (keeps today's Euclidean rule, no root).
  - In both: test `grow <= 0` and `lvl <= .02` before any maths; in `links()` call `proji`
    only when `f1 > 0`.
- **Precision:** none; the test is conservative. With (b) an object can appear a frame
  earlier or later at the fog limit, where its level is under 4 (not counted as lit).
- **Saves (estimate):** 20 ms on the average frame; 40-110 ms in patterns 3-7 (pattern 6:
  1,052 of 1,504 points), 35 ms in 16, 20-30 ms in 19, 20 and 22; 10-15 ms in 8 and 9 from
  the graticule window.
- **Risk:** low. For (a): a test like `pre_test`'s (no object that draws in a tick has its
  bit clear), table size on the floppy. **Independent.**

### 2. Seaside, dunes and polder: rows by additions, outside points not projected

- **Where:** `scene.c: seaside()` 699 (waves 719-730, dunes 731-739), `polder()` 842-865.
- **Now:** 11 x 25 wave points and 6 x 27 dune points, each `shorei` (4 `muls.l`) and
  `proji` (9 `muls.l` with 64-bit sums, 2 `muls.l`/`divs.l`). The rows run 7 km to each
  side of the hero; 58-100 % of the 504 points are off screen in every beach pattern
  (pattern 3: 501 of 504). Polder: 181 points on a regular grid, 60-125 off screen, 30 of
  them projected twice (the two loops share the points with odd `j` on every fifth `i`).
- **Trick:** per frame take the shore's three axes to view space once: `Sv = UX Xc + UZ Zc`,
  `Dv = UX Zc - UZ Xc`, `Yv = Yc` (`Xc`, `Yc`, `Zc` are the columns of `cax`). A row is then
  `base + i Sv`: three additions a point. A wave point adds `dw Dv + y Yv` with `dw`, `y`
  under 2,600 units: 6 `muls.w` against 2.14 axes. A dune point adds `y Yv` (3 `muls.w`).
  A polder point needs no multiply at all. Then the outcode (item 7a) on the view
  coordinates, and only points next to a visible segment are divided. A whole row is
  skipped when both its ends are outside the same plane by more than the wave's reach.
- **Precision:** keep the step and the sum with 8 more fraction bits (1/4096 m; the range
  is then 524 km, and these rows are inside the fog); the error is under 0.01 px. Do not
  round the step to 1/16 m: 26 steps of half a unit is 0.4 px at 500 m.
- **Saves (estimate):** 25-30 ms in the 12 beach patterns (0-4, 13-16, 22-24), 5-6 ms more
  where the polder shows; 14 ms on the average frame.
- **Risk:** low; with `wobon` the polder needs the world x and z too (two more additions)
  and 6 `muls.w` for the wobble's offset. **Independent** (already integer code).

### 3. Level of detail by size on screen, bounded at 0.5 px

What rounds onto pixels that are already drawn is not drawn. No content goes: the bound is
on the error, not on the detail.

- **3a. Houses** (`box()` 915, `city()` 968). A box 0.14-0.26 km wide seen from 60-100 km is
  under a pixel wide and 1-4 px tall, and still 8 points and 12 lines. When its half width
  on screen is under 0.5 px draw one vertical line (2 points); when it is also under 1 px
  tall, one dot. Measured: of the houses' lines a frame, 314 of 569 in pattern 7 and 313
  of 814 in pattern 16 are hidden under earlier lines, and 416 and 388 are 2 px or shorter.
  Saves (estimate) 50-60 ms in patterns 7 and 16, 15 ms in 8 and 12.
- **3b. Link arcs** (`links()` 1678: `n` is 8, or 14 for the world). Choose `n` from 2, 4,
  8 (14) by the arc's sagitta on screen: the chord error of `n` segments is `s / n^2`, so
  `n >= sqrt(2 s)` keeps it under 0.5 px. The values nest, so a change of `n` moves no
  remaining vertex. Keep the full `n` while `bad` (the jitter hashes `j`). Measured: 130-199
  of the 246-339 link lines a frame are 2 px or shorter in patterns 8-11, 17 and 18,
  133-169 of 304-407 in 20 and 21. A link point costs the arc, `visi`, the projection, a
  line and 1.1 blits, about 280 us. Saves (estimate) 35-45 ms in those 8 patterns.
- **3c. Far nodes** (`node()` 1201-1219). Beyond 11.7 km a node keeps its size: 6.1 px half
  height (`px < 7`, so only the body, the antenna and the tip). The back face is the front
  face shifted by `0.6 nsz` times the sway: at most 1.25 px. Draw the back face and the four
  depth edges only when that shift is 0.75 px or more (8 of 12 lines go otherwise); draw
  the tip's diamond as one line when `r < 1` px. A node line is 1.9 blits. Measured: 60-100
  node lines a frame are hidden in patterns 8-12, 17 and 21, and 131-236 of 287-406 are
  2 px or shorter. Saves (estimate) 15-25 ms in patterns 8-12, 17, 21-24.
- **3d. Circles:** the rim's 64 segments are needed only above 104 px radius (32 give
  0.5 px there); `ring()` 28 and `wave()` 40 likewise by radius. 1-3 ms in their patterns.
- **Precision:** under 0.5 px by construction, plus the rounding there is today. The frame
  comparison allows 1 px; 3c at 0.75 px is the closest to the limit.
- **Risk:** medium: a line appearing when a threshold is crossed. The thresholds sit where
  the two versions differ by under a pixel, so it shows as the one-pixel shimmer the
  rounding already gives. Check 3a and 3c on a film first. **Independent** (3b touches
  `links()`, which is being converted).

### 4. Links in view space, by forward differences

- **Where:** `scene.c: arci()` 1659, `leni()` 1653, `visi()` 1643, `links()` 1674-1725.
- **Now:** per arc point: 5 `mul16`, `leni` (3 xfloat multiplies, 2 adds, a square root
  with a `divu.l`), 3 `muldiv` (a `divs.l` each), 3 `mul16`; then `visi` and `proji`
  (9 `muls.l`, 2 `muldiv`). Per link 2-4 more xfloat lengths. A packet is two more full
  arc points and two projections for a piece 5 % of the arc long.
- **Trick:** with `A = a - GC`, `D = b - a`, the arc is
  `q(t) = GC + s(t) (A + t D)`, `s = k(t) / r(t)`, where `r^2 = |A|^2 + 2t A.D + t^2 |D|^2`
  and `k = ra + (rb - ra) t + 4h t(1 - t)` are both quadratics in `t`: two additions a
  step each. Rotate `A` and `D` to view space once a link (`GC` once a frame). A point is
  then 3 additions for `A + t D`, one root, one divide, 3 multiplies; it is already in
  view space, so `dotv` is gone. The root by one Newton step from the neighbour's value
  (`r` changes under 5 % a step). `vis` needs only `s (A.gE + t D.gE)` and `k`: scalars by
  the same differences. With `gRound = 0` (the 24 links of the first circle) there is no
  multiply at all: the chord and the parabola `4h t(1-t) Yc` are both forward differences.
  A packet is a point on the polyline already projected: interpolate between its two
  neighbours on screen.
- **Precision:** one Newton step leaves under 0.001 of `r` on the longest world arcs
  (0.17 px at the limb from 9,200 km); take two steps for circle 3. The packet moves along
  its arc, not off it, by under a pixel.
- **Saves (estimate):** a third to a half of the links' time: 15-20 ms where links show
  (49 ms on the average frame, 71-81 on the bench), plus 9 ms for the packets.
- **Risk:** medium (a rewrite of the arc; the heart morph with `0 < gRound < 1` needs the
  mix of both forms). **Overlaps:** `links()` is on the implementer's list now.

### 5. Nodes as billboards in view space

- **Where:** `scene.c: place()` 1127-1140, `node()` 1183 and `npt()` 1159, `say()` 1387,
  `label()` 1398.
- **Now:** `place()` builds each pose in world space from `camR`, `camU`, `camF` (6 vector
  scalings by sines, 3 by `nsz`); `node()` turns it back to view space with three `viewdi`
  (3 `km16` and 9 `muls.l` each). `npt()` is 3 `fixs` and 9 `mul16` a point, then two
  divides; each line then gets its own fog divide and pen conversion.
- **Trick:** in view space the camera's axes are the unit axes, so the pose is
  `r = nsz (cb ca, sb, -cb sa)`, `u = nsz (-sb ca, cb, sb sa)`, `f = nsz (sa, 0, ca)`: four
  sines and a few products, no world pose and no `viewdi`. Only the node's foot goes
  through `viewi`. The tip, `say()` and `label()` take their points from it in view space
  (the links of item 4 want view space too). The 8 corners are sums of `+-.55 r`, `+-.7 u`,
  `+-.3 f`: 9 multiplies for all 8. The face lies in the plane `z = -.3`: 6 `muls.w` a point.
  When `0.3 nsz / dist` times the node's size on screen is under 0.25 px (every node beyond
  about 6 km) project it affinely: one reciprocal for the node, no divide a point. One fog
  factor and one pen width a node, then straight to `line2i`.
- **Precision:** the affine form is off by at most 0.15 px at 6 km and 0.04 px for far
  nodes; close-ups (patterns 0-3, 13-15) keep the true projection. The fog level can
  differ by a part of one level.
- **Saves (estimate):** 20-25 ms in patterns 21-24 (11 nodes with faces, 355-494 points),
  about 10 ms on the average frame.
- **Risk:** medium. **Overlaps:** `place()` and `node()` are on the implementer's list now.

### 6. Text: strokes from a table in whole pixels

- **Where:** `gfx.c: text()` 624-641, `textw()` 617; `scene.c: label()` 1398, `sketch()` 1472.
- **Now:** a label is 5.3 px tall (`H / 48`): one grid step of the font is 0.89 px. Each
  stroke is 4 multiplies and a `line2i` with its clip; 243 of the 440 label lines a frame
  in pattern 11 are 2 px or shorter. `textw()` walks the string in xfloat for every label.
- **Trick:** the sizes are few and fixed by `H`. Per size, once: each glyph's strokes as
  pixel offsets, with strokes that fall on the same pixels merged and collinear ones
  joined. A character is then a few additions. Clip the string's box once: inside, no
  test a stroke; outside, nothing. Widths of the fixed strings in a table. In `sketch()`
  the 26 multiples of the two turned axes by addition, so a point is two table sums
  instead of 6 multiplies.
- **Precision:** a glyph is placed on a whole pixel: up to 0.5 px, as each stroke end is
  rounded now.
- **Saves (estimate):** 6-10 ms in pattern 11, 3-6 ms in 7-10, 19, 20; fewer lines by
  perhaps a quarter (not measured). The larger step is in "Not maths".
- **Risk:** low. **Independent.**

### 7. The pipeline itself

- **7a. Outcode before the divide** (`gfx.c: projvi()` 165, `linepi()` 191). Decide from
  the view coordinates with shifts and compares (`|x| > 0.6875 z`, `|y| > 0.53 z`, behind)
  which sides a point is outside of. `linepi` rejects a line whose ends share a side
  before anything else; a point is divided only when a line that survives needs it. Today
  the reject comes last, in `line2i`, after the fog divide and the pen. 41 % of points and
  about 590 of 1,241 `linep` calls a frame end there (float path; fewer where the runs
  already cut). Saves (estimate) 10-16 ms on the average frame, less after items 1 and 2.
  No precision cost.
- **7b. Fog without a divide** (`linepi()` 198-199: a `muls.l`/`divs.l` and two `mul16` a
  line). `1 / fogf16` once a frame; `t = mulhi(z, rec)`, then `1 - t^2` from a fixed table
  of 256 and one `muls.w`. Or one factor an object (items 5, 8). About 180 cycles a line:
  4 ms on the average frame, 8 ms on the busy ones. A level can differ by one step in 256.
- **7c. Levels the layers do not show** (`layers.h: layer_value()`): on the node layer a
  level under 4 has no value, on the others under 2. With `dl_keep` set return in `linepi`
  right after the fog. 17-139 lines a frame reach the list for nothing. About 1 ms.
- **7d. One reciprocal a point** instead of two `muldiv`: 2 ms. The log looked at this and
  left it; it is the smallest item here.
- **7e.** `fixs(pen, 16)` and `km16(penw)` (an xfloat multiply) are done for every line in
  `linepi()` 202-204: set them where `pen` is set. Part of the conversion.
- **Risk:** low. **Independent** (7e overlaps).

### 8. What never changes: tables, not arithmetic

- **Where and now:**
  - `scene.c: crowd()` 1509: `surf(lon, lat)` for each of the 44 figures every frame they
    show: 4 sine series and `turn()`, about 90 xfloat operations, 0.4 ms each (estimate).
    Also `eruption()` 1561, `rocket()` 1585, the two ends of the Afsluitdijk 1557.
  - `city()` 976-978: five hashes, a sine and a cosine a house a frame; all fixed per house.
  - `wave()` 1794: two `unit()` and two `cross()` for a frame that depends on the node only.
  - `place()` 1107: `dune(0, 0)` is a constant. `links()` 1679: `cut` is fixed per link.
  - `mill()` 897: `size` is always 1.3; 72 `mul16` a mill a frame multiply the table by it.
  - `rotterdam()` 1002: 110 projections for 53 different points (each Euromast ring point
    3 times, each crane point 2-3 times); sines of `i x 45` degrees four times an `i`.
- **Trick:** the PC writes the figures' and the four other places as `Vi` (48 x 12 bytes);
  the rest into tables at start. Project a shared point once.
- **Precision:** none. **Saves (estimate):** 6-8 ms on the average frame; 15-25 ms in
  patterns 8-12 and 17-21 (the figures part is 24-40 ms on the bench).
- **Risk:** low. **Overlaps:** tell the implementer not to convert `surf()` and `sind()`
  for these: they go.

### 9. One shape, many places: mills and houses

- **Where:** `scene.c: mill()` 880-913, `box()` 915-926, `gfx.c: lo()` 153.
- **Now:** every corner is a `lo()`: 9 `muls.l` with 64-bit sums. A mill is 76 of them, a
  house 8. All mills have the same shape, size and direction; all houses stand along the
  world's axes.
- **Trick:** the offsets in view space are the same for every mill of a frame: build the
  24 tower offsets once (by the 60-degree symmetry 33 `muls.w`: `r Xc`, half of it by a
  shift, `0.866 r Zc`, `y Yc`), then a mill is its base through `viewi` and additions. The
  four sails are 90 degrees apart: `c D`, `s D`, `c U`, `s U` (12 multiplies a mill) give
  all four; the hub is projected once, not four times. A house: `w Xc`, `h Yc`, `d Zc`
  (9 `muls.w`), its 8 corners by sums. One fog factor an object.
- **Precision:** offsets under 2 km against 2.14 axes: 6 mm at 100 m. None on screen.
- **Saves (estimate):** 1.2 ms a visible mill, 0.3 ms a house: 3-8 ms in patterns 3-7 and
  13-16 after item 1 has removed the invisible ones.
- **Risk:** low. **Overlaps** slightly (the sails' xfloat terms).

### 10. Circles, sky and stars

- `scene.c: space()` 568-580: the rim is 2 x 65 `lo()` calls with 6 `mulhi` each. Take the
  two axes to view space once; the far half of the circle is the near half negated; the
  glow ring is the first ring's offsets times 1.025 + 0.02 kick. About 1,950 multiplies
  become 390. 3 ms where space shows.
- `ring()` 1782 and `wave()` 1792: the same, with quarter symmetry (28 and 40 are multiples
  of 4): 12 and 23 multiplies a point become under 2. The wave's `vissi` becomes
  `D0 + cos Da + sin Db`. 1-3 ms in their patterns.
- `sky()` 805-813: 70 `lo()` calls, 63-68 of the points off screen in every ground pattern.
  Take `z` first (3 multiplies), then `x`, then `y`, as the stars do. 4 ms in ground
  patterns.
- **Independent.** No precision cost.

### 11. Outlines

- `scene.c: outliner()` 485: `vissi` (3 `mulhi`) a point. The PC knows per run and slot
  whether the horizon can matter: one bit in `PreRun.count`. 2-5 ms in the globe patterns.
- 16-bit steps between the points of a run (9 `muls.w` and additions instead of `proji`'s
  64-bit sums) would halve the tables and save about 270 cycles a point, but needs its own
  unit per band and the exact path under `wobon`. 5-10 ms in patterns 17-21 only: last.

### 12. Palette

- `scene.c: palette()` 1935: 768 `mul16` a frame, 6.4 ms. Keep per hue what it was built
  from (`s`, `g`, fade) and rebuild a hue only when that changed; `muls.w` on 8.8 x 0.16.
  3-4 ms. **Independent.**

## Looked at and not proposed

- **Caching between frames or ticks:** the camera moves every tick, so no projected point
  survives. Per-tick positions of the 55 nodes would be 3 MB.
- **Per-tick tables of the scene's scalars** (`ss()`, `win()` of M, R, P, alt): all are
  functions of the tick, but in fixed point with a constant reciprocal each is 3
  multiplies; a hundred of them are 0.5 ms. Not worth the bytes.
- **Rotation by recurrence for circles:** the tables with symmetry are cheaper (under 2
  multiplies a point against 3).
- **Second-order differences along meridians:** the cubic term is 12 px on the 1-degree
  grid at 100 km. Item 1's window is the answer there.
- **A filter for duplicate lines:** 0-87 exact duplicates a frame; item 3 removes their
  cause.
- **Link length from the towns instead of the tips:** up to 0.5 px at the arc's top; a
  root a link is cheap in integers.

## Not maths, but the numbers say so

Lines are not cheap yet. A blit costs 82 us of CPU at 28 MHz, and patterns 11 and 21 have
2,400 of them: 197 ms, 1.65 times the whole frame's budget. Of the 82 us only about 10 us
is register writes; the rest is the set-up and the queue's interrupt. Three things would cut this, all Paul's call:

- **Labels as blitter copies:** a label is 14-18 line blits now; pre-drawn glyphs or whole
  names would make it 1-2 copies. Pattern 11: about 400 lines and 500 blits less, 45 ms;
  20-30 ms in patterns 8-10, 19 and 20 (estimate).
- **Node lines are 1.9 blits each** (several planes a hue): 500-800 blits a frame in
  patterns 11 and 21-24. Paul's single-plane fallback would help exactly here, although
  no pattern is blitter-bound.
- **The cost of a blit itself:** the log's table attempt (398-421 ms against 435-450) was
  dropped because it drew nothing, not because it was slow.

Also not maths: `P2i` (16 bytes) is passed and returned by value through `proji`, `lo`,
`linepi`; the measured 2,200 cycles a point is well above the arithmetic's 1,400.

## Ranked summary

| # | proposal (section) | saves, average frame | saves, where it matters | effort | conversion |
|---|---|---|---|---|---|
| 1 | Cull whole objects by the view: bits from the PC, or a view-space test (1) | 20 ms | 40-110 ms in patterns 3-7 | M | independent |
| 2 | Seaside, dunes, polder: rows by additions, outside points skipped (2) | 14 ms | 25-35 ms in 12 beach patterns | S-M | independent |
| 3 | Level of detail bounded at 0.5 px: houses, link arcs, far nodes (3) | 25 ms | 50-80 ms in patterns 7-12, 16-21 | M | independent |
| 4 | Outcode before the divide, reject before the fog; fog without a divide (7) | 12-18 ms | everywhere | S | independent |
| 5 | Tables for what never changes: figures' places, house layout, wave frames (8) | 6-8 ms | 15-25 ms in 8-12, 17-21 | S | overlaps: do not convert `surf()` |
| 6 | Links in view space by forward differences; packets on the polyline (4) | 15-20 ms | 25-30 ms in 8-11, 17-21 | M-L | overlaps: `links()` |
| 7 | Nodes as view-space billboards, affine when far, one fog a node (5) | 10 ms | 20-25 ms in 21-24 | M | overlaps: `place()`, `node()` |
| 8 | Text strokes from pixel tables, one clip a string (6) | 3 ms | 6-10 ms in pattern 11 | S | independent |
| 9 | Mills and houses from shared view-space offsets (9) | 2-3 ms | 3-8 ms in 3-7, 13-16 | S-M | slight overlap |
| 10 | Circles by symmetry, sky by depth first, horizon bit a run, palette cache (10-12) | 5-8 ms | 5-10 ms in their patterns | S each | independent |

All milliseconds are estimates at 28 MHz from measured counts; the counts are measured.
The items overlap (a culled object saves nothing more by being cheaper): together about
100-130 ms of the 389 ms average frame, 150-250 ms in the heavy patterns. Rows 1-4 need
no number-format work and can go in beside the conversion; rows 5-7 change what the
implementer is converting today.

## Tools used (scratch, may be gone)

`/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/maths/`:
`patch.py` (per-object counters in a copy of the float renderer), `an.py`, `ob.txt`;
`xf/p2.py`, `xf/p3.py`, `xf/p4.py` (line length, source tag and hidden-line counters in a
copy of the no-FPU renderer), `xf/dl.txt`, `xf/tg.txt`, `xf/dup2.txt`.
