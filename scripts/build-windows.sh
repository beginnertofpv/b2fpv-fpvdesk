#!/usr/bin/env bash
# fpvDESK: build the Windows app (fpvDESK.exe, one file) on Linux, cross-compiling with MinGW-w64.
#   sudo apt install g++-mingw-w64-x86-64-posix cmake ninja-build pkg-config git zip
#   scripts/build-windows.sh            ->  dist/fpvDESK-windows-x64.zip
# GitHub builds it the same way (.github/workflows/build.yml). It fetches fpvDROID's receiver code at the version
# fpvDESK was made with, and GLFW (the window); libusb is built from fpvDROID's copy with Play RX's RAW_IO patch.
set -euo pipefail
cd "$(dirname "$0")/.."
HERE=$(pwd)
FPVDROID_URL=https://github.com/Auburn/fpvDROID
FPVDROID_COMMIT=${FPVDROID_COMMIT:-20dc7eb827c565ea8df8015b4960578e23506a4e}  # tested with this one
GLFW_TAG=3.4
TC="$HERE/cmake/mingw-w64.cmake"

say() { printf '\n\033[1;31m==> %s\033[0m\n' "$*"; }

say "Fetching fpvDROID's receiver code"
if [[ ! -d fpvDROID/.git ]]; then
  git clone --filter=blob:none "$FPVDROID_URL" fpvDROID
fi
git -C fpvDROID fetch -q origin || true
if [[ $FPVDROID_COMMIT == latest ]]; then FPVDROID_COMMIT=$(git -C fpvDROID rev-parse origin/main); fi
# (the build patches the submodules: put them back first, so a new version applies cleanly)
git -C fpvDROID submodule foreach --quiet --recursive 'git checkout -q -- . 2>/dev/null || true'
git -C fpvDROID checkout -q "$FPVDROID_COMMIT"
git -C fpvDROID submodule sync -q
git -C fpvDROID submodule update --init --filter=blob:none third_party/wifi-sdr third_party/libusb
git -C fpvDROID/third_party/wifi-sdr submodule update --init --filter=blob:none external/devourer

say "Fetching GLFW $GLFW_TAG (the window)"
if [[ ! -d deps/glfw/.git ]]; then
  mkdir -p deps
  git -c advice.detachedHead=false clone -q --depth 1 -b "$GLFW_TAG" https://github.com/glfw/glfw deps/glfw
fi

say "Building libusb for Windows"
cmake -S cmake/libusb -B build/win-libusb -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$TC" \
  -DLIBUSB_SRC="$HERE/fpvDROID/third_party/libusb" -DCMAKE_INSTALL_PREFIX="$HERE/deps/win-prefix" >/dev/null
cmake --build build/win-libusb
cmake --install build/win-libusb >/dev/null

say "Building fpvDESK.exe"
# pkg-config looks only in our prefix (not at the Linux machine's own libraries)
export PKG_CONFIG_LIBDIR="$HERE/deps/win-prefix/lib/pkgconfig"
export PKG_CONFIG_PATH=""
cmake -S . -B build/win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$TC" \
  -DFPVDESK_GLFW_SRC="$HERE/deps/glfw" >/dev/null
cmake --build build/win --target fpvdesk fpvdesk_live
x86_64-w64-mingw32-strip build/win/fpvDESK.exe build/win/fpvdesk_live.exe

say "Packing dist/fpvDESK-windows-x64.zip"
rm -rf dist/fpvDESK && mkdir -p dist/fpvDESK
cp build/win/fpvDESK.exe dist/fpvDESK/
cp build/win/fpvdesk_live.exe dist/fpvDESK/
cp win/README-Windows.txt dist/fpvDESK/README.txt
cp LICENSE dist/fpvDESK/LICENSE.txt
(cd dist && rm -f fpvDESK-windows-x64.zip && zip -qr fpvDESK-windows-x64.zip fpvDESK)
say "Done: $HERE/dist/fpvDESK-windows-x64.zip"
