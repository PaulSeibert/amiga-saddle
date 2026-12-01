# Saddle: SPEC

Amiga recreation of a classic AT&T UNIX PC wireframe demo: a rotating hyperbolic paraboloid
(z = K*x*y) as a green wireframe mesh on black. C, AmigaOS 1.3+ (V33 APIs only), 68000, no FPU.

## Source of truth
Paul's spec (pasted 2026-11-30) plus three reference frames from the original demo
(`Downloads\Capturegh.PNG`, `Capture4.PNG`, `Capture5.PNG`). Everything marked **verify** is a tunable.

## Surface and mesh
- z = K*x*y for x, y in [-H, +H]. H = 100, K = 0.005 (corners z = +-50). **verify**
- GRID_N quads per side: default 18 (19 x 19 = 361 vertices), compile-time default, 8..40 at run time. **verify**
  Edges drawn once (right and down neighbours): 2*N*(N+1) = 684 segments at N = 18.
- Wireframe only. No fill, no hidden-line removal.

## Timing
- Angle unit 1024 per turn; Q8 accumulator; one turn = 7.75 s. **verify** (measured 7.5-8 s)
  step per vertical blank: PAL (50 Hz) 676, NTSC (60 Hz) 564. Detect with `GfxBase->DisplayFlags & PAL`.
  `idx = (angle >> 8) & 1023`.
- **Interpretation:** the angle advances by `step * (vertical blanks elapsed since the last drawn frame)`,
  so a turn takes 7.75 s whatever frame rate the 68000 achieves. `#define TIME_COMPENSATED 0` gives the literal
  "same step per drawn frame" (turn time then depends on fps).
- Frames are synchronised to the vertical blank (WaitTOF before the copy).

## Rotation and projection
- Yaw (around Y) = idx; pitch (around X) = TILT, default 57 units (about 20 deg) **verify**; roll 0. Yaw first, then pitch.
- 1024-entry sin/cos table, scale 1024, generated at build time. Integer maths only (world coordinates in Q3,
  matrix and trig in 10-bit fractions, one 32/16 divide per vertex).
- sx = CX + x*D/(z+D), sy = CY - y*D/(z+D). D = 350 **verify**. Vertices with z+D too small are skipped (their edges too).
- The mesh is scaled to fill about 60% of the drawing height **verify** (`SIZE_PCT`).

## Display
- Custom lowres screen, 1 bitplane, 2 colours: 0 black, 1 bright green $0F0 (alternative $0A0, key G). **verify**
- Screen height 256 on PAL, 200 on NTSC. One window with title and close gadget fills the screen below the title bar
  (a homage to the original's titled window); the mesh is drawn into its inner area.
- Off-screen 1-plane bitmap cleared by the blitter (`BltClear`), lines drawn by integer Bresenham with exact
  per-pixel clipping, then copied to the window after WaitTOF. With one bitplane the copy finishes well ahead of the
  beam (no tearing). **Deviation from the spec's "two bitplane sets":** this is double-buffering by copy, which is
  simpler and equivalent for one plane; true page flipping (as in Rubik's full screen) can replace it if wanted.
- Exit: close gadget, mouse click, Esc or Q. All resources freed.
- Tuning keys (run time): `+`/`-` grid size, Up/Down tilt, `[`/`]` camera distance D, `G` green shade, Space pause.
  The window title shows grid, tilt, D and fps.

## Observations from the reference frames (not in the spec)
- `Capturegh`: saddle, dense mesh (about 28-34 lines per side by eye), steeper view than 20 degrees (about 30-45), a caption at the bottom.
- `Capture4`, `Capture5`: other surfaces in a titled window on the desktop (a cosine bowl/ridge, a peaked ripple):
  the original appears to cycle through several surfaces. Out of scope; `surface_z()` is one function so more can be added.

## Targets
- 25 fps PAL on a stock A500 (spec). Milestone 1: C Bresenham, measure; milestone 2 (if short): blitter line mode.
- Host and Amiga must produce the same BENCH checksum (same C code); any faster line drawer must stay pixel-identical.

## Tests (TDD)
- `tests/run_host_test.sh`: 361 vertices, 684 edges, step constants, projection sanity (known corners), Bresenham
  properties and exact clipping (visible part of a clipped line == same pixels of the unclipped line), frame checksum.
- `saddle BENCH` on WinUAE: ticks and checksum; must equal the host checksum.

## Revision 2 (2026-11-30): surface and orientation from the frame-by-frame video analysis
Milestone 1 drew z = K*x*y with the height along the depth axis and spun the sheet like a flipping card, so it read as a
wavy rectangle. Revised, following the analysis notes (treat their numbers as starting points, not measurements):
- Surface: z = A*(x*x - y*y), A = 0.006 (`K_MIL` 6, now meaning A*1000), H = 100. Peaks +60 at the middles of the left/right
  edges, dips -60 at the middles of the top/bottom edges, zero on the diagonals (the same saddle as K*x*y turned 45 degrees).
- Orientation: height is the screen-vertical axis; the saddle spins about the vertical axis like a turntable (yaw first),
  then the camera pitches down by `TILT_DEFAULT` = 85 units (about 30 degrees; test 57..85). Projection and 60% auto-fit unchanged.
- Period: the saddle repeats every 180 degrees of yaw, so the 7.75 s "visible turn" is taken as a half turn:
  `STEP_PAL` 338, `STEP_NTSC` 282 (15.5 s per 360). If a side-by-side shows 7.75 s is the full turn, use 676 / 564.
- Still open (tune by eye against the 0:58 / 0:46 frames): yaw offset so the crest sits top-centre-right, GRID_N 16/18/20, A 4..8.
Keys: J/K = A down/up, Up/Down = pitch, +/- = grid, [ ] = camera distance, G = green shade.

## Milestone 2 plan (2026-11-30): toward 25 fps on a stock A500
Budget per frame 40 ms (BENCH: 80 ticks per 40 frames). Milestone 1 (C): project 98, draw 513, frame 615 ticks (3.2 fps).
- **Projection in 68000 assembly** (`src/project.s`), output identical to the C reference (`mesh_project_c`: sx, sy, ok, outside).
  Same arithmetic, so the checksum stays `AE62C1DE`. Per frame only 16x16 multiplies; z*cos/sin(tilt) is precomputed at setup;
  the perspective divide `kbase/den` is a table lookup (built at setup with the same `divs`), with a generic `divs` loop when
  the table cannot be proven safe (camera very close).
- **Lines by the blitter** (`src/blitline.s`): line mode, USEA|USEC|USED, minterm `$FA` (D = A or C, so the result is the OR the
  C drawer produced), octant table, `BLTAPTL = 4*s - 2*l - 2` (the `-2` makes the blitter step on `error > 0` like the C
  Bresenham; the textbook `>= 0` differs only at exact ties). Goal: **pixel-identical** to `line_draw`.
- Edges with a vertex behind the camera or outside the drawing area go through the existing exact per-pixel clipped C line.
  A frame with no such vertex (the normal case: the auto-fit keeps the mesh inside) draws every edge from one assembly loop.
- Frame, WaitTOF and copy-to-window logic, time compensation and the live tuning keys are unchanged.
- The C paths stay available (`FAST_PATH 0` in `main.c`; `saddle BENCH` times both) as the reference.
- Tests: host (blitter-line model vs C Bresenham, exhaustive and random), vamos (asm projection vs C over many yaws and grids,
  asm line registers vs `line_params`), WinUAE (`saddle LINETEST`: real blitter vs `line_draw`; `saddle BENCH`: both checksums, ticks).
- Result (docs/DEVELOPMENT.md): frame 615 -> 144 ticks per 40 frames (13.9 fps raw, 12.5 live), pixel-identical, checksum
  `AE62C1DE` unchanged. 25 fps is NOT reached: one blitter line costs the 68000 about 510 cycles of setup (49 ms for 684
  lines), the projection 22 ms.
- Tilt default changed to 69 (about 24 degrees) on 2026-11-30 at Paul's request; Up key adds 8 (77), Down subtracts.
