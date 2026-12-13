#!/bin/bash
# fpvDESK adapter tests. Output: ~/fpvDESK/diag.log
cd "$HOME/fpvDESK"
pkill -9 -x fpvDESK 2>/dev/null
OUT="$HOME/fpvDESK/diag.log"
run() { echo; echo "===== $* ====="; perl -e 'alarm 25; exec @ARGV' "$@" 2>&1 | grep -v '^{' | grep -v 'devourer \[I\]' | tail -25; echo "exit status: ${PIPESTATUS[0]}"; }
{
  date
  echo "--- USB tree ---"
  (system_profiler SPUSBHostDataType 2>/dev/null; system_profiler SPUSBDataType 2>/dev/null) | grep -E '^\s{4,}[A-Za-z0-9].*:$|Speed|Vendor ID|Product ID|Location' | head -60
  L=build/app/fpvdesk_live
  run $L --test 2 8
  run $L --test 1 8
} > "$OUT" 2>&1
echo "Done. You can close this window."
