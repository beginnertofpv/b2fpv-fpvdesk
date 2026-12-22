#!/usr/bin/env bash
# fpvDESK: build the Mac app. Run from this folder:   ./build-mac.sh
#   --install   also copy fpvDESK.app into ~/Applications
#   --no-open   do not start it when done
# Needs nothing but Apple's command line tools: no Homebrew, no admin password. Everything it fetches goes into
# this folder: its build tools (cmake, ninja, pkg-config, in a Python environment in .tools), fpvDROID's receiver
# code at the version fpvDESK was made with, and GLFW (the window); libusb is built from fpvDROID's copy.
# Run it again any time: it only redoes what changed.
set -euo pipefail
cd "$(dirname "$0")"
HERE=$(pwd)
FPVDROID_URL=https://github.com/Auburn/fpvDROID
FPVDROID_COMMIT=${FPVDROID_COMMIT:-20dc7eb827c565ea8df8015b4960578e23506a4e}  # tested with this one
GLFW_TAG=3.4
ARCHS="arm64;x86_64"  # one app for Apple Silicon and Intel Macs
INSTALL=0
OPEN=1
for a in "$@"; do
  case $a in
    --install) INSTALL=1 ;;
    --no-open) OPEN=0 ;;
    *) echo "unknown option $a"; exit 2 ;;
  esac
done

say() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }

[[ $(uname) == Darwin ]] || { echo "This script is for macOS."; exit 1; }

say "Checking Apple's command line tools"
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install || true
  echo "A window asks to install the command line tools. When that is done, run ./build-mac.sh again."
  exit 1
fi

say "Build tools (cmake, ninja, pkg-config) into .tools"
if [[ ! -x .tools/bin/pkg-config || ! -x .tools/bin/cmake || ! -x .tools/bin/ninja ]]; then
  /usr/bin/python3 -m venv .tools
  .tools/bin/python3 -m pip install -q --upgrade pip
  .tools/bin/python3 -m pip install -q "cmake>=3.28,<4" ninja pkgconf
fi
export PATH="$HERE/.tools/bin:$PATH"
cmake --version | head -1

say "Fetching fpvDROID's receiver code"
if [[ ! -d fpvDROID/.git ]]; then
  git clone --filter=blob:none "$FPVDROID_URL" fpvDROID
fi
git -C fpvDROID fetch -q origin || true
if [[ $FPVDROID_COMMIT == latest ]]; then FPVDROID_COMMIT=$(git -C fpvDROID rev-parse origin/main); fi
# (the build applies fpvDROID's patches to its submodules: put them back first, so a new version applies cleanly)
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

say "Building libusb"
cmake -S cmake/libusb -B build/libusb-mac -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 -DCMAKE_OSX_ARCHITECTURES="$ARCHS" \
  -DLIBUSB_SRC="$HERE/fpvDROID/third_party/libusb" -DCMAKE_INSTALL_PREFIX="$HERE/deps/prefix" >/dev/null
cmake --build build/libusb-mac
cmake --install build/libusb-mac >/dev/null

say "Building fpvDESK (the first time takes a few minutes)"
export PKG_CONFIG_PATH="$HERE/deps/prefix/lib/pkgconfig"
cmake -S . -B build/app -G Ninja -DCMAKE_BUILD_TYPE=Release -DPKG_CONFIG_EXECUTABLE="$HERE/.tools/bin/pkg-config" \
  -DFPVDESK_GLFW_SRC="$HERE/deps/glfw" -DCMAKE_OSX_ARCHITECTURES="$ARCHS" >/dev/null
cmake --build build/app --target fpvdesk
rm -rf fpvDESK.app
cp -R build/app/fpvDESK.app fpvDESK.app
# sealed with an ad-hoc signature (no Apple developer account), and zipped the Mac way for sharing
codesign --force --deep --sign - fpvDESK.app
rm -f fpvDESK-mac.zip
ditto -c -k --sequesterRsrc --keepParent fpvDESK.app fpvDESK-mac.zip
lipo -archs fpvDESK.app/Contents/MacOS/fpvDESK

if [[ $INSTALL == 1 ]]; then
  say "Copying to ~/Applications"
  mkdir -p "$HOME/Applications"
  rm -rf "$HOME/Applications/fpvDESK.app"
  cp -R fpvDESK.app "$HOME/Applications/"
fi

say "Done: $HERE/fpvDESK.app (to share: $HERE/fpvDESK-mac.zip)"
if [[ $OPEN == 1 ]]; then open fpvDESK.app; fi
