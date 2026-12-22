// fpvDESK: the signal over the last 30 s (the meter), and the low-signal alarm. After FPV_Snowcatcher's meter
// (github.com/Astro-Pete/fpv-snowcatcher, GPL-2.0): the alarm arms once the signal has been good, so it does not
// sound for a quad that is not on yet, and it stops after ten beeps.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <vector>

namespace fpvdesk {

class SignalWatch {
public:
  static constexpr double kEvery = 0.25, kSpan = 30;
  static constexpr float kLowDb = 10, kGoodDb = 15, kArmDb = kLowDb + 3;

  // Each status read while a channel is watched. True: beep now.
  bool feed(double t, float snr_db, bool alarm_on) {
    if (t - _last > 2) reset();  // another watch: a new line
    _last = t;
    _db.push_back(std::max(0.f, snr_db));
    if (_db.size() > size_t(kSpan / kEvery)) _db.erase(_db.begin());
    if (snr_db >= kArmDb) {
      if (_good_since < 0) _good_since = t;
      if (t - _good_since >= 2) _armed = true, _beeps = 0;
    } else {
      _good_since = -1;
    }
    if (snr_db >= kLowDb) _low_since = -1;
    else if (_low_since < 0) _low_since = t;
    _low = _armed && _low_since >= 0 && t - _low_since >= 0.5;
    if (!alarm_on || !_low || _beeps >= 10 || t - _beeped < 1) return false;
    _beeped = t;
    if (++_beeps >= 10) _armed = false;  // enough: it is gone. A good signal arms it again
    return true;
  }
  void reset() { *this = SignalWatch{}; }
  bool low() const { return _low; }
  const std::vector<float> &history() const { return _db; }

private:
  std::vector<float> _db;
  double _last = -10, _good_since = -1, _low_since = -1, _beeped = -10;
  bool _armed = false, _low = false;
  int _beeps = 0;
};

}  // namespace fpvdesk
