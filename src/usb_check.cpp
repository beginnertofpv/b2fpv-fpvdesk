// fpvDESK: see usb_check.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "usb_check.h"

#include <algorithm>
#include <cstdio>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/utsname.h>
#endif
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

namespace fpvdesk {

using nlohmann::json;

namespace {
long long num(const json &j, const char *k) { return j.contains(k) && j[k].is_number() ? j[k].get<long long>() : 0; }
std::string fmt(const char *f, double a, double b = 0) {
  char s[96];
  std::snprintf(s, sizeof s, f, a, b);
  return s;
}
}  // namespace

std::string system_description() {
  std::string s;
#if defined(_WIN32)
  using RtlGetVersionFn = LONG(WINAPI *)(OSVERSIONINFOW *);
  OSVERSIONINFOW v{};
  v.dwOSVersionInfoSize = sizeof v;
  if (auto f = reinterpret_cast<RtlGetVersionFn>(
          reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion"))))
    f(&v);
  s = "Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + "." +
      std::to_string(v.dwBuildNumber);
#elif defined(__APPLE__)
  char ver[64] = {}, model[64] = {};
  size_t n = sizeof ver;
  sysctlbyname("kern.osproductversion", ver, &n, nullptr, 0);
  n = sizeof model;
  sysctlbyname("hw.model", model, &n, nullptr, 0);
  utsname u{};
  uname(&u);
  s = std::string("macOS ") + ver + " (" + u.machine + ", " + model + ")";
#else
  utsname u{};
  uname(&u);
  s = std::string(u.sysname) + " " + u.release + " (" + u.machine + ")";
#endif
  s += ", " + std::to_string(std::thread::hardware_concurrency()) + " cores";
  return s;
}

void UsbCheck::start(double now_s, const json &status) {
  *this = UsbCheck{};
  _running = true;
  _t0 = now_s;
  _s0 = status;
}

double UsbCheck::progress(double now_s) const {
  return _running ? std::clamp((now_s - _t0) / kSeconds, 0.0, 1.0) : _done ? 1.0 : 0.0;
}

bool UsbCheck::feed(double now_s, const json &st, const UsbCheckInfo &info) {
  if (!_running) return false;
  _samples++;
  const json v = st.contains("video") ? st["video"] : json::object();
  if (v.value("locked", false)) _locked++;
  _fps_sum += v.value("fps", 0.0);
  _snr_sum += st.value("snr_db", 0.0);
  _dsp_max = std::max(_dsp_max, st.value("dsp_load", 0.0));
  _dec_max = std::max(_dec_max, st.value("decode_load", 0.0));
  _fell_back |= st.value("fallback", false) && !_s0.value("fallback", false);
  _was_usb2 |= !st.value("usb3", true);
  _strong |= info.too_strong;
  if (now_s - _t0 < kSeconds) return false;
  finish(now_s, st, info);
  return true;
}

void UsbCheck::finish(double now_s, const json &st, const UsbCheckInfo &info) {
  _running = false;
  _done = true;
  const double secs = std::max(1.0, now_s - _t0);
  const bool watching = st.value("mode", "") == "watch" && _s0.value("mode", "") == "watch";
  const double lost = (num(st, "dropped") - num(_s0, "dropped")) / secs;
  const double skipped = (num(st, "stream_dropped") - num(_s0, "stream_dropped")) / secs;
  // what this computer threw away itself, because the picture took it too long to draw
  const double behind = (num(st, "decode_dropped") - num(_s0, "decode_dropped")) / secs;
  const long long restarts = num(st, "restarts") - num(_s0, "restarts");
  const double fps = _samples ? _fps_sum / _samples : 0, snr = _samples ? _snr_sum / _samples : 0;
  const double lock = _samples ? double(_locked) / _samples : 0;
  const double msps = st.value("watch_msps", 0.0);

  if (!watching) {
    _verdict = Verdict::NoWatch;
    _headline = "Couldn't check: watch a channel first";
    _advice = "Pick a channel (or Scan) so the radio is streaming, then run the check again.";
  } else if (_was_usb2) {
    _verdict = Verdict::Bad;
    _headline = "The adapter is on USB 2";
    _advice = "Video needs USB 3: plug the adapter straight into a USB 3 port (no hub), or try another cable.";
  } else if (restarts > 0 || lost > 5 || _fell_back) {
    _verdict = Verdict::Bad;
    _headline = "This USB port is dropping the stream";
    _advice = "Try the computer's other USB port, without a hub or dongle if you can, and close heavy programs.";
  } else if (behind > 5) {
    _verdict = Verdict::Bad;
    _headline = "This computer isn't keeping up with the picture";
    _advice = "The USB port is fine. Close heavy programs, and in the Picture tab turn off the noise filter and Sharp OSD.";
  } else if (lost > 0.5 || (lock > 0.9 && fps < 50) || _dsp_max > 0.9 || _dec_max > 0.9) {
    _verdict = Verdict::Fair;
    _headline = "Mostly fine, with some losses";
    _advice = _dsp_max > 0.9 || _dec_max > 0.9 ? "The computer is close to its limit: close other programs."
                                               : "If the picture tears, try the other USB port.";
  } else {
    _verdict = Verdict::Good;
    _headline = "The USB link looks good";
    _advice = lock < 0.5 ? "The USB is fine. No steady picture, though: check the channel and the VTX."
                         : "Nothing lost: this port is a good one for the adapter.";
    if (msps > 0 && msps < 30)
      _advice += " (Checked at 20 MS/s, which is what the app is using here.)";
  }
  if (_strong && _verdict != Verdict::NoWatch)
    _advice += " Also: the signal is too strong (quad very close): move it a few feet away.";

  std::string r = "fpvDESK USB check\n";
  r += "App: fpvDESK " + info.version + "\n";
  r += "Computer: " + system_description() + "\n";
  r += "Adapter: " + info.adapter + (info.where.empty() ? "" : ", " + info.where) + ", chip " +
       st.value("chip", "?") + ", USB " + (st.value("usb3", false) ? "3" : "2") + "\n";
  r += "Result: " + _headline + "\n";
  if (watching) {
    r += fmt("Watch: %.3f MHz at %.0f MS/s", st.value("watch_hz", 0.0) / 1e6, msps) +
         (st.value("fallback", false) ? " (fell back to 20)" : "") + "\n";
    r += fmt("Picture: locked %.0f %% of the time, %.0f fps", lock * 100, fps) + fmt(", SNR %.0f dB", snr) +
         (_strong ? ", signal too strong" : "") + "\n";
    r += fmt("Stream: %.1f blocks lost/s, %.1f late blocks skipped/s", lost, skipped) + ", " +
         std::to_string(restarts) + " restarts\n";
    r += fmt("Drawing: %.1f pieces thrown away/s (computer too slow)", behind) + "\n";
    r += fmt("Load (max): radio %.0f %%, decoder %.0f %%", _dsp_max * 100, _dec_max * 100) + "\n";
  }
  r += fmt("Over %.0f s", secs) + "\n";
  _report = r;
}

}  // namespace fpvdesk
