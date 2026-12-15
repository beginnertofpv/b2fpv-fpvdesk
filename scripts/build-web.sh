#!/usr/bin/env bash
# fpvDESK Web: fpvDROID's browser receiver (WebUSB + WebAssembly, analog only) in B2FPV's look -> dist/web.
# Needs Emscripten 4.0.12 (emcc on PATH), cmake, ninja, xxd and the MIPS binutils (binutils-mipsel-linux-gnu):
# GitHub builds and publishes it (.github/workflows/web.yml). Serve dist/web over https (WebUSB needs it);
# coi-serviceworker.js adds the headers its threads need, so plain static hosting (GitHub Pages) is enough.
set -euo pipefail
cd "$(dirname "$0")/.."
HERE=$(pwd)
FPVDROID_URL=https://github.com/Auburn/fpvDROID
FPVDROID_COMMIT=${FPVDROID_COMMIT:-ea1b7795213090836c23eefeac8e692a15aa9bcf}  # as the apps

say() { printf '\n\033[1;31m==> %s\033[0m\n' "$*"; }

say "Fetching fpvDROID's receiver code"
if [[ ! -d fpvDROID/.git ]]; then
  git clone --filter=blob:none "$FPVDROID_URL" fpvDROID
fi
git -C fpvDROID fetch -q origin || true
git -C fpvDROID submodule foreach --quiet --recursive 'git checkout -q -- . 2>/dev/null || true'
git -C fpvDROID checkout -q -- .
git -C fpvDROID checkout -q "$FPVDROID_COMMIT"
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
FPVDROID_MIPS_PREFIX=mipsel-linux-gnu- fpvDROID/scripts/build-web.sh
git -C fpvDROID checkout -q -- web/CMakeLists.txt

say "B2FPV look"
rm -rf dist/web && mkdir -p dist
cp -r fpvDROID/build/web/site dist/web
python3 scripts/brand_web.py dist/web "$HERE"
touch dist/web/.nojekyll
say "Done: $HERE/dist/web"
