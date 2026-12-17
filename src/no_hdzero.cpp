// fpvDESK is analog only: this file stands in for fpvDROID's HDZero half of the radio (radio_hdz.cpp,
// hdz_watch.cpp, hdz_scan.cpp and dsp/hdz), which the build leaves out, so the program has no HDZero decoder in it.
// The radio still compiles against HDZero's headers; these are the few pieces it links to, doing nothing:
// a scan never goes on to HDZero channels, and the app never asks for an HDZero watch.
#include "log.h"
#include "radio.h"

#include <ostream>

namespace hdz {
std::atomic<int> Resampler::default_{-1};
}

namespace kp {

HdzWatch::~HdzWatch() = default;
HdzWatch::Status HdzWatch::status() const { return {}; }
void HdzWatch::Status::json(std::ostream &o) const { o << "{}"; }
std::string HdzWatch::Status::log() const { return "no HDZero in this build"; }

bool Radio::start_hdz_steps() {
  // the scan's analog plan is its whole plan
  std::lock_guard<std::mutex> l(_m);
  _hdz_try.clear();
  _scan_analog_n = _steps.size();
  if (_mode_epoch == _epoch_seen) {
    _step = _scan_analog_n;
    _plan_n = _scan_analog_n;
  }
  return false;
}
void Radio::begin_watch_hdz(double hz) { KP_LOGI("radio: %.3f MHz asked as HDZero: not in this build", hz / 1e6); }
void Radio::handle_watch_hdz(Bank &) {}
void Radio::handle_scan_hdz(Bank &) {}
void Radio::end_hdz() {}

}  // namespace kp
