# Saddle: development notes

## Layout
`src/mesh.c|h` mesh, rotation, projection (C reference and the argument block for the assembly), Bresenham, `line_params`
(pure C, host-testable); `src/project.s` the projection in 68000 assembly; `src/blitline.s` blitter lines; `src/fast.c|h`
tables and the edge-drawing driver; `src/main.c` Intuition screen/window, loop, keys, REPORT/BENCH/LINETEST.
`build.sh` builds `saddle`, `saddle.adf` (just runs) and `saddle-test.adf` (REPORT, LINETEST, BENCH, then the demo).
Presets `J:\amiga\presets\saddle-{,test-}ks13|ks31.uae`; launchers `J:\amiga\Saddle (KS1.3|KS3.1).cmd`.

## Tests
- `tests/run_host_test.sh`: mesh maths, Bresenham and clipping, the blitter-line model against the Bresenham (420,736 lines:
  every pair in a 12x12 window plus random and mesh-length lines; 0 differ), the frame checksum `AE62C1DE`.
- `tests/run_asm_test.sh [p|b] [scale]` (vamos, about 3 min; `b` = blitter part only): `project.s` against `mesh_project_c`
  for 453 setups (grid 6..40, tilt, camera distance, curvature, window size, table and generic paths), 6,440 frames and 4.5M
  vertices, identical; `blit_line` registers against `line_params` for 60,000 random lines; pixels the registers draw
  (model blitter) against `line_draw`. `STUB=1` swaps in an empty `project.s` (red run).
  vamos has no blitter: the chip registers are a RAM block there.
- `saddle LINETEST` (on the emulator, in `saddle-test.adf`): 40,000 lines of six kinds (anywhere, mesh-length, ties) drawn by
  `line_draw` and by the real blitter, compared row by row, planes compared every 500 lines.
- `saddle BENCH`: checksums of the C and the fast path over 40 frames (must be equal; the C one equals the host test), ticks.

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
