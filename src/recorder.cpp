// fpvDESK: see recorder.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "recorder.h"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <vector>

#include "h264_file.h"
#include "log.h"

#if defined(_WIN32)
#include <objbase.h>
#include <shlobj.h>
#endif

namespace fpvdesk {

namespace fs = std::filesystem;

namespace {
std::string u8(const fs::path &p) {
  const auto s = p.u8string();
  return std::string(s.begin(), s.end());
}
double clock_s() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

std::string Recorder::folder() {
  fs::path p;
#if defined(_WIN32)
  PWSTR videos = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &videos))) p = fs::path(videos) / "fpvDESK";
  CoTaskMemFree(videos);
  if (p.empty()) {
    const wchar_t *u = _wgetenv(L"USERPROFILE");
    p = fs::path(u ? u : L".") / "Videos" / "fpvDESK";
  }
#else
  const char *h = std::getenv("HOME");
#if defined(__APPLE__)
  p = fs::path(h ? h : ".") / "Movies" / "fpvDESK";
#else
  p = fs::path(h ? h : ".") / "Videos" / "fpvDESK";
#endif
#endif
  std::error_code ec;
  fs::create_directories(p, ec);
  return u8(p);
}

bool Recorder::start(bool wide, bool pal) {
  stop();
  char name[64];
  const std::time_t now = std::time(nullptr);
  std::strftime(name, sizeof name, "fpvDESK-%Y-%m-%d-%H%M%S.mp4", std::localtime(&now));
  {
    std::lock_guard<std::mutex> l(_m);
    _file = u8(fs::u8path(folder()) / name);
    _error.clear();
  }
  _wide = wide;
  _pal = pal;
  _t0 = clock_s();
  _running = true;
  _tap.listeners++;
  _t = std::thread([this] { loop(); });
  return true;
}

void Recorder::stop() {
  if (_t.joinable()) {
    _running = false;
    _tap.wake();
    _t.join();
  }
}

double Recorder::seconds() const { return _running ? clock_s() - _t0 : 0; }
std::string Recorder::file() const {
  std::lock_guard<std::mutex> l(_m);
  return _file;
}
std::string Recorder::error() const {
  std::lock_guard<std::mutex> l(_m);
  return _error;
}

void Recorder::loop() {
#if defined(_WIN32)
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif
  H264File::startup();
  H264File out;
  std::vector<uint8_t> px, bgrx;
  int w = 0, h = 0;
  uint64_t seen = 0;
  bool opened = false;
  const std::string file = this->file();
  while (_running) {
    if (!_tap.next(&seen, px, &w, &h, std::chrono::milliseconds(200))) continue;
    if (!opened) {
      H264File::Format f;
      f.width = w & ~1;  // the encoders want even sizes
      f.height = h & ~1;
      // 720 wide shown 4:3 or 16:9 at its height
      const double shown = _wide ? 16.0 / 9 : 4.0 / 3;
      f.par_num = int(shown * f.height * 1000 / f.width + 0.5);
      f.par_den = 1000;
      f.fps_num = _pal ? 50 : 60000;
      f.fps_den = _pal ? 1 : 1001;
      f.bitrate = h > 600 ? 12000000 : 6000000;  // ~2.7 GB an hour: plenty for 720 x 480 at 60; HDZero's 720p twice that
      if (!out.open(fs::u8path(file).wstring(), f)) {
        std::lock_guard<std::mutex> l(_m);
        _error = out.error();
        KP_LOGW("record: %s", _error.c_str());
        break;
      }
      opened = true;
      KP_LOGI("record: started %s (%d x %d)", file.c_str(), f.width, f.height);
    }
    // the encoders take B, G, R, x; the picture is R, G, B, A
    const int fw = w & ~1, fh = h & ~1;
    bgrx.resize(size_t(fw) * fh * 4);
    for (int y = 0; y < fh; y++) {
      const uint8_t *s = px.data() + size_t(y) * w * 4;
      uint8_t *d = bgrx.data() + size_t(y) * fw * 4;
      for (int x = 0; x < fw; x++, s += 4, d += 4) {
        d[0] = s[2];
        d[1] = s[1];
        d[2] = s[0];
        d[3] = 255;
      }
    }
    const int64_t t = int64_t((clock_s() - _t0) * 1e7);
    if (!out.write(bgrx.data(), t)) {
      std::lock_guard<std::mutex> l(_m);
      _error = out.error();
      KP_LOGW("record: %s", _error.c_str());
      break;
    }
  }
  const uint64_t frames = out.frames();
  out.close();
  H264File::shutdown();
  _tap.listeners--;
  _running = false;
  if (opened) KP_LOGI("record: stopped, %llu pictures in %s", (unsigned long long)frames, file.c_str());
#if defined(_WIN32)
  CoUninitialize();
#endif
}

}  // namespace fpvdesk
