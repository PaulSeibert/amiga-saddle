#!/bin/bash
# Build the release archive dist/Saddle.lha (runs ./build.sh first):
#   Saddle.info              drawer icon
#   Saddle/Saddle            the program        Saddle/Saddle.info         its icon
#   Saddle/Saddle.readme     Aminet readme      Saddle/Saddle.readme.info  opens it with More
# Also puts Saddle.readme (Aminet wants it next to the archive) and saddle.adf in dist/.
set -euo pipefail
cd "$(dirname "$0")"
./build.sh >/dev/null
rm -rf dist
mkdir -p dist/Saddle
cp build/saddle dist/Saddle/Saddle
cp build/saddle.info dist/Saddle/Saddle.info
cp Saddle.readme dist/Saddle/Saddle.readme
python3 tools/mkicon.py --drawer art/drawer.txt dist/Saddle.info
python3 tools/mkicon.py --project SYS:Utilities/More art/readme-icon.txt dist/Saddle/Saddle.readme.info
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -w /dist \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  lha -aq Saddle.lha Saddle.info Saddle/Saddle Saddle/Saddle.info Saddle/Saddle.readme Saddle/Saddle.readme.info
  lha -l Saddle.lha'
rm -rf dist/Saddle dist/Saddle.info
cp Saddle.readme dist/
cp build/saddle.adf dist/saddle.adf
echo "Short: length $(awk '/^Short:/{sub(/^Short: */,""); print length}' Saddle.readme) (max 40)"
SHARE=${SADDLE_SHARE:-/mnt/j/amiga/share}
[ -d "$SHARE" ] && cp dist/Saddle.lha "$SHARE/"
ls -l dist
