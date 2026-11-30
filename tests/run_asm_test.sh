#!/bin/bash
# Assembly test (TDD): src/project.s and src/blitline.s against the C reference, on the 68000, headless under vamos
# (amitools, in the toolchain image; vamos has no blitter: the blitter's registers go to a RAM block).
#   tests/run_asm_test.sh              the real assembly
#   STUB=1 tests/run_asm_test.sh       project.s replaced by an empty stub: must FAIL (red test)
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/mksin.py build/sintab.c
PROJ=src/project.s; [ "${STUB:-}" = 1 ] && PROJ=tests/stub_project.s
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/project_t.o $PROJ
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitline_t.o src/blitline.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -DUSE_ASM_PROJECT -Isrc \
    -o build/asm_test tests/asm_test.c src/mesh.c src/fast.c build/sintab.c build/project_t.o build/blitline_t.o
  vamos -C 68000 -m 8192 -H disable -s 64 build/asm_test ${1:-}"
