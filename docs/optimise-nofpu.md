# Mesh without FPU: what to optimise

For the implementer. Target: the `xfloat` copy (`build/soft.o`) on a 68020/68030/LC040/LC060.
Written 2026-12-22 from the uncommitted tree. No code was changed.

## Do first

1. **N1** exact scene shortcuts (S, picture unchanged, also helps the FPU copy).
2. **N2** multiply without `bfffo`, and inline multiply, compare and constants (S).
3. **N3** integer front end for `line2()`/`thick()` (M, the biggest single item).
4. **N4** integer `proj()` (M).
5. Then N5..N8 in order. Stop and measure on the emulator after each of 1..4.

Honest expectation: all of it together roughly halves the frame time (0.2-0.9 fps becomes
about 0.4-2 fps on the 28 MHz 68030). Nothing here gives 10x. That would need a separate
16-bit integer scene as in the book, which is a second demo to maintain; not recommended.

## Where the time goes (measured on the PC, weights from the 68030 runs)

I built the xfloat engine on the PC with a counter in every operator, attributed to the
calling function, over 400 frames of the whole demo (every 24th tick, 640x480):

- 214k xfloat operations a frame: add 64k, mul 72k, compare 44k, int-to-real 16k, ftoi 11k, div 6.4k, sqrt 1.3k.
- With the main session's 68030 cost per operation these come to about 1.2 s a frame. The
  measured average frame is about 2.3 s. So about half the time is not the arithmetic
  itself but what is around it: in `build/soft.o` nearly every operator in `proj`, `vis`,
  `linep` and `line2` is a `jsr` with 16 bytes of arguments on the stack (`proj`: 326
  instructions, 25 calls, no inline `muls.l`).
- Share of the operation cost: `proj` 21%, `line2` 20%, `linep` 8%, `palette` 6.5%, `vis` 6%,
  `thick` 5%, `arc` 4%, `part` 4%, `place` 3%, `sind` 2%.
- Opening (ticks 0-1000): 99k operations, `palette` 14%, `place` 6%. Europe (pattern 11):
  370k, `line2` 24% (43 operations per drawn line, 48k compares). Globe (pattern 17): 299k.
- Pixels: 24k line steps a frame on average. The pixel loops are a small part; the line
  setup is the cost. This matches the emulator (320x256 is only 7% faster than 640x480).

## Recommendations

### N1. Exact shortcuts in the scene (S) - measured
Where: `src/scene.c`, `src/gfx.c`. I applied these in a scratch copy; the float PC build gives
**pixel-identical frames (1372 frames, 320x256, every 7th tick)** and the xfloat operation
cost drops **15% in the opening, 10% in Europe, 8.5% on the globe**.
- `place()`: after `nsz[i]` is set, add `if (nfade[i] <= 0 || (i && P < 2.6f)) { ntip[i] = m; continue; }`.
  The pose (8 sines, about 40 multiplies) is only used for a node that is drawn; `mix(m, tip, 0)` is `m`.
- `scene_draw()` node loop: move the `break` up, then
  `if (nfade[i] <= 0 && !(lfade[i] > 0 && nage[i] > 0)) continue;` before `vis(npos[i])`.
- `vis()`: add `viss(p)` for points on the sphere: `alt < 30 ? 1 : cl(4 * (dot(sub(p, GC), gE) - gLim) / (RE - gLim))`.
  For a point at radius RE the cone test in `vis()` can never be true (the cone touches the
  sphere). Use it in `outline`, `graticule`, `lights`, `wave`, `crowd`. `vis` goes from 11.9k to 8k operations.
- `linep()`: `if (penw > 0 && (w = penw * 480 / z) > pen) ...` saves a divide per line when `penw` is 0.
- `palette()`: the ramp (`.4*l/14 + .6*sqrt(l/14)`) into a table of 16, filled once. Removes
  768 square roots a frame. This one changed 13 pixels in 1 of 1372 PC frames (a palette
  entry off by one). Risk: none to the eye.
Verify: PC `build/host music/mesh.mod 320 256 0 99999 7 | md5sum` before and after (do the
palette change last, on its own); `tools/test.sh`. Emulator: 12-frame benchmark (now 1651/50 s).

### N2. Cheaper multiply, less calling (S) - code measured, speed estimated
Where: `src/xfloat.h`.
- `operator*`: the high long of the product of two normalised mantissas is always
  2^26..2^28, so the shift is 2 or 3. No `bfffo`, no separate path for the sign:
  `h = p >> 32; if (!h) return 0; n = ((h ^ (h >> 31)) & 0x08000000) ? 2 : 3; return raw(h << n, a.e + b.e + 32 - n);`
  Measured: `bfffo` count in `soft.o` 3208 to 373, the inline multiply is about 12
  instructions, and the PC xfloat frames are **identical** to today's (400 frames).
  A negative result can have |m| exactly 2^30; nothing in the frames noticed.
- `__attribute__((always_inline))` on `operator*`, `operator<`, unary minus, `operator int`,
  `ftoi`, `mk`, `raw`, `bits`, `xfloat(float)`. Leave `operator+` out of line (64 instructions).
  Today 229 call sites convert a float constant at run time (`xfloat::bits`, 51 of them in
  `place()`); with the attribute they are folded: 0 calls left.
- Cost: `.text` of `soft.o` 253 KB to 364 KB. Inlining everything gives 533 KB: do not.
Expected: 10-15% of the frame time (estimate: a multiply loses about half its
instructions, multiplies are a third of the operations).
Verify: PC `make build/host_xf`, frames identical to before. Emulator: the per-100k
operation benchmark (mul now 39) and the 12-frame benchmark.

### N3. `line2()` and `thick()` on integers (M) - estimate
Where: `src/gfx.c`, under `#ifdef SOFT`. `line2` + `thick` are 25% (average) to 31% (Europe)
of the operation cost, nearly all of it compares, clipping and slope setup.
Convert the four coordinates once to 16.16 fixed point (a shift each; the screen is at most
1280 wide). If any |coordinate| is 16384 or more (a point cut at the near plane), fall
through to today's code. Otherwise do reject, clip and slope with `int`, `muls.l` and
`divs.l` (64/32); the pixel loops already are integer.
Expected: 15-20% of the frame time. Risk: a line can move by 1/65536 pixel, so an
anti-alias level flips now and then; no-FPU copy only.
Verify: PC `host_xf` against the float `host`: the share of differing lit pixels must stay
at today's level (median 0.2%, worst 1%). Emulator: benchmark with `line2` returning at
entry is the floor (1140/50 s).

### N4. `proj()` with one exponent (M) - estimate
Where: `src/gfx.c: camera(), proj()`, under `#ifdef SOFT`. 31 operations a vertex, 1400
vertices a frame.
- `camera()`: keep `camR/camU/camF` as 2.30 integers too, and `W/2`, `H/2`, `H` as reals
  (today 2.6 int-to-real conversions a vertex).
- `proj()`: the three xfloat subtractions stay. Bring `d.x, d.y, d.z` to their largest
  exponent (two shifts), then the three dot products are 9 `muls.l` (high long) and 6
  integer adds, normalised once each. Skip the shear lookup when no band is set (a flag from `scene_draw`).
Expected: `proj` halves, 8-10% of the frame time. The same trick fits `vis()`/`viss()`.
Risk: last-bit differences, no-FPU copy only. Verify as N3.
This is the book's rule (origin in full precision, the rest in integers) in the form
that survives this world's range; see also amiga-bootcamp `17_demoscene/3d_rendering.md`, "Fixed-Point Arithmetic".

### N5. Small exact ones (S each) - counted, not applied
- `linep()`: `fogk = 1 / (fogfar * fogfar)` once a frame in `fly()`; then `lvl *= 1 - z * z * fogk`.
  Removes 1700 divides a frame. May flip a level on a rare line in the FPU copy: check the frame diff, or keep it `#ifdef SOFT`.
- `arc()`: `len(sub(a, GC))` and `len(sub(b, GC))` are the same for every segment of a link:
  compute them in `links()`. `arc` is 4-6% and has 326-906 square roots a frame.
- `space()`, `wave()`, `ring()`: the sines of fixed angles (`i * 5.625`, `j * 9`, `j * .2244`)
  into tables at init. `sind` is 2.5% average, 4.5% in Europe and on the globe.
- `palette()` in the no-FPU copy: per hue and channel one real, then the 16 levels with
  integers. The remaining 8.6k operations go to a few hundred (4% average, 10% in the opening).

### N6. Less to draw without FPU (S, visible) - estimate
A `#ifdef SOFT` detail level: links with 5 and 8 segments (now 8 and 14), every second
point of `map_europe`/`map_world`, the 5 and 15 degree graticule with half the lines, 130
stars. Expected 20-30% in the map and globe scenes, which are the slowest (0.2 fps).
The picture gets coarser: show Paul a PC film of `host_xf` first.

### N7. Node bodies in view space (M) - estimate
`part()` + `proj()` for every corner of a node is about 50 operations. Project the pose once
(`o` and the three axes into view space), then a corner is 9 multiplies and the divide.
About 5% of the frame. Last-bit differences; no-FPU copy only. Do it after N4.

### N8. A 68881/68882 copy
A 68030 with FPU now gets this copy. See `optimise-fpu.md`, F2.

## Looked at and rejected
- **320x256 RTG without FPU**: measured by the main session, 89 against 83 frames. Not worth a mode.
- **Blitter lines and clears on AGA** (the book; bootcamp `08_graphics/blitter_programming.md`):
  the lines are anti-aliased in 8 planes with "brightest wins"; the blitter cannot do that,
  and pixels plus clear plus copy are under 10% of a frame.
- **Faster c2p** (bootcamp `08_graphics/pixel_conversion.md`, Kalms): c2p is under 1% here.
- **64-bit fixed point for `real`**: add becomes 2 instructions, but fog squared (67000 km)^2
  and the horizon test overflow 32.32, and there is no 64-bit divide. Too many traps.
- **Sine table x16384 with `muls.w`**: 14 bits are not enough for a 6371 km sphere seen from 80 m.

## Tools I used (scratchpad, may be gone)
`/tmp/claude-1000/-home-paul-work-fpga-Xilinx-artix7-MinimigAGA-TC64/a91ca8f8-4d0f-499a-a3ea-f5372033bc27/scratchpad/cnt` (counting build: `b.sh`, `cnt.c`, `agg.py`),
`.../scratchpad/bis/fcmp.py` (frame compare of two host builds), `.../scratchpad/bis/ap.py` (the N1 edits as text replacements).
