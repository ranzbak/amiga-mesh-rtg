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
