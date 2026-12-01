#!/bin/bash
# Host test (TDD): mesh maths, steps, projection, Bresenham + exact clipping, and the frame checksum
# that `saddle BENCH` on the Amiga must reproduce.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/mksin.py build/sintab.c
gcc -O2 -Wall -Wextra -o build/test_mesh tests/test_mesh.c src/mesh.c src/opaque.c build/sintab.c
build/test_mesh
