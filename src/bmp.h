// fpvDESK: the HDZero OSD font, a BMP, to 0xAARRGGBB pixels (what kp::Radio::set_osd_font takes; the Android app
// decodes the same file with BitmapFactory).
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fpvdesk {

// 24- or 32-bit uncompressed (or BI_BITFIELDS) BMP; false: unreadable.
bool load_bmp_argb(const std::string &path, std::vector<uint32_t> &px, int &w, int &h);
// the same, from a BMP file's bytes in memory (the OSD font built into the program)
bool bmp_argb(const uint8_t *data, size_t size, std::vector<uint32_t> &px, int &w, int &h);

}  // namespace fpvdesk
