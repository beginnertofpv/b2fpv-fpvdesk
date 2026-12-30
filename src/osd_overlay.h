// fpvDESK: HDZero's OSD. The flight controller's characters come over the VTX's data link, and fpvDROID's decoder
// draws them on a layer of their own beside the picture (dsp/picture_layer.h), not in it. This keeps the app's copy:
// the window shows it over the picture as a second texture, and burn() puts it into a picture for the recorder, the
// OBS feed and screenshots.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "picture_layer.h"

namespace fpvdesk {

class OsdOverlay {
public:
  // The layer that came with a picture (null: none, as with analog)
  void take(const std::shared_ptr<const kp::PictureLayer> &layer) {
    if (layer != _layer) {
      _layer = layer;
      _seen = 0;
      _w = layer ? layer->width : 0;
      _h = layer ? layer->height : 0;
      _px.assign(size_t(_w) * _h * 4, 0);
      _version++;
    }
    if (!_layer) return;
    _layer->changes(_seen, [&](int lo, int hi, const uint8_t *p) {
      std::memcpy(_px.data() + size_t(lo) * _w * 4, p, size_t(hi - lo) * _w * 4);
      _version++;
    });
  }
  void clear() { take(nullptr); }
  bool empty() const { return _w == 0; }
  int width() const { return _w; }
  int height() const { return _h; }
  const std::vector<uint8_t> &pixels() const { return _px; }
  uint64_t version() const { return _version; }  // another number whenever the pixels are others

  // Into a picture (RGBA, w x h), stretched over the whole of it as on screen
  void burn(uint8_t *rgba, int w, int h) {
    if (empty() || w < 1 || h < 1) return;
    if (_fit_version != _version || _fit_w != w || _fit_h != h) fit(w, h);
    for (const Dot &d : _dots) {
      uint8_t *p = rgba + d.at;
      for (int c = 0; c < 3; c++) p[c] = uint8_t(d.c[c] + p[c] * (255 - d.a) / 255);
    }
  }

private:
  struct Dot {
    uint32_t at;
    uint8_t c[3], a;  // the colour times how much of the pixel it covers, and that
  };
  // Each pixel of a w x h picture is the mean of the layer's pixels it covers
  void fit(int w, int h) {
    _dots.clear();
    _fit_version = _version, _fit_w = w, _fit_h = h;
    for (int y = 0; y < h; y++) {
      const int y0 = int(int64_t(y) * _h / h), y1 = std::max(y0 + 1, int((int64_t(y + 1) * _h + h - 1) / h));
      for (int x = 0; x < w; x++) {
        const int x0 = int(int64_t(x) * _w / w), x1 = std::max(x0 + 1, int((int64_t(x + 1) * _w + w - 1) / w));
        int sum[4] = {}, n = 0;
        for (int v = y0; v < std::min(y1, _h); v++)
          for (int u = x0; u < std::min(x1, _w); u++, n++) {
            const uint8_t *s = _px.data() + (size_t(v) * _w + u) * 4;
            if (s[3]) sum[0] += s[0], sum[1] += s[1], sum[2] += s[2], sum[3] += 255;
          }
        if (n && sum[3])
          _dots.push_back({uint32_t((size_t(y) * w + x) * 4),
                           {uint8_t(sum[0] / n), uint8_t(sum[1] / n), uint8_t(sum[2] / n)}, uint8_t(sum[3] / n)});
      }
    }
  }
  std::shared_ptr<const kp::PictureLayer> _layer;
  uint64_t _seen = 0, _version = 0;
  int _w = 0, _h = 0;
  std::vector<uint8_t> _px;
  std::vector<Dot> _dots;  // the layer at the size it was last burned in
  uint64_t _fit_version = ~0ull;
  int _fit_w = 0, _fit_h = 0;
};

}  // namespace fpvdesk
