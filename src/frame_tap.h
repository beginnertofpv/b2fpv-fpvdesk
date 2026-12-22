// fpvDESK: the newest whole picture, for what sends the video on (the OBS feed, the recorder). Picture::take puts each
// finished picture here only while one of them is listening, so it costs nothing otherwise.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace fpvdesk {

class FrameTap {
public:
  // How many are listening (the feed server, the recorder): put() does nothing while this is 0.
  std::atomic<int> listeners{0};

  // The decode thread: a finished picture (RGBA, w x h).
  void put(const uint8_t *rgba, int w, int h) {
    if (listeners.load(std::memory_order_relaxed) == 0) return;
    {
      std::lock_guard<std::mutex> l(_m);
      _px.assign(rgba, rgba + size_t(w) * h * 4);
      _w = w;
      _h = h;
      _seq++;
    }
    _cv.notify_all();
  }
  // A listener: waits up to timeout for a picture newer than *seen, copies it into out. False: none came.
  bool next(uint64_t *seen, std::vector<uint8_t> &out, int *w, int *h, std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> l(_m);
    if (!_cv.wait_for(l, timeout, [&] { return _seq != *seen && _w > 0; })) return false;
    out = _px;
    *w = _w;
    *h = _h;
    *seen = _seq;
    return true;
  }
  void wake() { _cv.notify_all(); }

private:
  std::mutex _m;
  std::condition_variable _cv;
  std::vector<uint8_t> _px;
  int _w = 0, _h = 0;
  uint64_t _seq = 0;
};

}  // namespace fpvdesk
