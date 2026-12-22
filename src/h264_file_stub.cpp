// fpvDESK: no H.264 writer on this system (Linux builds: the recorder says recording isn't available here).
// SPDX-License-Identifier: GPL-2.0-only
#include "h264_file.h"

namespace fpvdesk {

struct H264File::Impl {};
bool H264File::startup() { return true; }
void H264File::shutdown() {}
H264File::~H264File() { close(); }
bool H264File::open(const std::wstring &, const Format &) {
  _err = "recording isn't available on this system yet";
  return false;
}
bool H264File::write(const uint8_t *, int64_t) { return false; }
void H264File::close() {}

}  // namespace fpvdesk
