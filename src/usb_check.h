// fpvDESK: the USB check (after Play RX's): 20 s of the radio's own numbers while it watches, a verdict in plain
// words, and a report to paste into the B2FPV group when asking for help.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <string>

#include "json.hpp"

namespace fpvdesk {

struct UsbCheckInfo {  // what the app knows besides the radio's status
  std::string version;    // fpvDESK's
  std::string adapter;    // its name
  std::string where;      // "bus 1 port 2"
  bool too_strong = false;
};

class UsbCheck {
public:
  static constexpr double kSeconds = 20;
  enum class Verdict { Good, Fair, Bad, NoWatch };

  void start(double now_s, const nlohmann::json &status);
  // Each status the app reads while it runs. True when it has just finished.
  bool feed(double now_s, const nlohmann::json &status, const UsbCheckInfo &info);
  void cancel() { _running = false; }
  bool running() const { return _running; }
  bool done() const { return _done; }
  double progress(double now_s) const;  // 0..1
  Verdict verdict() const { return _verdict; }
  const std::string &headline() const { return _headline; }  // one line, plain words
  const std::string &advice() const { return _advice; }
  const std::string &report() const { return _report; }      // for the clipboard

private:
  bool _running = false, _done = false;
  double _t0 = 0;
  nlohmann::json _s0;
  int _samples = 0, _locked = 0;
  double _fps_sum = 0, _snr_sum = 0, _dsp_max = 0, _dec_max = 0;
  bool _fell_back = false, _was_usb2 = false, _strong = false;
  Verdict _verdict = Verdict::NoWatch;
  std::string _headline, _advice, _report;
  void finish(double now_s, const nlohmann::json &status, const UsbCheckInfo &info);
};

// The computer, for the report: "macOS 15.2 (arm64)", "Windows 10.0.26100", ...
std::string system_description();

}  // namespace fpvdesk
