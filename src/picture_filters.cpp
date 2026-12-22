// fpvDESK: see picture_filters.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "picture_filters.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace fpvdesk {
namespace {


}  // namespace

void sharp_osd_row(uint8_t *row, const uint8_t *above, int w) {
  constexpr int R = 4, K = 2 * R + 1;
  // brightness 0..255 (integer), then its min and max over +-R (van Herk / Gil-Werman: a few passes, any R)
  static thread_local std::vector<int16_t> y, lo, hi, f, g;
  y.resize(w);
  for (int x = 0; x < w; x++) {
    const uint8_t *p = row + 4 * x;
    y[x] = static_cast<int16_t>((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
  }
  const auto window = [&](std::vector<int16_t> &out, int r, bool max) {
    const int k = 2 * r + 1, n = w + 2 * r;
    f.resize(n);
    g.resize(n);
    const int16_t pad = max ? -1 : 256;
    const auto at = [&](int i) { return i < r || i >= w + r ? pad : y[i - r]; };
    const auto pick = [max](int16_t a, int16_t b) { return max ? std::max(a, b) : std::min(a, b); };
    for (int i = 0; i < n; i++) f[i] = (i % k == 0) ? at(i) : pick(f[i - 1], at(i));
    for (int i = n - 1; i >= 0; i--) g[i] = (i % k == k - 1 || i == n - 1) ? at(i) : pick(g[i + 1], at(i));
    out.resize(w);
    for (int x = 0; x < w; x++) out[x] = pick(g[x], f[x + k - 1]);
  };
  window(lo, R, false);
  window(hi, R, true);
  (void)K;
  if (above) {  // the steps at the tops and bottoms of letters: the row above, +-1
    for (int x = 0; x < w; x++) {
      for (int j = std::max(0, x - 1); j <= std::min(w - 1, x + 1); j++) {
        const uint8_t *p = above + 4 * j;
        const int16_t v = static_cast<int16_t>((77 * p[0] + 150 * p[1] + 29 * p[2]) >> 8);
        lo[x] = std::min(lo[x], v);
        hi[x] = std::max(hi[x], v);
      }
    }
  }
  // fade: 0 at a span of half black-to-white, 1 past 0.8 of it
  for (int x = 0; x < w; x++) {
    const int span = hi[x] - lo[x];
    if (span <= 128) continue;
    const float fade = std::min(1.f, (span - 127.5f) / 76.5f), keep = 1.f - fade;
    uint8_t *p = row + 4 * x;
    const float l = y[x];
    for (int c = 0; c < 3; c++) p[c] = static_cast<uint8_t>(std::clamp(l + (p[c] - l) * keep + 0.5f, 0.f, 255.f));
  }
}

void Denoise::row(uint8_t *fresh, const uint8_t *prev, int w) {
  // under 1.5 noise the new value counts a quarter (noise averages over ~7 pictures); past 3.5 it is shown as it came
  const float ty1 = 1.5f * _noise_y, ty2 = 3.5f * _noise_y, iy = 1.f / (ty2 - ty1);
  const float tc1 = 1.5f * _noise_c, tc2 = 3.5f * _noise_c, ic = 1.f / (tc2 - tc1);
  constexpr float kMin = 0.25f;
  for (int x = 0; x < w; x++) {
    uint8_t *n = fresh + 4 * x;
    const uint8_t *o = prev + 4 * x;
    const float yn = 0.299f * n[0] + 0.587f * n[1] + 0.114f * n[2];
    const float yo = 0.299f * o[0] + 0.587f * o[1] + 0.114f * o[2];
    // colour as the difference of each channel from the brightness
    float cn[3], co[3], dc = 0;
    for (int c = 0; c < 3; c++) {
      cn[c] = n[c] - yn;
      co[c] = o[c] - yo;
      dc = std::max(dc, std::fabs(cn[c] - co[c]));
    }
    const float dy = std::fabs(yn - yo);
    _hist_y[std::min(63, static_cast<int>(dy))]++;
    _hist_c[std::min(63, static_cast<int>(dc))]++;
    _n++;
    const float ky = dy <= ty1 ? kMin : dy >= ty2 ? 1.f : kMin + (1.f - kMin) * (dy - ty1) * iy;
    // where the brightness moved, the colour follows it at once
    float kc = dc <= tc1 ? kMin : dc >= tc2 ? 1.f : kMin + (1.f - kMin) * (dc - tc1) * ic;
    kc = std::max(kc, ky);
    if (ky >= 1.f && kc >= 1.f) continue;
    const float y = yo + (yn - yo) * ky;
    for (int c = 0; c < 3; c++) {
      const float v = y + co[c] + (cn[c] - co[c]) * kc;
      n[c] = static_cast<uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f));
    }
  }
}

void Denoise::frame_done() {
  if (_n < 1000) return;
  // the median difference of a still picture is its noise (motion sits far out in the tail)
  const auto median = [&](const uint32_t *h) {
    uint64_t acc = 0;
    for (int i = 0; i < 64; i++) {
      acc += h[i];
      if (acc * 2 >= _n) return static_cast<float>(i) + 0.5f;
    }
    return 63.f;
  };
  const float my = median(_hist_y), mc = median(_hist_c);
  // the median of |a - b| for two noisy samples is ~0.95 of one's noise; move a quarter of the way each picture
  _noise_y = std::clamp(_noise_y + 0.25f * (std::max(1.f, my) - _noise_y), 1.f, 20.f);
  _noise_c = std::clamp(_noise_c + 0.25f * (std::max(2.f, mc) - _noise_c), 2.f, 40.f);
  std::fill(std::begin(_hist_y), std::end(_hist_y), 0u);
  std::fill(std::begin(_hist_c), std::end(_hist_c), 0u);
  _n = 0;
}

void Adjuster::set(const Adjust &a) {
  for (int i = 0; i < 256; i++)
    _lut[i] = static_cast<uint8_t>(std::clamp((i - 128.f) * a.contrast + 128.f + a.brightness * 255.f + 0.5f, 0.f, 255.f));
  _sat = a.mono ? 0 : static_cast<int>(std::clamp(a.saturation, 0.f, 4.f) * 256 + 0.5f);
}

void Adjuster::row(uint8_t *p, int w) const {
  for (int x = 0; x < w; x++, p += 4) {
    int c[3] = {p[0], p[1], p[2]};
    if (_sat != 256) {
      const int y = (77 * c[0] + 150 * c[1] + 29 * c[2]) >> 8;
      for (int &v : c) v = std::clamp(y + (((v - y) * _sat) >> 8), 0, 255);
    }
    for (int k = 0; k < 3; k++) p[k] = _lut[c[k]];
  }
}

void Denoise::reset() {
  std::fill(std::begin(_hist_y), std::end(_hist_y), 0u);
  std::fill(std::begin(_hist_c), std::end(_hist_c), 0u);
  _n = 0;
  _noise_y = 3.f;
  _noise_c = 8.f;
}

}  // namespace fpvdesk
