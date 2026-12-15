#!/bin/bash
# Double-click to build fpvDESK.app. Builds in ~/fpvDESK (not in iCloud), puts the app in ~/Applications,
# and writes a log to build.log beside this file.
SRC="$(cd "$(dirname "$0")" && pwd)"
LOG="$SRC/build.log"
{
  echo "fpvDESK build $(date)"
  pkill -9 -x fpvDESK 2>/dev/null && sleep 1  # a running (or stuck) copy holds the adapter
  mkdir -p "$HOME/fpvDESK" "$HOME/Applications"
  rsync -a --exclude build --exclude fpvDROID --exclude fpvDESK.app --exclude build.log --exclude .tools --exclude deps --exclude dist "$SRC/" "$HOME/fpvDESK/"
  cd "$HOME/fpvDESK" && ./build-mac.sh --no-open && {
    rm -rf "$HOME/Applications/fpvDESK.app"
    cp -R "$HOME/fpvDESK/fpvDESK.app" "$HOME/Applications/"
    cp "$HOME/fpvDESK/fpvDESK-mac.zip" "$SRC/fpvDESK-mac.zip"
    echo "BUILD OK: $HOME/Applications/fpvDESK.app  (to share: $SRC/fpvDESK-mac.zip)"
    open "$HOME/Applications/fpvDESK.app"
  } || echo "BUILD FAILED"
} 2>&1 | tee "$LOG"
echo
echo "Finished. You can close this window."
