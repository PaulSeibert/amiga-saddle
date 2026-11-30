# Saddle for the Amiga

A rotating hyperbolic paraboloid (z = A*(x*x - y*y)) as a green wireframe on black, after a classic AT&T UNIX PC demo.
C for Kickstart 1.3+, 68000, no FPU. (c) 2026 Desert Palms Software, freeware.

## Run it (WinUAE on this PC)
Double-click **`J:\amiga\Saddle (KS1.3).cmd`** (A500) or **`J:\amiga\Saddle (KS3.1).cmd`**.

Keys: **Esc** / **Q** / mouse click / close gadget quit, **Space** pause, **+ / -** grid size, **Up / Down** tilt,
**[ / ]** camera distance, **J / K** saddle height A (A*1000), **G** bright/dark green. The title shows the settings and fps.

## Rebuild
`cd ~/amiga-sw/saddle && ./build.sh` (Docker `amigadev/crosstools:m68k-amigaos`), tests: `tests/run_host_test.sh`.
Command line: `saddle REPORT` (constants), `saddle BENCH` (timing + frame checksum, equals the host test's).

See `docs/SPEC.md` (the spec, the tunables marked "verify", and notes from the reference frames) and `docs/DEVELOPMENT.md`.
