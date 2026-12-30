#!/usr/bin/env bash
# fpvDESK Web: fpvDROID's browser receiver (WebUSB + WebAssembly, analog only) in B2FPV's look -> dist/web.
# Needs Emscripten 4.0.12 (emcc on PATH), cmake, ninja, xxd and the MIPS binutils (binutils-mipsel-linux-gnu):
# GitHub builds and publishes it (.github/workflows/web.yml). Serve dist/web over https (WebUSB needs it);
# (HDZero needs 40 MS/s from the adapter, twice what a browser can carry: WebUSB.)
# coi-serviceworker.js adds the headers its threads need, so plain static hosting (GitHub Pages) is enough.
set -euo pipefail
cd "$(dirname "$0")/.."
HERE=$(pwd)
FPVDROID_URL=https://github.com/Auburn/fpvDROID
LIVE=ea1b7795213090836c23eefeac8e692a15aa9bcf  # the page itself: tried on real adapters
TEST=d3e67429e0b7f0ab388ebc2e3ddd95cd7bee278c  # the page under test/ (the engine of the apps); empty: none

say() { printf '\n\033[1;31m==> %s\033[0m\n' "$*"; }

# build COMMIT FOLDER [test]: fpvDROID's page at that commit, in B2FPV's look, into FOLDER
build() {
say "Fetching fpvDROID's receiver code ($1)"
if [[ ! -d fpvDROID/.git ]]; then
  git clone --filter=blob:none "$FPVDROID_URL" fpvDROID
fi
git -C fpvDROID fetch -q origin || true
git -C fpvDROID submodule foreach --quiet --recursive 'git checkout -q -- . 2>/dev/null; git clean -fdq 2>/dev/null || true'
git -C fpvDROID checkout -q -- .
git -C fpvDROID checkout -q "$1"
git -C fpvDROID submodule update --init --filter=blob:none third_party/wifi-sdr third_party/libusb
git -C fpvDROID/third_party/wifi-sdr submodule update --init --filter=blob:none external/devourer

say "Building the receiver for the browser (fpvDROID's build-web.sh)"
# ENV exported, so that the page can arm the chip's in-place stall fix (scripts/brand_web.py, worker.js)
sed -i 's/-sEXPORTED_RUNTIME_METHODS=stringToNewUTF8,HEAPU8,HEAP32/-sEXPORTED_RUNTIME_METHODS=stringToNewUTF8,HEAPU8,HEAP32,ENV/' \
  fpvDROID/web/CMakeLists.txt
grep -q 'HEAP32,ENV' fpvDROID/web/CMakeLists.txt || { echo "fpvDROID's web/CMakeLists.txt changed: update this script"; exit 1; }
# where its libusb build leaves libusb-1.0.pc, for devourer's pkg-config: fpvDROID passes it in variables that
# Nix's pkg-config reads, a plain one (Ubuntu's, GitHub's) reads only these
export PKG_CONFIG_PATH="$HERE/fpvDROID/build/web/prefix/lib/pkgconfig"
export EM_PKG_CONFIG_PATH="$PKG_CONFIG_PATH"
rm -rf fpvDROID/build/web
FPVDROID_MIPS_PREFIX=mipsel-linux-gnu- fpvDROID/scripts/build-web.sh
git -C fpvDROID checkout -q -- web/CMakeLists.txt

say "B2FPV look"
rm -rf "$2" && mkdir -p "$(dirname "$2")"
cp -r fpvDROID/build/web/site "$2"
python3 scripts/brand_web.py "$2" "$HERE" ${3:-}
}
build "$LIVE" dist/web
if [[ -n $TEST ]]; then build "$TEST" dist/web/test test; fi
touch dist/web/.nojekyll
say "Done: $HERE/dist/web"
