#!/bin/bash
# Build Saddle (AmigaOS 1.3+, 68000) into build/:
#   build/saddle           the program          build/saddle.info   its Workbench icon
#   build/saddle.adf       bootable disk: boots straight into the demo
#   build/saddle-test.adf  bootable test disk: REPORT + LINETEST + BENCH to Work:, then the demo
#   build/saddle-bench.adf same without LINETEST: BENCH 24 and BENCH 40 (quick benchmark runs)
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
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/opaque.o src/opaque.s       # opaque mode
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -s -Isrc -DUSE_ASM_PROJECT \
    -o build/saddle src/main.c src/mesh.c src/opaque.c src/fast.c build/sintab.c build/project.o build/blitline.o build/opaque.o
  # AmigaDOS 1.3: redirection must come right after the command name
  printf "saddle\n" > build/startup-sequence
  printf "saddle >Work:saddle-report.txt REPORT\nsaddle >Work:saddle-linetest.txt LINETEST\nsaddle >Work:saddle-bench.txt BENCH\nsaddle\n" > build/startup-test
  # quick benchmark disk: no LINETEST; BENCH at 24 and 40 (checksums of the C and fast paths, see-through and opaque, ticks), then the demo
  printf "saddle >Work:saddle-report.txt REPORT\nsaddle >Work:saddle-bench24.txt BENCH 24\nsaddle >Work:saddle-bench40.txt BENCH 40\nsaddle\n" > build/startup-bench
  rm -f build/saddle.adf build/saddle-test.adf build/saddle-bench.adf
  for v in saddle saddle-test saddle-bench; do
    seq=build/startup-sequence; [ $v = saddle-test ] && seq=build/startup-test; [ $v = saddle-bench ] && seq=build/startup-bench
    out=$(xdftool build/$v.adf format Saddle ofs + boot install + write build/saddle saddle \
      + write build/saddle.info saddle.info + makedir s + write $seq s/startup-sequence 2>&1) \
      || { echo "$out"; exit 1; }
  done'
SHARE=${SADDLE_SHARE:-/mnt/j/amiga/share}
[ -d "$SHARE" ] && cp build/saddle build/saddle.info build/saddle.adf build/saddle-test.adf build/saddle-bench.adf "$SHARE/"
ls -l build/saddle build/saddle.info build/saddle.adf build/saddle-test.adf build/saddle-bench.adf
