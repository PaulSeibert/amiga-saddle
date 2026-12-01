# Saddle: development notes

## Layout
`src/mesh.c|h` mesh, rotation, projection (C reference and the argument block for the assembly), Bresenham, `line_params`
(pure C, host-testable); `src/opaque.c` the opaque (hidden line) reference; `src/project.s` the projection in 68000 assembly;
`src/blitline.s` blitter lines; `src/opaque.s` the opaque renderer in assembly; `src/fast.c|h` tables and the edge-drawing drivers; `src/main.c` Intuition screen/window, loop, keys, REPORT/BENCH/LINETEST.
`build.sh` builds `saddle`, `saddle.adf` (just runs), `saddle-test.adf` (REPORT, LINETEST, BENCH, then the demo) and `saddle-bench.adf`
(REPORT, `BENCH 24`, `BENCH 40` to `Work:saddle-bench24.txt` / `saddle-bench40.txt`, no LINETEST: the quick benchmark disk).
Presets `J:\amiga\presets\saddle-{,test-,bench-}ks13|ks31.uae`; launchers `J:\amiga\Saddle (KS1.3|KS3.1).cmd`.

## Tests
- `tests/run_host_test.sh`: mesh maths, Bresenham and clipping, the blitter-line model against the Bresenham (420,736 lines:
  every pair in a 12x12 window plus random and mesh-length lines; 0 differ), the frame checksums (`checksum` = see-through, `opaque checksum`; see Milestone 3 for the values at the default grid; `AE62C1DE` was grid 18 / surface 0).
- `tests/run_asm_test.sh [p|b] [scale]` (vamos, about 3 min; `b` = blitter part only): `project.s` against `mesh_project_c`
  for 453 setups (grid 6..40, tilt, camera distance, curvature, window size, table and generic paths), 6,440 frames and 4.5M
  vertices, identical; `blit_line` registers against `line_params` for 60,000 random lines; pixels the registers draw
  (model blitter) against `line_draw`. `STUB=1` swaps in an empty `project.s` (red run).
  vamos has no blitter: the chip registers are a RAM block there.
- `saddle LINETEST` (on the emulator, in `saddle-test.adf`): 40,000 lines of six kinds (anywhere, mesh-length, ties) drawn by
  `line_draw` and by the real blitter, compared row by row, planes compared every 500 lines.
- `saddle BENCH [n] [F]`: checksums of the C and the fast path over 40 frames, see-through and opaque (each pair must be equal; the C
  ones equal the host test's `checksum` and `opaque checksum` for n = GRID_N), ticks. F also times the C reference (slow).
- Opaque tests: `tests/opaque_tests.h` (host, in `run_host_test.sh`): the E/F step forms of `opaque.s` against `line_draw` (260,000 lines),
  a flat sheet gives opaque == see-through at every yaw (the no-fold case), a synthetic folded 4x4 mesh in orientations 0, 1 and 2 gives exactly
  the expected pixels (the row behind a crest is gone, the row above it shows), opaque is a subset of see-through for every surface and
  yaw, the nearest strip is always complete, and the painter's-cells oracle (below) agrees within 1% of its lit pixels. `tests/asm_test.c`
  (`tests/run_asm_test.sh [O] [scale]`; `STUB=2` = the empty-assembly red run): `opaque.s` against `mesh_opaque_c` on 42,000 single edges
  (every octant, ties), 400 random vertex layouts in all 4 orientations, and real frames for all 5 surfaces, grids 6..40, tilts, distances.

## Milestone 1 (C only), WinUAE A500 KS1.3, 320x232, 18x18 grid
BENCH ticks (1/50 s) for 40 frames: project 98, draw 513, whole frame 615 (3.2 fps). First version of the line drawer did a
32-bit multiply per pixel: draw was 951. Checksum `320x232 40 frames: AE62C1DE` identical on the host and the Amiga.

## Milestone 2 (68000 projection + blitter lines), same setup
| BENCH, 40 frames | project | draw | frame | fps (raw) |
|---|---|---|---|---|
| C reference (`C ...` lines) | 107 | 512 | 623 | 2.7 |
| fast path (first build) | 44 | 101 | 147 | 13.6 |
| fast path (window test skipped when provable, no dummy read per line) | 45 | 98 | 144 | 13.9 |

Both checksums are `AE62C1DE`: the fast path is **pixel-identical** to the C Bresenham (LINETEST: 40,000 lines, 0 differ).
With WaitTOF the live demo runs at multiples of 20 ms: 72 ms a frame is four vertical blanks, 12.5 fps (the window title shows it).

### How it works
- **Projection** (`project.s`): the same arithmetic as `mesh_project_c`. The per-column and per-row products are built per frame
  (6 `muls.w` per grid line, left shifted by 6 so `>> 10` is a `swap`); z*cos/sin(tilt) is precomputed at setup. The perspective
  divide `kbase/den` is a table (`ktab`, built at setup with the same `divs`, one entry per possible depth) whenever it is
  proven that no vertex gets behind the camera and the 16-bit quotient cannot overflow (the default and most settings); then
  a vertex costs two `muls.w`, a table read and adds. Otherwise the generic loop does the `divs` and the `den < 400` test. When
  a per-frame box bound shows every vertex inside the window the window test is skipped too.
- **Lines** (`blitline.s`): OCS line mode, `BLTCON0 = start bit | $0BFA` (A, C, D, D = A or C: the C drawer ORs), solid texture,
  octant codes `SUD $10 / AUL $04 / SUL $08`, `BLTAPTL = 4s - 2l - 2`, `BLTBMOD = 4s`, `BLTAMOD = 4s - 4l`, `BLTSIZE = (l+1)<<6|2`.
  The **-2** is the whole fidelity story: with the textbook `4s - 2l` the blitter steps the short axis when the error term is
  `>= 0`, the C Bresenham when it is `> 0`; they differ at exact ties (`l = 2s`, and later in the line). Host model of the
  textbook version: 142,063 of 420,736 lines differ (807,906 pixels). With `-2`: 0 of 420,736, and 0 of 40,000 on the real blitter.
  The CPU computes the next line while the blitter draws the last; the only wait is just before the registers are written.
- **Edges outside the window** or with a vertex behind the camera: `mesh_draw_blit` draws the inside ones by blitter and the
  others by `line_draw` (exact per-pixel clip) after waiting for the blitter. `FAST_PATH 0` in `main.c` selects the C path.
- `OwnBlitter` only around the edge loop; `BltClear` is started without waiting so the blitter clears while the CPU projects.

### Where the time goes, and why not 25 fps
`draw` is 98 ticks / 40 = 49 ms for 684 lines = 72 us = about 510 CPU cycles a line, measured. The assembly of one line is
about 470 cycles counted by hand (vertex fetch 90, start address and BLTCON0 80, dx/dy/octant/slope 150, registers 108, wait 26
and loop), so the line stage is CPU-bound, not blitter-bound: the blitter needs only about 15 us for an average 12 pixel line,
and on a stock A500 (code and data on the chip bus) the CPU barely runs while it draws. The projection is 45/40 = 22 ms for
361 vertices (about 430 cycles each measured; about 320 counted: two `muls.w` 110, table read, 5 long loads and adds, 3 swaps,
stores, window test 40 on the safe path). The 40 ms budget would need roughly 15 ms + 20 ms. The measured ceiling of this design is
about 14 fps raw (12.5 live). Ideas not done, each worth 5-10%: per-vertex start records (address, BLTCON0) in one prepass, a
slope table indexed by (dx, dy) for |d| <= 31 (saves the octant branches; 40 KB, built at start), skipping the A/B column
products by caching them per yaw step (not exact), a 68020+ path.

## Tuning against the reference frames (see SPEC.md)
The reference frames look more curved (try K 8..12) and steeper than 20 degrees (tilt 90..150); mesh density looks like 28-34.
All live: `J/K`, `Up/Down`, `+/-`. More vertices cost linearly: 28x28 is about 2.4x the 18x18 time.

## Milestone 3 (opaque mode), 2026-11-30
Paul's look is the default now: surface 4, 24x24 (40x40 via the grid keys, 1.7 fps), tilt 69, D 350, opaque, one bitplane. **O** toggles see-through (the title says `Opaque` or `Wire`).
Definition, algorithm comparison and tests are in docs/SPEC.md (Milestone 3 plan). Short version: strips of edges near to far along the grid axis
most aligned with the view, a per-column hull [T,B], a pixel is visible iff y <= T[x] or y >= B[x] of the hull at the start of its strip.

### What it looks like against a painter's algorithm
`tests/opaque_tests.h` carries the textbook oracle (cells far to near, each erases its projected quad per row and draws its outline). On the
default look over 64 yaws: see-through 8,480 lit pixels, opaque 6,860 (19% hidden), oracle 6,862, opaque vs oracle differ by 4 pixels on
average (worst frame 43), i.e. under 0.1%. The horizon does not need the cell fills the oracle needs, and the C and assembly versions are
bit-identical to each other (checksums below).

### Measurements (BENCH, 40 frames at yaw f*25, surface 4, tilt 69, D 350, stock A500 / 68000, WinUAE, ticks of 1/50 s)
| grid | machine | see-through frame | opaque frame | opaque edge pass | project |
|---|---|---|---|---|---|
| 24x24 | KS1.3 | 247 (8.1 fps) | 596 (3.4 fps) | 522 | 74 |
| 24x24 | KS3.1 | 236 (8.5 fps) | 582 (3.4 fps) | 512 | 73 |
| 40x40 | KS1.3 | 651 (3.1 fps) | 1205 (1.7 fps) | 1016 | 190 |
| 40x40 | KS3.1 | 632 (3.2 fps) | 1177 (1.7 fps) | 991 | 188 |
fps = 2000 / ticks, raw (no vertical-blank wait). Checksums (identical on the host, KS1.3 and KS3.1, C reference = assembly):
24x24 see-through `06431360`, opaque `304E8C87`; 40x40 see-through `EB2604F4`, opaque `01883311`.
(The see-through checksum at 40x40 and surface 4 differs from the old `AE62C1DE`, which was grid 18 / surface 0.)

### Where the time goes, and the ceiling
The opaque edge pass is a CPU pixel loop: about 150 cycles per visible pixel (test 40-100, Bresenham step 55, loop 10) and 300 cycles of
setup per edge. 40x40 = 3,280 edges and about 20,000 pixels: 3.5 M cycles (0.5 s). The blitter cannot help, because the visible part of an
edge is decided per pixel; and an edge is only 5-8 pixels, so the blitter's own 470 cycles of line setup is not much cheaper than the loop.
The painter's-cells version needs about two blitter lines per edge (outline for the fill plus the visible line) and was estimated at the same
cost or worse, so it was not built. **Ceiling of this design on a stock 68000: about 1.7 fps at 40x40 and 3.4 fps at 24x24.**
Ideas, not done (each a few percent unless noted): chain the lateral edges (the next edge starts where the last ended: saves about
150 of the 300 setup cycles, 7%); copy only the strip's column range at a strip end (the full-width copies cost roughly 5% by estimate, not measured); the
immediate-update horizon (drops the Tn/Bn arrays and the copy: -12%, but order dependent, needs a new definition); a 68020/030 path
(not measured; the loop is all word accesses to chip RAM); a smaller grid (24x24 measured 2.0x faster than 40x40).

### Unverified
WinUAE only (cycle-exact timing is the 68000's, but no real hardware). To prove on a real A500: boot `saddle-bench.adf` and compare the
two `Work:saddle-bench*.txt` files with the numbers and checksums above; Paul can run it.
