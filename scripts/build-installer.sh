#!/usr/bin/env bash
# fpvDESK for Windows: the installer (installer/fpvdesk.nsi), from the zip scripts/build-windows.sh makes.
#   scripts/build-installer.sh [WDI_DIR]
# WDI_DIR: a folder with wdi-simple.exe (libwdi, built by scripts/build-libwdi.sh on Windows) and libwdi's COPYING:
# with it the installer sets up the adapter's WinUSB driver itself; without it, the installer says to use Zadig.
# Output: dist/fpvDESK-windows-setup.exe
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
cd "$HERE"
WDI_DIR=${1:-}
VERSION=$(sed -n 's/^set(FPVDESK_VERSION \(.*\))/\1/p' CMakeLists.txt)
[ -f dist/fpvDESK/fpvDESK.exe ] || { echo "build first: scripts/build-windows.sh" >&2; exit 1; }
command -v makensis >/dev/null || { echo "makensis not found (apt install nsis)" >&2; exit 1; }

S=build/installer-stage
rm -rf "$S" && mkdir -p "$S/licenses"
cp dist/fpvDESK/fpvDESK.exe "$S/"
cp dist/fpvDESK/README.txt "$S/README.txt"
cp LICENSE "$S/LICENSE.txt"
cp win/fpvdesk.ico "$S/"
cp LICENSE "$S/licenses/GPL-2.0.txt"
cat > "$S/licenses/NOTICE.txt" <<'N'
fpvDESK by B2FPV (Beginner to FPV) - GPL-2.0. Source: https://github.com/beginnertofpv/b2fpv-fpvdesk

Built with:
- fpvDROID by Auburn (github.com/Auburn/fpvDROID): the receiver - GPL-2.0
- wifi-sdr and devourer (raw samples from the adapter; Realtek's RTL8822B firmware inside) - GPL-2.0
- Play RX (github.com/scerstt/PlayRX): Windows USB fixes, picture clean-ups, recording and installer ideas - GPL-2.0
- libusb - LGPL-2.1
- GLFW - zlib; Dear ImGui - MIT; nlohmann/json - MIT; stb_image_write - public domain / MIT
- Bebas Neue, Barlow Condensed - SIL Open Font License 1.1
- libwdi (driver\wdi-simple.exe, the library behind Zadig, github.com/pbatard/libwdi) - LGPL-3.0 (LGPL-3.0-libwdi.txt);
  it carries Microsoft's WinUSB co-installers from the Windows Driver Kit 8 redistributable components
N
DEFS=()
if [ -n "$WDI_DIR" ] && [ -f "$WDI_DIR/wdi-simple.exe" ]; then
  mkdir -p "$S/driver"
  cp "$WDI_DIR/wdi-simple.exe" installer/setup-adapters.cmd "$S/driver/"
  [ -f "$WDI_DIR/COPYING" ] && cp "$WDI_DIR/COPYING" "$S/licenses/LGPL-3.0-libwdi.txt"
  DEFS+=(-DDRIVER)
  echo "installer: with the WinUSB driver setup"
else
  echo "installer: without the driver setup (no wdi-simple.exe): it will point to Zadig"
fi
makensis -V2 -DVERSION="$VERSION" -DSTAGE="$HERE/$S" -DOUTFILE="$HERE/dist/fpvDESK-windows-setup.exe" "${DEFS[@]}" \
  installer/fpvdesk.nsi
echo "Done: $HERE/dist/fpvDESK-windows-setup.exe"
