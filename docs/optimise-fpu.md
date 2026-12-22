# Mesh with FPU on slower CPUs: what to optimise

For the implementer. Target: the FPU copy on a 68040 at 25 MHz, a 68060 at 50 MHz, and a
68020/68030 with 68881/68882. The picture on the FPU board must stay the same.
Written 2026-12-22 from the uncommitted tree. No code was changed.

## Do first

1. **F1** exact scene shortcuts (S, pixel-identical on the PC, 8-15% fewer float operations).
2. **F2** a 68881/68882 copy, so a 68030 with FPU leaves the no-FPU engine (M).
3. **F3** phase timers in `STATS`, before anything else is tuned (S). There is no trustworthy
   profile of the FPU copy on a slow CPU yet.

## What is known

- Measured by the main session: emulated A4000/040 (approximate timing), AGA 320x256: FPU
  engine 348 frames in 3:12 (1.0-3.2 fps), no-FPU engine 82 frames. So 4x, and still slow in
  the map and globe scenes. No cycle-exact 68040 or 68882 numbers exist.
- Measured by me (PC, counters in the xfloat operators; the FPU copy runs the same source):
  214k float operations a frame on average, 99k in the opening, 370k in Europe. By function:
  `proj` 21%, `line2` 20%, `linep` 8%, `palette` 6.5%, `vis` 6%, `thick` 5%, `arc` 4%.
- Measured by me (disassembly of `build/mesh.elf`): the FPU copy uses only `fsmul`, `fsadd`,
  `fssub`, `fsdiv`, `fssqrt`, `fsmove`, `fmove`, `fcmp`, `ftst`, `fsabs`, `fsneg`, `fmovem`, `fbcc`.
  **Nothing in it traps on a 68040 or 68060**: no `fint`/`fintrz`, no `fmovecr`, no
  transcendentals (list of trapped instructions: amiga-bootcamp
  `15_fpu_mmu_cache/68040_68060_libraries.md`). Nothing to fix there. The `fs*` forms do not
  exist on a 68881/68882, which is why `amiga.c` asks for a 68040.

## Recommendations

### F1. Exact shortcuts in the scene (S) - measured
The same changes as N1 in `optimise-nofpu.md` (pose only for nodes that are drawn, no `vis()`
for nodes that are not, the short `viss()` for points on the sphere, no divide in `linep()`
when `penw` is 0). Float PC build: **pixel-identical, 1372 frames**. Operation count: -15%
opening, -10% Europe, -8.5% globe (xfloat weights; for an FPU the shares differ a little).
The palette ramp table is the one change that is not exact (13 pixels in 1 of 1372 frames,
a palette entry off by one): leave it out of the FPU copy or accept it with Paul.
Also exact and not yet applied: the two `len()` calls in `arc()` hoisted into `links()`
(2 `fssqrt` per link segment; a square root is the slowest instruction used, about 100
cycles on a 68040), and tables for the fixed-angle `sind()` calls in `space()`/`wave()`.
Verify: PC `build/host music/mesh.mod 320 256 0 99999 7 | md5sum` and the same at 640x480,
before and after; `tools/test.sh`. Board: looks the same, `STATS` not slower.

### F2. A third copy for 68881/68882 (M) - estimate
Where: `Makefile` (a rule like `build/soft.o`: `gfx.c` + `scene.c` as C with
`-m68030 -m68881`, linked `-r`, own name prefix in `gfx.h` as `SOFT` does),
`src/amiga.c: run()` (`AFF_68040|AFF_FPU40` -> 040 copy; else `AFF_68881` -> this copy; else no-FPU).
Why: a 68882 multiplies in about 70 cycles (bootcamp `15_fpu_mmu_cache/fpu_architecture.md`),
the xfloat multiply costs about twice that on the emulated 68030, an xfloat add about three
times an `fadd`. Expected: about 2x over the no-FPU copy on a 68030 + 68882; less once the
no-FPU copy has its integer line and projection code.
Points to watch:
- Never run this copy on a 68040/060: GCC's 68881 code uses `fintrz` for `(int)` casts, and that traps there.
- `ftoi()` in `gfx.h` already has the `fmove.l` form under `__HAVE_68881__`; check it is taken.
- The 68881 computes in extended precision, so frames differ in the last bit from the 040
  copy. That copy is untouched; this is a new machine, not a change to the board's picture.
- Size: about 150 KB more in the executable (`.text` is 404 KB today, 253 KB of it the no-FPU copy).
Verify: PC cannot. Emulator: FS-UAE A1200, 68030 28 MHz cycle-exact with 68882: `Mesh STATS AGA`
against 89 frames today; then screenshots of three scenes against the 040 copy. Also start
it once on an emulated 68040 to see that the 040 copy is still chosen.

### F3. Measure before tuning the rest (S)
Where: `src/amiga.c: run()`, only with `STATS`. Sum `ReadEClock()` differences around
`scene_draw`, `blit`/`planar`, `palette()` and the `ChangeScreenBuffer` + `RectFill` part; print
the four shares at the end. Without this, F4..F6 are guesses. Also ask for one cycle-exact
run: FS-UAE has no cycle-exact 68040; the nearest honest number is the 68030 + 68882 run of F2.

### F4. Present and palette, per frame (S) - estimate, needs F3
- `palette()` in `amiga.c` builds the LUT and calls `LoadRGB32` for 256 colours on every
  frame. Keep the last `pal[]` and skip when equal. Small: the kick changes it on most frames.
- RTG: a full-screen `RectFill` on the next buffer every frame. Fast with a blitter on the
  card, slow on a card without one. If F3 shows it, clear only the cells drawn into that
  buffer two frames earlier, as the AGA path does with `was[]`.
- AGA c2p (`c2p.h`, through an array in memory): the main session measured it about equal to
  the RTG copy and under 1% without FPU. A Kalms routine (bootcamp
  `08_graphics/pixel_conversion.md`) only pays once the scene runs above about 10 fps.
Risk: none to the picture. Verify: `STATS` shares from F3, before and after.

### F5. Divides and rounding-mode switches (S) - counted
- 6.4k divides a frame; `fsdiv` is about 8 times an `fsmul` on a 68040. `linep()`: the fog term with a
  per-frame `1 / (fogfar * fogfar)` removes 1700 of them. It can flip the level of a rare
  line by one: compare frames, and keep it only if the diff is empty or Paul accepts it.
- The 040 copy writes FPCR in 21 places, for C `(int)` casts of reals (`(int)(T * 125 / 60.f)`,
  `(int)(T * 50)`, `(int)a->lon`). An FPCR write is slow on a 68040 and empties the pipeline
  on a 68060. Most are once a frame; the ones inside `lights()` and `rocket()` loops can be
  computed once before the loop. Exact.
Expected: about 1% each. Do them only together with F1. The 68040 timings here and in F1 (divide about 8 multiplies, square root about 100 cycles, slow FPCR write) are from the Motorola manual as I remember it, not measured.

### F6. Integer line setup in the 68881 copy only (M) - estimate
`line2()` does 43 float operations per drawn line in Europe, half of them compares; a
compare plus branch on a 68882 costs about as much as a multiply. The integer front end of
N3 (`optimise-nofpu.md`) can serve the F2 copy too. Do **not** put it in the 040 copy: there
float compares are cheap and the pixels would no longer be identical.
Expected: 10-15% on a 68030 + 68882. Verify as N3, with the F2 emulator run.

## Not worth doing
- **A 68060 build**: the 040 code has nothing a 68060 emulates; a third/fourth copy for scheduling only is not worth 150 KB.
- **Lower resolution for slow FPUs**: the pixel count is not the cost (640x480 RTG and 320x256 AGA give the same frame rate).
- **Blitter lines/clears**: see `optimise-nofpu.md`, rejected for the same reasons.
