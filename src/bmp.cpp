// SPDX-License-Identifier: GPL-2.0-only
#include "bmp.h"

#include <cstdio>
#include <cstring>

namespace fpvdesk {

static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
static uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | p[1] << 8); }

bool load_bmp_argb(const std::string &path, std::vector<uint32_t> &px, int &w, int &h) {
  FILE *f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> d;
  uint8_t buf[65536];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) d.insert(d.end(), buf, buf + n);
  std::fclose(f);
  return bmp_argb(d.data(), d.size(), px, w, h);
}

bool bmp_argb(const uint8_t *data, size_t size, std::vector<uint32_t> &px, int &w, int &h) {
  const std::vector<uint8_t> d(data, data + size);
  if (d.size() < 54 || d[0] != 'B' || d[1] != 'M') return false;
  const uint32_t off = u32(&d[10]), hdr = u32(&d[14]);
  const int32_t bw = int32_t(u32(&d[18])), bh = int32_t(u32(&d[22]));
  const uint16_t bpp = u16(&d[28]);
  const uint32_t comp = u32(&d[30]);
  if (bw <= 0 || bh == 0 || (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3)) return false;
  // 32-bit with an alpha mask (a V4/V5 header): that byte is alpha; otherwise every pixel is opaque, as Android
  // decodes the same file
  const bool alpha = bpp == 32 && hdr >= 56 && u32(&d[14 + 52]) == 0xff000000u;
  const bool top_down = bh < 0;
  w = bw;
  h = top_down ? -bh : bh;
  const size_t stride = ((size_t(w) * bpp / 8) + 3) & ~size_t(3);
  if (off + stride * h > d.size()) return false;
  px.assign(size_t(w) * h, 0);
  for (int y = 0; y < h; y++) {
    const uint8_t *row = &d[off + stride * (top_down ? y : h - 1 - y)];
    for (int x = 0; x < w; x++) {
      const uint8_t *p = row + x * (bpp / 8);
      const uint32_t a = alpha ? p[3] : 0xff;
      px[size_t(y) * w + x] = a << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0];
    }
  }
  return true;
}

}  // namespace fpvdesk
