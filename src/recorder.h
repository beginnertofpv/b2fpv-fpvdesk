// fpvDESK: recording the picture to an MP4 (H.264) file, on a thread of its own fed by the FrameTap. The file goes
// in Movies/fpvDESK (Mac) or Videos\fpvDESK (Windows), named by the time it started.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

#include "frame_tap.h"

namespace fpvdesk {

class Recorder {
public:
  explicit Recorder(FrameTap &tap) : _tap(tap) {}
  ~Recorder() { stop(); }
  // wide: the camera is 16:9 (else 4:3); pal: 50 pictures a second (else NTSC's 59.94)
  bool start(bool wide, bool pal);
  void stop();
  bool recording() const { return _running; }
  double seconds() const;               // since it started
  std::string file() const;             // the file being (or last) written
  std::string error() const;            // why it stopped or didn't start ("" if fine)
  static std::string folder();          // where recordings go (made when needed)

private:
  FrameTap &_tap;
  std::atomic<bool> _running{false};
  std::thread _t;
  mutable std::mutex _m;
  std::string _file, _error;
  double _t0 = 0;
  bool _wide = false, _pal = false;
  void loop();
};

}  // namespace fpvdesk
