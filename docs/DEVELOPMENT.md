# Saddle: development notes

## Layout
`src/mesh.c|h` mesh, rotation, projection, Bresenham (pure C, host-testable); `src/main.c` Intuition screen/window, loop, keys,
REPORT/BENCH. `build.sh` builds `saddle`, `saddle.adf` (just runs) and `saddle-test.adf` (REPORT+BENCH then the demo).
Presets `J:\amiga\presets\saddle-{,test-}ks13|ks31.uae`; launchers `J:\amiga\Saddle (KS1.3|KS3.1).cmd`.

## Milestone 1 (C only), WinUAE A500 KS1.3, 320x232, 18x18 grid
BENCH ticks (1/50 s) for 40 frames: project 101 (2.5 ticks = 50 ms/frame), draw 460 (11.5 ticks = 230 ms), whole frame 556
(about 3.6 fps). First version of the line drawer did a 32-bit multiply per pixel: draw was 951. Checksum
`320x232 40 frames: 0F57796F` is identical on the host and the Amiga. Spec target is 25 fps PAL.

## What would it take to reach 25 fps
Per frame budget 40 ms. Needed: projection about 3x faster (68000 assembly: 16x16 muls, one divs.w per vertex; ~15 ms) and the
684 lines drawn by the blitter in line mode (CPU setup ~250 cycles per line, blitter works in parallel; ~20 ms), i.e. 68000 asm
plus blitter, like Rubik's filler. Blitter lines can differ from Bresenham by a pixel at ties; a CPU asm Bresenham stays
pixel-identical but costs ~45 ms per frame, so it only gets to ~10 fps.

## Tuning against the reference frames (see SPEC.md)
The reference frames look more curved (try K 8..12) and steeper than 20 degrees (tilt 90..150); mesh density looks like 28-34.
All live: `J/K`, `Up/Down`, `+/-`.
