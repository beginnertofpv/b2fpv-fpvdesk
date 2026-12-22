// fpvDESK: clean-ups of the decoded picture, on its RGBA rows as they arrive (Picture::take), after the radio.
// Both after Play RX's "HD" and "Sharp OSD" (github.com/scerstt/PlayRX, GPL-2.0, its kepyur-0007-hd-picture patch),
// done here on the finished rows rather than inside the decoder.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <vector>

namespace fpvdesk {

// Sharp OSD: where the brightness within +-4 pixels (and the row above) spans more than half of black-to-white, the
// colour fades out (fully past 0.8 of it): fringes at OSD letters and other sharp steps are brightness the decoder
// took for colour. row: w RGBA pixels, changed in place; above: the row above it (RGBA), or null.
void sharp_osd_row(uint8_t *row, const uint8_t *above, int w);

// HD: each new row blended with the same row as last shown, where the two barely differ (noise), brightness and
// colour each on its own; where they differ a lot (motion) the new row is shown as it came, so nothing trails.
// The noise is measured from the picture itself (the typical row-to-row difference of the last frame).
class Denoise {
public:
  // fresh: the row just decoded (RGBA, w pixels), changed in place; prev: the same row as last shown.
  void row(uint8_t *fresh, const uint8_t *prev, int w);
  // A whole picture done: the noise estimate moves to what this one measured.
  void frame_done();
  void reset();

private:
  uint32_t _hist_y[64] = {}, _hist_c[64] = {};
  uint64_t _n = 0;
  float _noise_y = 3.f, _noise_c = 8.f;
};

// Brightness, contrast, saturation, black and white (after FPV_Snowcatcher's picture controls,
// github.com/Astro-Pete/fpv-snowcatcher, GPL-2.0): what is shown, recorded and sent to OBS all match.
struct Adjust {
  float brightness = 0;  // -0.5 .. 0.5
  float contrast = 1;    // 0.5 .. 2, about mid grey
  float saturation = 1;  // 0 .. 2
  bool mono = false;
  bool operator==(const Adjust &) const = default;
  bool none() const { return *this == Adjust{}; }
};
class Adjuster {
public:
  void set(const Adjust &a);
  void row(uint8_t *rgba, int w) const;

private:
  uint8_t _lut[256];
  int _sat = 256;  // 256: as decoded
};

}  // namespace fpvdesk
