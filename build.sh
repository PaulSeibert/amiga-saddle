#!/bin/bash
# Build Saddle (AmigaOS 1.3+, 68000) into build/:
#   build/saddle           the program          build/saddle.info   its Workbench icon
#   build/saddle.adf       bootable disk: boots straight into the demo
#   build/saddle-test.adf  bootable test disk: REPORT + BENCH to Work:, then the demo
# Needs Docker (amigadev/crosstools:m68k-amigaos: bebbo GCC + xdftool) and Python 3.
# Results are copied to $SADDLE_SHARE (default /mnt/j/amiga/share = the emulator's Work: folder).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
python3 tools/mkicon.py art/icon.txt build/saddle.info 8192
python3 tools/mksin.py build/sintab.c
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/project.o src/project.s     # projection
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitline.o src/blitline.s   # blitter lines
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -s -Isrc -DUSE_ASM_PROJECT \
    -o build/saddle src/main.c src/mesh.c src/fast.c build/sintab.c build/project.o build/blitline.o
  # AmigaDOS 1.3: redirection must come right after the command name
  printf "saddle\n" > build/startup-sequence
  printf "saddle >Work:saddle-report.txt REPORT\nsaddle >Work:saddle-linetest.txt LINETEST\nsaddle >Work:saddle-bench.txt BENCH\nsaddle\n" > build/startup-test
  rm -f build/saddle.adf build/saddle-test.adf
  for v in saddle saddle-test; do
    seq=build/startup-sequence; [ $v = saddle-test ] && seq=build/startup-test
    out=$(xdftool build/$v.adf format Saddle ofs + boot install + write build/saddle saddle \
      + write build/saddle.info saddle.info + makedir s + write $seq s/startup-sequence 2>&1) \
      || { echo "$out"; exit 1; }
  done'
SHARE=${SADDLE_SHARE:-/mnt/j/amiga/share}
[ -d "$SHARE" ] && cp build/saddle build/saddle.info build/saddle.adf build/saddle-test.adf "$SHARE/"
ls -l build/saddle build/saddle.info build/saddle.adf build/saddle-test.adf
