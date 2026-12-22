// fpvDESK: what the app remembers between runs (fpvDROID's Settings.kt, the same defaults).
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>

namespace fpvdesk {

enum class Fit { Fit = 0, Stretch = 1, Crop = 2 };
enum class SpecMarks { Analog = 0, Dji = 1, Hdz = 2 };

struct Settings {
  // channel
  bool hdzero = false;     // the channel is watched as HDZero (else analog)
  char band = 'R';         // analog band letter; HDZero: 'L' = Lowband, any other = Raceband
  int channel_mhz = 0;     // 0: none picked yet
  // view
  bool wide = false;       // an analog camera's shape: 4:3 / 16:9
  Fit fit = Fit::Fit;
  float scale = 1.f;       // 0.5 .. 1.5
  bool stats = true;       // the status pill over the picture
  // picture
  bool comb = true;
  bool smooth_lines = true;
  bool low_latency = true;  // pictures drawn in strips as they are decoded
  bool osd = true;          // HDZero's OSD
  bool sharp_osd = true;    // colour faded out at sharp steps (picture_filters.h)
  bool hd = false;          // still parts blended with the last picture (picture_filters.h)
  // radio
  bool rate40 = true;       // analog watch at 40 MS/s (else 20)
  int diversity = 1;        // 0 off, 1 combine, 2 best (the radio's codes)
  bool offset_tune = true;
  bool blind_spot_repair = true;
  bool gain_auto = true;
  float gain_db = 30.f;     // 0 .. 45
  // OBS feed (feed_server.h)
  bool obs = false;
  bool obs_lan = false;     // other computers too, not just this one
  int obs_port = 8095;      // window N: 8095 + N - 1 unless set
  // spectrum
  SpecMarks marks = SpecMarks::Analog;
  int dji_model = 0;

  void load();
  void save() const;
  static std::string dir();
  static std::string file_name();  // settings.json, or settings-N.json for window N (instance.h)  // ~/Library/Application Support/fpvDESK (macOS), ~/.config/fpvdesk elsewhere
};

}  // namespace fpvdesk
