# Saddle for the Amiga

A rotating sheet (a hyperbolic paraboloid, z = A*(x*x - y*y), and four other surfaces) as a green wireframe on black, after a classic
AT&T UNIX PC demo. It starts **opaque**: a 24x24 sheet draped over an X, nearer parts hide the parts behind them (hidden lines removed),
one bitplane. **O** switches to the see-through wireframe (every edge drawn). C and 68000 assembly for Kickstart 1.3+, 68000, no FPU:
the projection is assembly; see-through lines are drawn by the blitter (pixel-identical to the C Bresenham), the opaque picture by
a CPU pixel loop with a per-column horizon (identical to its C reference). Speed on a stock A500: see docs/DEVELOPMENT.md
(opaque 40x40 is about 1.7 frames a second, 24x24 about 3.4 raw, about 3 live). (c) 2026 Desert Palms Software, freeware.

## Run it (WinUAE on this PC)
Double-click **`J:\amiga\Saddle (KS1.3).cmd`** (A500) or **`J:\amiga\Saddle (KS3.1).cmd`**.

Keys: **Esc** / **Q** / mouse click / close gadget quit, **Space** pause, **+ / -** grid size, **Up / Down** tilt,
**[ / ]** camera distance, **J / K** saddle height A (A*1000), **G** bright/dark green, **S** next surface (saddle, crossed double saddle, peak and ripple, inverted rimmed bowl, draped over an X; starts on the last), **O** opaque / see-through. The title shows the mode, the settings and fps.

## Rebuild
`cd ~/amiga-sw/saddle && ./build.sh` (Docker `amigadev/crosstools:m68k-amigaos`, vasm + gcc), tests: `tests/run_host_test.sh`, `tests/run_asm_test.sh` (vamos).
Command line: `saddle REPORT` (constants), `saddle BENCH [n] [F]` (grid n, default 40: timing and frame checksums of the C and the fast path, see-through and opaque; the C ones equal the host test's; F also times the C reference), `saddle LINETEST` (real blitter lines against the C Bresenham).

See `docs/SPEC.md` (the spec, the tunables marked "verify", and notes from the reference frames) and `docs/DEVELOPMENT.md`.

## Build with vbcc or SAS/C
- **vbcc** (PC or Amiga): `make` (or `vmake`) uses `Makefile`: `vc +aos68k -cpu=68000 -c99 -O2`, vasm for the two `.s` files.
- **SAS/C 6.x** (on the Amiga): `smake` uses `smakefile`; the `.s` files are assembled with vasm (`vasmm68k_mot -Fhunk`).
- **bebbo GCC** (what the author uses, builds the ADFs too): `./build.sh`.
`src/sintab.c` (the sine table) is committed, so no Python is needed; `make sintab` regenerates it.
Status: the C is checked as C89 (no mixed declarations, GCC inline asm only under `__GNUC__`) and the Makefile was dry-run, but
vbcc and SAS/C themselves are not installed on the build machine, so neither makefile has been run against its real compiler yet.

## Credits

Saddle was written by Paul Seibert, (c) 2026 Desert Palms Software, and is freeware.
It is the sibling of [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver), another 3D wireframe and polygon demonstration.

### More from Desert Palms Software

- [Oasis](https://github.com/PaulSeibert/amiga-oasis) - two-pane file manager (Aminet `util/dir/oasisfm`)
- [SysMon](https://github.com/PaulSeibert/amiga-sysmon) - live system monitor (Aminet `util/moni/sysmon-dps`)
- [Dowser](https://github.com/PaulSeibert/amiga-dowser) - disk inspector and rescue tool (Aminet `disk/salv/dowser`)
- [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver) - self-scrambling cube screensaver (Aminet `util/blank/rubiksaver`)

Everything above is freeware for the classic Amiga, Kickstart 1.3 and up.
