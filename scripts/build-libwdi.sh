#!/usr/bin/env bash
# wdi-simple.exe from libwdi (github.com/pbatard/libwdi, LGPL-3.0, the library behind Zadig): the Windows installer
# uses it to give the RTL8812BU adapters the WinUSB driver, so nobody needs Zadig. After Play RX's
# scripts/build-libwdi.sh (github.com/scerstt/PlayRX, GPL-2.0). Run in an MSYS2 UCRT64 shell (the GitHub workflow
# does). Needs:
#   build/libwdi-src   git clone https://github.com/pbatard/libwdi.git
#   build/wdk8         Microsoft's "WDK 8 Redistributable Components" (wdfcoinstaller.msi), extracted with
#                      msiexec /a wdfcoinstaller.msi /qn TARGETDIR=<build\wdk8>  (libwdi embeds its co-installers)
# Output: build/wdi/wdi-simple.exe and build/wdi/COPYING (64-bit; Windows 10 / 11).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/build/libwdi-src"
WDK="$ROOT/build/wdk8/Windows Kits/8.0"
[ -d "$SRC" ] || { echo "missing $SRC (git clone https://github.com/pbatard/libwdi.git)" >&2; exit 1; }
[ -f "$WDK/redist/wdf/x64/winusbcoinstaller2.dll" ] || { echo "missing the WDK 8 redist in build/wdk8" >&2; exit 1; }

# autotools cannot handle spaces in paths: build in a temporary copy, with the redist beside it
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
cp -r "$SRC" "$W/libwdi"
mkdir -p "$W/wdk"
cp -r "$WDK/redist" "$W/wdk/"
cd "$W/libwdi"
# WinUSB only, 64-bit only; the embedder is a native Windows tool: it gets a Windows path
{ ./bootstrap.sh && ./configure --disable-32bit --enable-examples-build --disable-debug \
    --with-wdkdir="$(cygpath -m "$W/wdk")" --with-wdfver=1011; } > "$W/configure.log" 2>&1 ||
  { tail -30 "$W/configure.log"; exit 1; }
make -j"$(nproc)" > "$W/make.log" 2>&1 || { tail -40 "$W/make.log"; exit 1; }
mkdir -p "$ROOT/build/wdi"
exe=$(find . -name 'wdi-simple.exe' -not -path '*/.libs/lt-*' | head -1)
[ -n "$exe" ] || { echo "wdi-simple.exe not built"; tail -20 "$W/make.log"; exit 1; }
cp "$exe" "$ROOT/build/wdi/wdi-simple.exe"
cp COPYING "$ROOT/build/wdi/COPYING"
echo "built $ROOT/build/wdi/wdi-simple.exe"
