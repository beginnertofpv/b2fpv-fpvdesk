#!/usr/bin/env bash
# The app over made-up signals (.github/workflows/app-test.yml):
#   tests/run-app.sh SIM GEN OUT SETTINGS_FOLDER RECORDINGS_FOLDER
# SPDX-License-Identifier: GPL-2.0-only
set -u
SIM=$1 GEN=$2 OUT=$3 CONF=$4 REC=$5
mkdir -p "$OUT" "$CONF" sig
"$GEN" sig/ntsc --mhz 5917 --centre 5917 --label R8
"$GEN" sig/pal --pal --mhz 5806 --centre 5805 --label R5 --cnr 9 --dev 4
"$GEN" sig/hd720 --hdz --mhz 5769
"$GEN" sig/hd1080 --hdz --mhz 5769 --hdz-mode 1080p30

# name, signal, HDZero (true, false), channel, what to do
run() {
  echo "== $1"
  rm -f "$CONF/fpvdesk.log"
  printf '{"hdzero": %s, "channel_mhz": %s, "band": "R"}' "$3" "$4" > "$CONF/settings.json"
  KP_SIM_FILE="sig/$2.cs16" FPVDESK_SCRIPT="$5" "$SIM" > "$OUT/$1.txt" 2>&1 &
  local pid=$!
  for _ in $(seq 90); do sleep 1; kill -0 $pid 2>/dev/null || break; done
  kill -0 $pid 2>/dev/null && { echo "still running after 90 s: stopped"; kill -9 $pid; }
  wait $pid; echo "exit $?"
  cp "$CONF/fpvdesk.log" "$OUT/$1.log"
  grep "status: " "$OUT/$1.log" | tail -1
  for f in "$REC"/*; do [ -f "$f" ] && mv "$f" "$OUT/$1${f##*fpvDESK}"; done
}
run analog-ntsc ntsc false 5917 "18:rec;32:rec;34:snap;36:shot=$OUT/analog-ntsc.ppm;38:quit"
run analog-pal pal false 5806 "20:shot=$OUT/analog-pal.ppm;22:quit"
run hdzero-720 hd720 true 5769 "18:rec;32:rec;34:snap;36:shot=$OUT/hdzero-720.ppm;38:quit"
run hdzero-1080 hd1080 true 5769 "18:rec;28:rec;30:shot=$OUT/hdzero-1080.ppm;32:quit"
run scan-to-hdzero hd720 false 5880 "5:scan;40:shot=$OUT/scan.ppm;41:tab=spectrum;50:shot=$OUT/spectrum.ppm;51:tab=channel;58:shot=$OUT/back.ppm;60:quit"
exit 0
