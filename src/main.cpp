// fpvDESK: an FPV video receiver for the desktop (macOS first), analog and HDZero (beta), over an RTL8812BU Wi-Fi adapter.
// The radio, the decoders and the spectrum are fpvDROID's (github.com/Auburn/fpvDROID, GPL-2.0); this file is the
// window around them: the picture, the Channel / Spectrum / Picture / Radio tabs, the keyboard, and the adapter's
// life (found, switched to USB 3, opened, lost, found again).
// SPDX-License-Identifier: GPL-2.0-only
#define GL_SILENCE_DEPRECATION
#include <GLFW/glfw3.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <exception>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "adapter.h"
#include "bmp.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "json.hpp"
#include "log.h"
#include "radio.h"
#include "picture_filters.h"
#include "feed_server.h"
#include "gfx.h"
#include "frame_tap.h"
#include "osd_overlay.h"
#include "recorder.h"
#include "instance.h"
#include "settings.h"
#include "signal_watch.h"
#include "spectrum_log.h"
#include "stb_image_write.h"
#include "usb_check.h"
#include "video.h"
#include "window_mode.h"

// Windows last: its headers define near, far, NEAR and FAR, names the receiver uses
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <mmsystem.h>
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

// built into the program (cmake/embed.cmake)
extern const unsigned char fpvdesk_bebas[], fpvdesk_barlow[], fpvdesk_barlow_semibold[], fpvdesk_osd_font[];
extern const unsigned long fpvdesk_bebas_size, fpvdesk_barlow_size, fpvdesk_barlow_semibold_size,
    fpvdesk_osd_font_size;

using nlohmann::json;
using namespace fpvdesk;
namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------------------------------------------------------
// Channels (fpvDROID Settings.kt Channels, Plans.kt)

struct Channel {
  char band;
  int n;
  int mhz;
  std::string name() const { return std::string(1, band) + std::to_string(n); }
};

const char kBands[] = {'R', 'F', 'A', 'B', 'E', 'L'};
const char *band_title(char b) {
  switch (b) {
    case 'R': return "Raceband";
    case 'F': return "Fatshark";
    case 'A': return "Boscam A";
    case 'B': return "Boscam B";
    case 'E': return "Boscam E";
    default: return "Lowband";
  }
}
const int *band_table(char b) {
  static const int A[] = {5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725};
  static const int B[] = {5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866};
  static const int E[] = {5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945};
  static const int F[] = {5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880};
  static const int R[] = {5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917};
  static const int L[] = {5362, 5399, 5436, 5473, 5510, 5547, 5584, 5621};
  switch (b) {
    case 'A': return A;
    case 'B': return B;
    case 'E': return E;
    case 'F': return F;
    case 'L': return L;
    default: return R;
  }
}
std::vector<Channel> analog_channels(char b) {
  std::vector<Channel> v;
  for (int i = 0; i < 8; i++) v.push_back({b, i + 1, band_table(b)[i]});
  return v;
}
// HDZero's own two bands, as its goggles name them: Raceband (R1-R8, E1, F1, F2, F4) and Lowband (L1-L8)
std::vector<Channel> hdz_channels(char band) {
  if (band == 'L') return analog_channels('L');
  auto v = analog_channels('R');
  v.push_back({'E', 1, 5705});
  v.push_back({'F', 1, 5740});
  v.push_back({'F', 2, 5760});
  v.push_back({'F', 4, 5800});
  return v;
}
// The channel at mhz within 4 MHz (prefer's band first on a tie: F8 and R7 share 5880)
std::optional<Channel> channel_at(double mhz, char prefer) {
  std::optional<Channel> best;
  double bd = 4.0;
  for (char b : kBands)
    for (const auto &c : analog_channels(b)) {
      const double d = std::fabs(c.mhz - mhz);
      if (d < bd || (best && d == bd && c.band == prefer && best->band != prefer)) {
        bd = d;
        best = c;
      }
    }
  return best;
}
std::string channel_name(double mhz, char prefer) {
  if (auto c = channel_at(mhz, prefer)) return c->name();
  return std::to_string(int(std::lround(mhz)));
}

struct Marker {
  std::string name;
  double mhz;
};
std::vector<Marker> dji_plan(int model) {
  switch (model) {
    case 1: return {{"CH1", 5768.5}, {"CH2", 5804.5}, {"CH3", 5839.5}, {"40M", 5794.5}};
    case 2: return {{"CH1", 5768.5}, {"CH2", 5789.5}, {"CH3", 5814.5}, {"40/60M", 5794.5}};
    default: {
      std::vector<Marker> v;
      const int f[] = {5660, 5695, 5735, 5770, 5805, 5878, 5914, 5839};
      for (int i = 0; i < 8; i++) v.push_back({"CH" + std::to_string(i + 1), double(f[i])});
      return v;
    }
  }
}
const char *kDjiModels[] = {"V1/V2 / Walksnail", "O3", "O4"};

// ---------------------------------------------------------------------------------------------------------------
// Log: a file in the settings folder, and stderr

FILE *g_log = nullptr, *g_log2 = nullptr;  // the settings folder's, and ~/fpvDESK's when that folder is there
std::mutex g_log_m;
// the radio says when the VTX is so close or loud that the adapter clips at its lowest gain (it only logs it):
// that tears the picture, and only distance or less VTX power puts it right, so the window says so
std::atomic<bool> g_too_strong{false};
void log_sink(kp::LogLevel l, const char *line) {
  if (std::strstr(line, "radio: signal too strong for the adapter")) g_too_strong = true;
  else if (std::strstr(line, "radio: signal no longer too strong")) g_too_strong = false;
  std::lock_guard<std::mutex> lk(g_log_m);
  if (!g_log) return;
  const std::time_t t = std::time(nullptr);
  char ts[16];
  std::strftime(ts, sizeof ts, "%H:%M:%S", std::localtime(&t));
  static const char tag[] = {'D', 'I', 'W', 'E'};
  for (FILE *f : {g_log, g_log2}) {
    if (!f) continue;
    std::fprintf(f, "%s %c %s\n", ts, tag[int(l)], line);
    std::fflush(f);
  }
}

// Something is on the channel but no steady picture comes through: "Weak signal", not "No signal" (after Play RX).
// The watch's SNR in dB: noise alone sits near 0; a carrier the decoder cannot hold yet shows a few dB.
constexpr double kWeakSnrDb = 6;
constexpr double kWeakLockedSnrDb = 10;  // a picture holding on, but this close to the noise: it will break up
bool weak_signal(const json &st) {
  if (st.value("mode", "") != "watch") return false;
  const bool locked = st.contains("video") && st["video"].value("locked", false);
  const double snr = st.value("snr_db", 0.0);
  return locked ? snr < kWeakLockedSnrDb : snr >= kWeakSnrDb;
}

// ---------------------------------------------------------------------------------------------------------------
// The picture: the radio's frames (on its decode thread) into a buffer the window uploads

std::atomic<bool> g_sharp_osd{true}, g_hd{false};
std::atomic<bool> g_analog{true};  // the watch is analog: the clean-ups are for its noise and fringes, not for HDZero
FrameTap g_tap;  // whole pictures for the OBS feed and the recorder  // Settings::sharp_osd, hd (the UI thread sets them)

struct Picture {
  std::mutex m;
  Denoise denoise;
  std::vector<uint8_t> was;  // a row as last shown (HD)
  // brightness and so on, applied to a copy: the clean-ups go on working from the picture as decoded
  Adjust adjust;
  Adjuster adjuster;
  std::vector<uint8_t> adjusted;
  void set_adjust(const Adjust &a) {
    std::lock_guard<std::mutex> l(m);
    if (a == adjust) return;
    adjust = a;
    adjuster.set(a);
    adjusted.clear();
    if (!a.none() && w > 0) {
      adjusted = px;
      for (int y = 0; y < h; y++) adjuster.row(adjusted.data() + size_t(w) * 4 * y, w);
    }
    version++;
  }
  const std::vector<uint8_t> &shown() const { return adjusted.empty() ? px : adjusted; }  // under m
  std::vector<uint8_t> px;
  OsdOverlay osd;            // HDZero's OSD, over the picture
  std::vector<uint8_t> out;  // a picture with it in
  int w = 0, h = 0;
  uint64_t version = 0;      // bumped by every frame (or strip)
  uint64_t finished = 0;     // whole pictures
  double last_s = 0;         // when the last one came (steady clock, s)

  void take(const kp::Frame &f) {
    std::lock_guard<std::mutex> l(m);
    if (f.width != w || f.height != h) {
      w = f.width;
      h = f.height;
      px.assign(size_t(w) * h * 4, 0);
      adjusted.clear();
      if (!adjust.none()) adjusted = px;
    }
    const size_t row = size_t(w) * 4;
    const int y0 = std::clamp(f.y0, 0, h), y1 = std::clamp(f.y1, 0, h);
    const bool analog = g_analog.load(std::memory_order_relaxed);
    const bool hd = analog && g_hd.load(std::memory_order_relaxed) && finished > 0;
    const bool sharp = analog && g_sharp_osd.load(std::memory_order_relaxed);
    for (int y = y0; y < y1; y++) {
      uint8_t *dst = px.data() + row * y;
      if (hd) was.assign(dst, dst + row);
      std::memcpy(dst, f.data + row * y, row);
      if (hd) denoise.row(dst, was.data(), w);
      if (sharp) sharp_osd_row(dst, y > 0 ? dst - row : nullptr, w);
      if (!adjusted.empty()) {
        std::memcpy(adjusted.data() + row * y, dst, row);
        adjuster.row(adjusted.data() + row * y, w);
      }
    }
    version++;
    if (f.finished()) {
      finished++;
      if (hd) denoise.frame_done();
      osd.take(f.layer);
      if (osd.empty() || g_tap.listeners.load(std::memory_order_relaxed) == 0) {
        g_tap.put(shown().data(), w, h);
      } else {
        out = shown();
        osd.burn(out.data(), w, h);
        g_tap.put(out.data(), w, h);
      }
    }
    last_s = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }
  void clear() {
    std::lock_guard<std::mutex> l(m);
    denoise.reset();
    osd.clear();
    finished = 0;
    w = h = 0;
    px.clear();
    adjusted.clear();
    version++;
    last_s = 0;
  }
};
Picture g_pic;
double now_s() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------------------------------------------------------
// The adapter's life, on a thread of its own: find it, switch it to USB 3, open the radio (~5 s), notice it gone

enum class Link { Searching, Switching, Opening, Open, Failed };

struct App;
void apply_all(App &a, bool rewatch);
void watch_current(App &a, bool fresh);

struct App {
  Settings s;
  std::unique_ptr<kp::Radio> radio;
  std::atomic<Link> link{Link::Searching};
  std::mutex msg_m;
  std::string link_msg;     // what the link thread says (under msg_m)
  std::string adapter_name;
  std::string adapter_where;  // "bus 1 port 2" (for the USB check's report)
  std::atomic<int> adapters_seen{0};  // plugged in, this window's or not
  UsbCheck usb_check;
  FeedServer feed{g_tap};
  Recorder rec{g_tap};
  std::string feed_error;
  std::atomic<bool> quit{false};
  std::atomic<bool> just_opened{false};  // the UI thread applies the settings and starts the watch
  std::thread link_thread;

  // UI state
  enum Tab { TabChannel, TabSpectrum, TabPicture, TabRadio } tab = TabChannel, shown_tab = TabChannel;
  int force_tab = -1;  // a tab the program picks (a click on the spectrum, S): selected in the tab bar once
  void go(Tab t) {
    tab = t;
    force_tab = t;
  }
  // A computer that cannot keep up throws pieces of the picture away, which tears it. The app then does less, a step
  // at a time, until it keeps up (follow_load); the settings themselves stay as chosen. 0: everything as chosen.
  // 1: no picture clean-ups. 2: and one antenna. 3: and 20 MS/s.
  int light = 0;
  double load_t = 0, load_lost = 0, load_hold = 0;
  int load_bad = 0;
  bool started = false;  // the window has drawn for two seconds: this start worked
  bool panel = true;
  bool scanning = false;
  GLFWwindow *win = nullptr;
  bool fullscreen = false;           // as the last frame had it (the Mac's green button changes it too)
  bool panel_in_window = true;       // the panel before full screen, which starts with the picture alone
  double mouse_moved = 0;            // full screen: the pointer and the buttons go 2.5 s after it last moved
  int win_w = 1280, win_h = 800;
  SignalWatch signal;
  double locked_since = -1, unlocked_since = -1;  // auto-record
  bool auto_recording = false, auto_held = false;  // it started this one; stopped by hand: not again with this picture
  std::string note;                  // a short message over the picture (a screenshot saved)
  double note_until = 0;
  void tell(const std::string &m) {
    note = m;
    note_until = now_s() + 3;
  }
  json status = json::object();
  json spectrum = json::object();
  double status_t = 0, spectrum_t = 0;
  // the spectrum page
  SpectrumLog sp_log;
  float usb_clean = -1;  // the share of the adapter's data that arrives, over the last second or two (-1: not known)
  double usb_t = -1, usb_lost = 0;
  bool sp_frozen = false, sp_drag = false;
  double zoom_lo = 0, zoom_hi = 0;    // the part of the band shown (0: all of it)
  double swept_lo = 0, swept_hi = 0;  // what the radio sweeps now
  double zoomed_t = 0;                // when the zoom last changed
  gfx::Texture wf_tex;
  uint64_t wf_seen = ~0ull;
  Plan plan;
  double plan_t = -1e9;
  int plan_key = -1, plan_kept = -1;
  std::vector<uint32_t> font_px;
  int font_w = 0, font_h = 0;

  void say(const std::string &m) {
    std::lock_guard<std::mutex> l(msg_m);
    link_msg = m;
  }
  std::string said() {
    std::lock_guard<std::mutex> l(msg_m);
    return link_msg;
  }
  bool open() const { return link == Link::Open; }
  // Auto's memory (settings' auto20). Read at each open, so that a watch going on is not retuned for it.
  bool start20 = false;
  double opened_t = -1e9;
  int quick_stops = 0;  // opens in a row that followed one less than 30 s before: the stream does not live at 40
};

void link_loop(App &a) {
  std::map<std::string, double> busy_until;  // "bus:port" -> when to try it again
  int switch_tries = 0;
  double retry_at = 0;
  while (!a.quit) {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    if (a.link == Link::Open) {
      if (a.radio->dead()) {
        KP_LOGW("radio: stopped (adapter lost or stream failed); reopening");
        a.radio->close();
        g_pic.clear();
        a.say("The adapter stopped. Looking for it again...");
        a.link = Link::Searching;
        switch_tries = 0;
      }
      continue;
    }
    if (now_s() < retry_at) continue;
#ifndef FPVDESK_SIMULATED
    // the first adapter no other fpvDESK window is using (one found busy is left alone for a while)
    const auto all = find_adapters();
    a.adapters_seen = int(all.size());
    Adapter ad;
    for (const auto &c : all) {
      const auto b = busy_until.find(std::to_string(c.bus) + ":" + c.port);
      if (b == busy_until.end() || now_s() > b->second) {
        ad = c;
        break;
      }
    }
    if (!ad.present) {
      a.link = Link::Searching;
      a.say(all.empty() ? "" : all.size() == 1 ? "The adapter is in use by another fpvDESK window: plug in another one"
                                               : "Every adapter is in use by another fpvDESK window: plug in another one");
      switch_tries = 0;
      continue;
    }
    if (a.adapter_name != ad.name() || a.link == Link::Searching)
      KP_LOGI("adapter: %s on bus %d port %s, %s", ad.name().c_str(), ad.bus, ad.port.c_str(),
              ad.usb3 ? "USB 3" : "USB 2");
    a.adapter_name = ad.name();
    a.adapter_where = "bus " + std::to_string(ad.bus) + " port " + ad.port;
    if (!ad.usb3 && ad.rtl_pid == 0xb812 && switch_tries < 2) {
      a.link = Link::Switching;
      a.say("Switching " + ad.name() + " to USB 3...");
      bool req = false;
      KP_LOGI("usb3 switch: asking (try %d)", switch_tries + 1);
      // the second try forces it: a chip can power up looking as if it had tried already (seen on a Mac)
      const std::string r = switch_to_usb3(ad, switch_tries == 1, &req);
      KP_LOGI("usb3 switch: %s", r.c_str());
      switch_tries++;
      if (req) {
        std::this_thread::sleep_for(std::chrono::seconds(3));  // it re-enumerates
        continue;
      }
    }
#else
    a.adapter_name = "Simulated adapter";
#endif
    a.link = Link::Opening;
    a.say("Starting the radio...");
    try {
#ifndef FPVDESK_SIMULATED
      a.radio->open(-1, ad.bus, ad.port);  // (several adapters: one window each)
#else
      a.radio->open(-1);
#endif
      a.link = Link::Open;
      a.say("");
      a.just_opened = true;
    } catch (const std::exception &e) {
      KP_LOGE("open failed: %s", e.what());
#ifndef FPVDESK_SIMULATED
      if (std::strstr(e.what(), "busy")) {  // another fpvDESK window has it: try the next one at once
        busy_until[std::to_string(ad.bus) + ":" + ad.port] = now_s() + 15;
        KP_LOGI("adapter: bus %d port %s is in use by another window", ad.bus, ad.port.c_str());
        a.link = Link::Searching;
        continue;
      }
#endif
      a.link = Link::Failed;
      std::string m = std::string("Could not start the adapter: ") + (e.what()[0] ? e.what() : "unknown error");
#ifdef _WIN32
      m += ". On Windows the adapter needs the WinUSB driver, once: see \"First time on Windows\" in the README.";
#endif
      a.say(m);
      retry_at = now_s() + 4;
    }
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Radio commands (UI thread)

double pilot_mhz_near(App &a, double mhz, bool hdz) {
  // where the last scan measured this channel's transmitter, if it found one (analog only: HDZero sits on its grid)
  if (hdz || !a.status.contains("pilots")) return mhz;
  for (const auto &p : a.status["pilots"])
    if (p.value("kind", "") == "analog" && std::fabs(p.value("mhz", 0.0) - mhz) < 4) return p.value("mhz", mhz);
  return mhz;
}

void watch_current(App &a, bool fresh) {
  if (!a.open() || a.s.channel_mhz <= 0) return;
  const double mhz = pilot_mhz_near(a, a.s.channel_mhz, a.s.hdzero);
  g_analog = !a.s.hdzero;
  if (a.s.hdzero) g_too_strong = false;  // (an analog watch's notice)
  a.radio->watch(mhz * 1e6, a.s.hdzero ? kp::Kind::Hdz : kp::Kind::Analog);
  a.scanning = false;
  if (fresh) g_pic.clear();
}

void pick_channel(App &a, int mhz, bool hdz) {
  a.s.channel_mhz = mhz;
  a.s.hdzero = hdz;
  a.s.save();
  watch_current(a, true);
}

void start_scan(App &a) {
  if (!a.open()) return;
  a.radio->scan(a.s.channel_mhz > 0 ? a.s.channel_mhz * 1e6 : 0, a.s.hdzero ? kp::Kind::Hdz : kp::Kind::Analog);
  a.scanning = true;
  g_pic.clear();
}

// The analog / HDZero switch: the same frequency, if it is one of the other system's channels
void set_system(App &a, bool hdz) {
  if (a.s.hdzero == hdz) return;
  a.s.hdzero = hdz;
  if (a.light > 0) {  // (what the one was too heavy for says nothing of the other)
    a.light = 0;
    apply_all(a, true);
  }
  if (hdz && a.s.band != 'L') a.s.band = 'R';
  bool keep = false;
  for (const auto &c : hdz ? hdz_channels(a.s.band) : analog_channels(a.s.band)) keep |= c.mhz == a.s.channel_mhz;
  if (!keep) a.s.channel_mhz = (hdz ? hdz_channels(a.s.band) : analog_channels(a.s.band))[0].mhz;
  a.s.save();
  watch_current(a, true);
}

// The picture's shape: HDZero's comes from its VTX, an analog camera's is the setting
bool shown_wide(const App &a) {
  if (a.status.value("kind", "") == "hdzero" && a.status.contains("video") && a.status["video"].contains("aspect"))
    return a.status["video"].value("aspect", "") == "16:9";
  return a.s.wide;
}

std::pair<double, double> sweep_span(const App &a) {
  return a.s.band == 'L' ? std::make_pair(5340.0, 5640.0) : std::make_pair(5635.0, 5955.0);
}

std::pair<double, double> view_span(const App &a) {
  return a.zoom_hi > 0 ? std::make_pair(a.zoom_lo, a.zoom_hi) : sweep_span(a);
}

// The part of the band to show: 30 MHz at least, inside the band; all of it is no zoom
void set_zoom(App &a, double lo, double hi) {
  const auto [bl, bh] = sweep_span(a);
  if (hi - lo < 30) {
    const double c = (lo + hi) / 2;
    lo = c - 15, hi = c + 15;
  }
  if (hi - lo >= (bh - bl) * .97) lo = hi = 0;
  else if (lo < bl) hi += bl - lo, lo = bl;
  else if (hi > bh) lo -= hi - bh, hi = bh;
  a.zoom_lo = lo, a.zoom_hi = hi;
  a.zoomed_t = now_s();
}

// Leave out the weak "carriers" on a strong transmitter's own skirts: 18 dB or more under one within 25 MHz
void drop_skirts(json &spectrum) {
  json &c = spectrum.at("carriers");
  json kept = json::array();
  for (const auto &x : c) {
    bool skirt = false;
    for (const auto &y : c)
      skirt |= std::fabs(y.value("mhz", 0.0) - x.value("mhz", 0.0)) < 25 && y.value("snr", 0.0) >= x.value("snr", 0.0) + 18;
    if (!skirt) kept.push_back(x);
  }
  c = std::move(kept);
}

// Sweep the part shown alone: a narrower one comes round faster
void start_sweep(App &a) {
  if (!a.open()) return;
  const auto [lo, hi] = view_span(a);
  a.swept_lo = lo, a.swept_hi = hi;
  a.radio->sweep(lo * 1e6, hi * 1e6);
  a.scanning = false;
}

void apply_adjust(App &a) { g_pic.set_adjust({a.s.brightness, a.s.contrast, a.s.saturation, a.s.mono}); }

void apply_picture(App &a) {
  g_sharp_osd = a.s.sharp_osd && a.light < 1;
  g_hd = a.s.hd && a.light < 1;
  kp::PictureOpts p;
  p.comb = a.s.comb;
  p.smooth_lines = a.s.smooth_lines;
  p.strips = a.s.low_latency;
  p.hold_frames = a.s.hold_torn ? 2 : 0;
  p.auto_levels = a.s.auto_levels;
  p.noise_filter = a.s.noise_filter && a.light < 1;
  p.follow_carrier = a.light < 1;  // (weak signal recovery: at work only while the signal is weak)
  a.radio->set_picture(p);
  a.radio->set_osd_shown(a.s.osd);
}

// The OBS feed on or off, as the settings say
void apply_feed(App &a) {
  a.feed.stop();
  a.feed_error.clear();
  if (a.s.obs && !a.feed.start(a.s.obs_port, a.s.obs_lan)) a.feed_error = a.feed.error();
}

// Recording on or off (the button, R)
void toggle_recording(App &a) {
  if (a.rec.recording()) {
    a.rec.stop();
    a.auto_held = a.auto_recording;  // stopped by hand: auto-record waits for the picture to go and come back
    a.auto_recording = false;
    return;
  }
  const bool pal = a.status.contains("video") && a.status["video"].value("std", "").rfind("PAL", 0) == 0;
  a.rec.start(shown_wide(a), pal);
}

// Auto-record (after FPV_Snowcatcher's): on once the picture has held a second, off once it has been gone for five
void auto_record(App &a, double t) {
  const bool locked = a.open() && a.status.value("mode", "") == "watch" && a.status.contains("video") &&
                      a.status["video"].value("locked", false);
  if (locked) {
    if (a.locked_since < 0) a.locked_since = t;
    a.unlocked_since = -1;
  } else {
    a.locked_since = -1;
    if (a.unlocked_since < 0) a.unlocked_since = t;
    if (t - a.unlocked_since > 5) {
      a.auto_held = false;
      if (a.auto_recording && a.rec.recording()) a.rec.stop();
      a.auto_recording = false;
    }
  }
  if (a.s.auto_record && !a.auto_held && !a.rec.recording() && a.rec.error().empty() && locked &&
      t - a.locked_since > 1) {
    toggle_recording(a);
    a.auto_recording = true;
  }
}

// The picture as it is now, at its real shape, to a PNG beside the recordings (written on a thread of its own)
void screenshot(App &a) {
  std::vector<uint8_t> px;
  int w = 0, h = 0;
  {
    std::lock_guard<std::mutex> l(g_pic.m);
    if (now_s() - g_pic.last_s < 1) {
      px = g_pic.shown(), w = g_pic.w, h = g_pic.h;
      g_pic.osd.burn(px.data(), w, h);
    }
  }
  if (px.empty() || w < 2 || h < 2) {
    a.tell("No picture to save");
    return;
  }
  char name[64];
  const std::time_t now = std::time(nullptr);
  std::strftime(name, sizeof name, "fpvDESK-%Y-%m-%d-%H%M%S.png", std::localtime(&now));
  const std::string path = Recorder::folder() + "/" + name;
  a.tell(std::string("Saved ") + name);
  std::thread([px = std::move(px), w, h, wide = shown_wide(a), path] {
    const int oh = 720, ow = wide ? 1280 : 960;
    std::vector<uint8_t> out(size_t(ow) * oh * 3);
    for (int y = 0; y < oh; y++) {
      const float fy = std::max(0.f, (y + .5f) * h / oh - .5f);
      const int y0 = std::min(int(fy), h - 2);
      const float ty = std::min(1.f, fy - y0);
      for (int x = 0; x < ow; x++) {
        const float fx = std::max(0.f, (x + .5f) * w / ow - .5f);
        const int x0 = std::min(int(fx), w - 2);
        const float tx = std::min(1.f, fx - x0);
        const uint8_t *p = px.data() + (size_t(y0) * w + x0) * 4, *q = p + size_t(w) * 4;
        for (int c = 0; c < 3; c++)
          out[(size_t(y) * ow + x) * 3 + c] = uint8_t((p[c] * (1 - tx) + p[c + 4] * tx) * (1 - ty) +
                                                      (q[c] * (1 - tx) + q[c + 4] * tx) * ty + .5f);
      }
    }
    std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
    stbi_write_png_to_func([](void *ctx, void *d, int n) { static_cast<std::ofstream *>(ctx)->write(static_cast<char *>(d), n); },
                           &f, ow, oh, 3, out.data(), ow * 3);
    f.flush();
    if (f) KP_LOGI("screenshot: %s", path.c_str());
    else KP_LOGW("screenshot: could not write %s", path.c_str());
  }).detach();
}

void open_folder(const std::string &dir) {
#if defined(_WIN32)
  ShellExecuteA(nullptr, "open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
  if (std::system(("open \"" + dir + "\"").c_str()) != 0) KP_LOGW("could not open %s", dir.c_str());
#else
  if (std::system(("xdg-open \"" + dir + "\" &").c_str()) != 0) KP_LOGW("could not open %s", dir.c_str());
#endif
}

// Auto starts at 20 MS/s from now on: every start at 40 would cost this computer lost data and stops first
void remember_20(App &a, const char *why) {
  if (a.s.auto20 || !a.s.rate40 || a.s.rate_hold || a.s.hdzero) return;  // (HDZero is always at 40)
  KP_LOGI("radio: Auto will start at 20 MS/s from now on (%s)", why);
  a.s.auto20 = true;
  a.s.save();
}

// rewatch: start the watch again if a setting needs a retune to take effect
void apply_all(App &a, bool rewatch) {
  if (!a.radio) return;
  apply_picture(a);
  a.radio->set_diversity(a.light >= 2 ? kp::Diversity::Off : a.s.diversity == 1 ? kp::Diversity::Combine
                         : a.s.diversity == 2 ? kp::Diversity::Best
                                              : kp::Diversity::Off);
  a.radio->set_blind_spot_repair(a.s.blind_spot_repair);
  const bool auto_rate = a.s.rate40 && !a.s.rate_hold;
  bool changed = a.radio->set_watch_rate(!a.s.rate40 || a.light >= 3 || (auto_rate && a.start20) ? 2 : 1, !a.s.rate_hold);
  changed |= a.radio->set_gain(a.s.gain_auto ? -1.0 : double(a.s.gain_db));
  changed |= a.radio->set_offset_tuning(a.s.offset_tune);
  if (rewatch && changed && a.open() && a.status.value("mode", "") == "watch") watch_current(a, false);
}

// How much of the adapter's stream arrives: blocks lost, and the quarters missing from others, of the 4883 a second
// (at 40 MS/s) there are
void follow_usb(App &a, double t) {
  const double msps = a.status.value("watch_msps", 0.0);
  const double lost = a.status.value("stream_dropped", 0.0) + a.status.value("holed", 0.0) / 4;
  if (msps <= 0 || lost < a.usb_lost || t - a.usb_t > 5) {
    a.usb_clean = -1;
    a.usb_t = t;
    a.usb_lost = lost;
  } else if (t - a.usb_t >= 1) {
    const double now = 1 - (lost - a.usb_lost) / ((t - a.usb_t) * msps * 1e6 / 8192);
    a.usb_clean = float(std::clamp(a.usb_clean < 0 ? now : a.usb_clean * .5 + now * .5, 0.0, 1.0));
    a.usb_t = t;
    a.usb_lost = lost;
  }
}

// Pieces of the picture this computer threw away because it could not keep up: more than 25 a second for three
// seconds running, and the app does less (App::light). Never by itself back up, or the picture would tear again.
void follow_load(App &a, double t) {
  const bool watching = a.open() && a.status.value("mode", "") == "watch" && a.status.contains("video") && a.status["video"].value("locked", false);
  const double lost = a.status.value("dropped", 0.0) + a.status.value("decode_dropped", 0.0);
  if (!watching || lost < a.load_lost || t - a.load_t > 5) {
    a.load_bad = 0;
  } else if (t - a.load_t < 1) {
    return;
  } else {
    a.load_bad = (lost - a.load_lost) / (t - a.load_t) > 25 ? a.load_bad + 1 : 0;
  }
  a.load_t = t;
  a.load_lost = lost;
  // HDZero has no clean-ups to leave out and no slower rate: only the second antenna can go, and past that the
  // status line says that the computer is falling behind
  const bool hdz = a.status.value("kind", "") == "hdzero";
  if (a.load_bad < 3 || a.light >= (hdz ? 2 : 3) || t < a.load_hold) return;
  a.light = hdz ? 2 : a.light + 1;
  a.load_bad = 0;
  a.load_hold = t + 6;
  KP_LOGW("this computer is falling behind: doing less (step %d of 3)", a.light);
  apply_all(a, true);
}

// After a scan the radio watches what it found: take that as the chosen channel
void follow_radio(App &a) {
  const std::string mode = a.status.value("mode", "");
  if (a.scanning && mode == "watch") {
    a.scanning = false;
    const double mhz = a.status.value("watch_hz", 0.0) / 1e6;
    const bool hdz = a.status.value("kind", "") == "hdzero";
    g_analog = !hdz;
    if (hdz) g_too_strong = false;
    if (mhz > 0) {
      auto c = channel_at(mhz, a.s.band);
      a.s.channel_mhz = c ? c->mhz : int(std::lround(mhz));
      a.s.hdzero = hdz;
      if (c) {
        if (hdz) {
          if ((a.s.band == 'L') != (c->band == 'L')) a.s.band = c->band == 'L' ? 'L' : 'R';
        } else if (c->band != a.s.band) {
          // stay on the band if the channel is in it (F8 / R7), else move to the channel's
          bool in = false;
          for (const auto &x : analog_channels(a.s.band)) in |= x.mhz == c->mhz;
          if (!in) a.s.band = c->band;
        }
      }
      a.s.save();
    }
  } else if (a.scanning && mode != "scan" && mode != "watch") {
    a.scanning = false;
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Drawing helpers

const ImU32 kLive = IM_COL32(64, 200, 110, 255), kBusy = IM_COL32(240, 180, 40, 255),
            kWarn = IM_COL32(245, 130, 40, 255), kErr = IM_COL32(235, 70, 60, 255),
            kIdle = IM_COL32(150, 150, 160, 255);
// B2FPV red (#E03A2F): the selected segment / channel, the trace, the highlights
const ImVec4 kAccent = ImVec4(224 / 255.f, 58 / 255.f, 47 / 255.f, 1.f);
const ImU32 kRed = IM_COL32(224, 58, 47, 255);
// the fonts: Barlow Condensed for text, Bebas Neue for headings and the big words (load_fonts)
ImFont *g_head = nullptr, *g_big = nullptr, *g_bold = nullptr, *g_logo = nullptr;

// A row of buttons of which one is chosen; returns the index clicked, or -1
int segmented(const char *id, const std::vector<std::string> &items, int chosen, float width = -1) {
  ImGui::PushID(id);
  const float w = width > 0 ? width : ImGui::GetContentRegionAvail().x;
  const float sp = ImGui::GetStyle().ItemSpacing.x * 0.5f;
  const float bw = (w - sp * (items.size() - 1)) / items.size();
  int clicked = -1;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, ImGui::GetStyle().ItemSpacing.y));
  for (size_t i = 0; i < items.size(); i++) {
    if (i) ImGui::SameLine();
    const bool on = int(i) == chosen;
    if (on) {
      ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccent);
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
    }
    if (ImGui::Button(items[i].c_str(), ImVec2(bw, 0))) clicked = int(i);
    if (on) ImGui::PopStyleColor(3);
  }
  ImGui::PopStyleVar();
  ImGui::PopID();
  return clicked;
}

void section(const char *title) {
  ImGui::Dummy(ImVec2(0, 4));
  if (g_head) ImGui::PushFont(g_head);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.62f, 0.66f, 1));
  ImGui::TextUnformatted(title);
  ImGui::PopStyleColor();
  if (g_head) ImGui::PopFont();
  ImGui::Separator();
}

bool any_pilot_at(const App &a, int mhz, bool hdz) {
  if (!a.status.contains("pilots")) return false;
  for (const auto &p : a.status["pilots"])
    if ((p.value("kind", "") == "hdzero") == hdz && std::fabs(p.value("mhz", 0.0) - mhz) < 4) return true;
  return false;
}

// ---------------------------------------------------------------------------------------------------------------
// The status line: what is going on, in one line, with its colour

std::pair<std::string, ImU32> status_line(App &a) {
  const std::string said = a.said();
  switch (a.link.load()) {
    case Link::Searching:
      return {said.empty() ? "Plug in the Wi-Fi adapter (RTL8812BU) - a USB 3 port" : said, kIdle};
    case Link::Switching:
    case Link::Opening: return {said, kBusy};
    case Link::Failed: return {said, kErr};
    case Link::Open: break;
  }
  const json &st = a.status;
  if (!st.value("usb3", true))
    return {"The adapter is on USB 2: video needs USB 3 (try another port, cable or hub)", kWarn};
  const std::string mode = st.value("mode", "");
  char b[200];
  if (mode == "scan") {
    std::snprintf(b, sizeof b, "Scanning... step %d of %d", st.value("scan_step", 0), st.value("scan_steps", 0));
    return {b, kBusy};
  }
  if (mode == "sweep") {
    const auto [lo, hi] = view_span(a);
    std::snprintf(b, sizeof b, "Spectrum: sweeping %.0f-%.0f MHz", lo, hi);
    return {b, kBusy};
  }
  if (mode == "watch") {
    const double mhz = st.value("watch_hz", 0.0) / 1e6;
    const bool hdz = st.value("kind", "") == "hdzero";
    const std::string name = (hdz ? "HDZero " : "") + channel_name(mhz, a.s.band);
    const bool locked = st.contains("video") && st["video"].value("locked", false);
    if (g_too_strong) return {"Signal too strong: move the quad a few feet from the adapter, or lower its VTX power", kWarn};
    if (hdz && st.contains("hdz") && !st["hdz"].value("decoded", true))
      return {"This HDZero VTX sends " + st["hdz"].value("mode", "a mode") + ", which fpvDESK can't show: set it to 720p60", kWarn};
    if (hdz && a.usb_clean >= 0 && a.usb_clean < .97f) {
      std::snprintf(b, sizeof b, "HDZero needs a full-speed USB 3 port: %.0f %% of the data is lost here. Try another port",
                    (1 - a.usb_clean) * 100);
      return {b, kWarn};
    }
    if (a.load_bad >= 2) return {"This computer is falling behind: close other programs", kWarn};
    std::snprintf(b, sizeof b, "%s %s (%.0f MHz)",
                  weak_signal(st) ? "Weak signal on" : locked ? "Watching" : "No picture on", name.c_str(), mhz);
    return {b, locked ? kLive : kWarn};
  }
  return {"Ready: pick a channel or press Scan", kIdle};
}

// ---------------------------------------------------------------------------------------------------------------
// Tabs

// A round gauge of ticks, lit up to x (0..1), with its value and name inside
void gauge(ImDrawList *dl, ImVec2 c, float r, float x, ImU32 col, const char *value, const char *name) {
  constexpr int kTicks = 36;
  x = std::clamp(x, 0.f, 1.f);
  for (int i = 0; i < kTicks; i++) {
    const float a0 = float(-M_PI / 2 + 2 * M_PI * (i + .14) / kTicks), a1 = float(-M_PI / 2 + 2 * M_PI * (i + .86) / kTicks);
    const float ro = r, ri = r * .84f;
    dl->AddQuadFilled(ImVec2(c.x + ro * std::cos(a0), c.y + ro * std::sin(a0)), ImVec2(c.x + ro * std::cos(a1), c.y + ro * std::sin(a1)),
                      ImVec2(c.x + ri * std::cos(a1), c.y + ri * std::sin(a1)), ImVec2(c.x + ri * std::cos(a0), c.y + ri * std::sin(a0)),
                      float(i) < x * kTicks - .01f ? col : IM_COL32(52, 53, 60, 255));
  }
  ImFont *f = g_logo ? g_logo : ImGui::GetFont();
  const float fs = f->FontSize * ImGui::GetIO().FontGlobalScale;
  const ImVec2 v = f->CalcTextSizeA(fs, 1e4f, 0, value);
  dl->AddText(f, fs, ImVec2(c.x - v.x / 2, c.y - v.y * .78f), IM_COL32(245, 245, 245, 255), value);
  const float ns = ImGui::GetFontSize() * .8f;
  const ImVec2 w = ImGui::GetFont()->CalcTextSizeA(ns, 1e4f, 0, name);
  dl->AddText(ImGui::GetFont(), ns, ImVec2(c.x - w.x / 2, c.y + v.y * .25f), IM_COL32(150, 150, 160, 255), name);
}

void tab_channel(App &a) {
  section("System");
  const int sys = segmented("sys", {"Analog", "HDZero (beta)"}, a.s.hdzero ? 1 : 0);
  if (sys >= 0) set_system(a, sys == 1);
  if (a.s.hdzero) ImGui::TextWrapped("Beta: made on test signals, not yet with a real HDZero quad. Tell us how it goes!");

  section("Band");
  if (a.s.hdzero) {
    const int b = segmented("hband", {"Raceband", "Lowband"}, a.s.band == 'L' ? 1 : 0);
    if (b >= 0) {
      a.s.band = b == 1 ? 'L' : 'R';
      a.s.save();
    }
  } else {
    std::vector<std::string> names;
    int cur = 0;
    for (int i = 0; i < 6; i++) {
      names.push_back(std::string(1, kBands[i]));
      if (kBands[i] == a.s.band) cur = i;
    }
    const int b = segmented("aband", names, cur);
    if (b >= 0) {
      a.s.band = kBands[b];
      a.s.save();
    }
    ImGui::TextDisabled("%s", band_title(a.s.band));
  }

  section("Channel");
  const auto chans = a.s.hdzero ? hdz_channels(a.s.band) : analog_channels(a.s.band);
  const float w = ImGui::GetContentRegionAvail().x, sp = ImGui::GetStyle().ItemSpacing.x * 0.5f;
  const float bw = (w - sp * 3) / 4, bh = ImGui::GetFontSize() * 2.6f;
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
  for (size_t i = 0; i < chans.size(); i++) {
    const auto &c = chans[i];
    if (i % 4) ImGui::SameLine();
    const bool on = c.mhz == a.s.channel_mhz;
    if (on) {
      ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccent);
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
    }
    char label[48];
    std::snprintf(label, sizeof label, "%s\n%d##ch%zu", c.name().c_str(), c.mhz, i);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (ImGui::Button(label, ImVec2(bw, bh))) pick_channel(a, c.mhz, a.s.hdzero);
    if (on) ImGui::PopStyleColor(3);
    if (any_pilot_at(a, c.mhz, a.s.hdzero))  // the last scan found a transmitter here
      ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + bw - 8, p.y + 8), 4, kLive);
  }
  ImGui::PopStyleVar();

  ImGui::Dummy(ImVec2(0, 6));
  ImGui::BeginDisabled(!a.open() || a.status.value("mode", "") == "scan");
  if (ImGui::Button(a.status.value("mode", "") == "scan" ? "Scanning..." : "Scan for video  (S)",
                    ImVec2(-1, ImGui::GetFontSize() * 2.2f)))
    start_scan(a);
  ImGui::EndDisabled();
  ImGui::TextDisabled("Scan checks the analog channels, then HDZero.");

  section("Record");
  if (a.rec.recording()) {
    const int t = int(a.rec.seconds());
    char b[64];
    std::snprintf(b, sizeof b, "Stop recording  %d:%02d  (R)", t / 60, t % 60);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.88f, .23f, .18f, 1));
    if (ImGui::Button(b, ImVec2(-1, 0))) toggle_recording(a);
    ImGui::PopStyleColor();
  } else {
    if (ImGui::Button("Record the picture  (R)", ImVec2(-1, 0))) toggle_recording(a);
  }
  if (!a.rec.error().empty()) ImGui::TextColored(ImVec4(1, .45f, .35f, 1), "%s", a.rec.error().c_str());
  else if (!a.rec.file().empty() && !a.rec.recording())
    {
    const std::string f = a.rec.file();
    ImGui::TextDisabled("Saved %s", f.substr(f.find_last_of("/\\") + 1).c_str());
  }
  if (ImGui::Checkbox("Record by itself whenever there is a picture", &a.s.auto_record)) a.s.save();
  if (ImGui::Button("Screenshot  (P)")) screenshot(a);
  ImGui::SameLine();
  if (ImGui::Button("Open the recordings folder")) open_folder(Recorder::folder());

  if (a.open() && a.status.value("mode", "") == "watch" && !a.signal.history().empty()) {
    section("Signal");
    const auto &hist = a.signal.history();
    const float db = hist.back();
    const ImVec4 col = db >= SignalWatch::kGoodDb  ? ImVec4(.35f, .85f, .45f, 1)
                       : db >= SignalWatch::kLowDb ? ImVec4(1, .75f, .25f, 1)
                                                   : ImVec4(1, .45f, .35f, 1);
    char b[64];
    // three gauges, then the last half minute
    const json v = a.status.value("video", json::object());
    const double fps = v.value("fps", 0.0), rate = std::max(50.0, v.value("rate", 60.0));
    const float gw = ImGui::GetContentRegionAvail().x / 3;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float r = std::min(gw * .40f, ImGui::GetFontSize() * 3.f);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    const auto col3 = [](float x, float good, float ok) {
      return x >= good ? IM_COL32(236, 236, 230, 255) : x >= ok ? IM_COL32(250, 170, 60, 255) : IM_COL32(224, 58, 47, 255);
    };
    char n[16];
    std::snprintf(n, sizeof n, "%.0f dB", db);
    gauge(dl, ImVec2(at.x + gw * .5f, at.y + r), r, db / 45, col3(db, SignalWatch::kGoodDb, SignalWatch::kLowDb), n, "SIGNAL");
    std::snprintf(n, sizeof n, "%.0f", fps);
    gauge(dl, ImVec2(at.x + gw * 1.5f, at.y + r), r, float(fps / rate), col3(float(fps / rate), .95f, .8f), n, "FPS");
    std::snprintf(n, sizeof n, a.usb_clean < 0 ? "-" : "%.0f%%", a.usb_clean * 100);
    gauge(dl, ImVec2(at.x + gw * 2.5f, at.y + r), r, a.usb_clean, a.usb_clean < 0 ? IM_COL32(236, 236, 230, 255) : col3(a.usb_clean, .95f, .85f), n, "USB DATA");
    ImGui::Dummy(ImVec2(0, r * 2 + 4));
    std::snprintf(b, sizeof b, "Signal, last 30 s");
    ImGui::PushStyleColor(ImGuiCol_PlotLines, col);
    ImGui::PlotLines("##signal", hist.data(), int(hist.size()), 0, b, 0.f, 40.f, ImVec2(-1, ImGui::GetFontSize() * 2.6f));
    ImGui::PopStyleColor();
  }

  if (a.status.contains("pilots") && !a.status["pilots"].empty()) {
    section("Found by the last scan (click to watch)");
    if (ImGui::BeginTable("pilots", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("Channel");
      ImGui::TableSetupColumn("MHz");
      ImGui::TableSetupColumn("System");
      ImGui::TableSetupColumn("SNR");
      ImGui::TableHeadersRow();
      int i = 0;
      for (const auto &p : a.status["pilots"]) {
        const double mhz = p.value("mhz", 0.0);
        const bool hdz = p.value("kind", "") == "hdzero";
        std::string name = p.value("name", "");
        if (name.empty()) name = channel_name(mhz, a.s.band);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        char sel[64];
        std::snprintf(sel, sizeof sel, "%s##p%d", name.c_str(), i++);
        if (ImGui::Selectable(sel, false, ImGuiSelectableFlags_SpanAllColumns)) {
          auto c = channel_at(mhz, a.s.band);
          if (c) a.s.band = hdz ? (c->band == 'L' ? 'L' : 'R') : c->band;
          pick_channel(a, c ? c->mhz : int(std::lround(mhz)), hdz);
        }
        ImGui::TableNextColumn();
        ImGui::Text("%.0f", mhz);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(hdz ? "HDZero" : p.value("std", "Analog").c_str());
        ImGui::TableNextColumn();
        ImGui::Text("%.0f dB", p.value("snr", 0.0));
      }
      ImGui::EndTable();
    }
  }
}

// The colour of a channel's air
ImU32 air_colour(Air x) {
  return x == Air::Clear ? IM_COL32(70, 200, 110, 255)
         : x == Air::Some ? IM_COL32(240, 180, 60, 255)
         : x == Air::Busy ? IM_COL32(224, 58, 47, 255)
                          : IM_COL32(90, 90, 100, 255);
}

bool is_hdzero(const json &signal) { return signal.value("kind", "").rfind("hdzero", 0) == 0; }

// The channels fpvDESK suggests from: Raceband, or all of the 5.8 GHz bands; not E4, E7 and E8, at and past the band's
// edges, which many places do not allow.
std::vector<PlanChannel> plan_channels(const App &a, bool raceband) {
  std::vector<PlanChannel> v;
  for (char b : kBands) {
    if (a.s.band == 'L' ? b != 'L' : b == 'L' || (raceband && b != 'R')) continue;
    for (const auto &c : analog_channels(b))
      if (!(b == 'E' && (c.n == 4 || c.n >= 7))) v.push_back({c.name(), c.mhz, a.sp_log.busy_db(c.mhz)});
  }
  return v;
}

void watch_from_spectrum(App &a, double mhz, bool hdz) {
  auto ch = channel_at(mhz, a.s.band);
  if (hdz) {  // on one of its own channels: the nearest to the block's middle
    double bd = 8;
    ch.reset();
    for (char b : {'R', 'L'})
      for (const auto &c : hdz_channels(b))
        if (std::fabs(c.mhz - mhz) < bd) bd = std::fabs(c.mhz - mhz), ch = c, a.s.band = b;
  } else if (ch) {
    a.s.band = ch->band;
  }
  pick_channel(a, ch ? ch->mhz : int(std::lround(mhz)), hdz);
  a.go(App::TabChannel);
}

void tab_spectrum(App &a) {
  section("Channels marked");
  if (a.s.marks == SpecMarks::Hdz) a.s.marks = SpecMarks::Analog;
  const int m = segmented("marks", {"Analog", "DJI"}, int(a.s.marks) == int(SpecMarks::Dji) ? 1 : 0);
  if (m >= 0) {
    a.s.marks = m ? SpecMarks::Dji : SpecMarks::Analog;
    a.s.save();
  }
  if (a.s.marks == SpecMarks::Dji) {
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##dji", &a.s.dji_model, kDjiModels, 3)) a.s.save();
  } else {
    const char before = a.s.band;
    std::vector<std::string> names;
    int cur = 0;
    for (int i = 0; i < 6; i++) {
      names.push_back(std::string(1, kBands[i]));
      if (kBands[i] == a.s.band) cur = i;
    }
    const int b = segmented("saband", names, cur);
    if (b >= 0) a.s.band = kBands[b];
    if ((before == 'L') != (a.s.band == 'L')) {  // another span
      a.zoom_lo = a.zoom_hi = 0;
      start_sweep(a);
    }
    if (before != a.s.band) a.s.save();
  }

  section("On the air now");
  const json &sp = a.spectrum;
  int shown = 0;
  if (sp.contains("carriers"))
    for (const auto &c : sp["carriers"]) {
      const std::string kind = c.value("kind", "");
      if (!kind.empty() && kind != "analog") continue;
      const double mhz = c.value("mhz", 0.0);
      ImGui::PushID(shown++);
      if (ImGui::SmallButton("Watch")) watch_from_spectrum(a, mhz, false);
      ImGui::SameLine();
      ImGui::Text("%s  %.0f MHz  %.0f dB", channel_name(mhz, a.s.band).c_str(), mhz, c.value("snr", 0.0));
      ImGui::PopID();
    }
  if (sp.contains("signals"))
    for (const auto &s : sp["signals"]) {
      if (is_hdzero(s)) {
        const double mhz = (s.value("lo_mhz", 0.0) + s.value("hi_mhz", 0.0)) / 2;
        ImGui::PushID(shown++);
        if (ImGui::SmallButton("Watch")) watch_from_spectrum(a, mhz, true);
        ImGui::SameLine();
        ImGui::Text("%s  %s", s.value("label", "HDZero").c_str(), channel_name(mhz, 'R').c_str());
        ImGui::PopID();
        continue;
      }
      ImGui::BulletText("%s  %.0f-%.0f MHz%s", s.value("label", "?").c_str(), s.value("lo_mhz", 0.0),
                        s.value("hi_mhz", 0.0), s.value("active", true) ? "" : "  (idle)");
      shown++;
    }
  if (!shown) ImGui::TextDisabled("Nothing found yet.");

  section("Which channel is free?");
  const auto best = quietest(plan_channels(a, a.s.band != 'L' && a.s.band == 'R'), a.sp_log);
  if (best.empty()) {
    ImGui::TextDisabled("Looking at the band...");
  } else {
    for (size_t i = 0; i < best.size() && i < 3; i++) {
      const Air air = air_of(best[i].busy);
      ImGui::PushStyleColor(ImGuiCol_Text, air_colour(air));
      ImGui::Text("%s  %d MHz  %s", best[i].name.c_str(), best[i].mhz,
                  air == Air::Clear ? "clear" : air == Air::Some ? "some noise" : "busy");
      ImGui::PopStyleColor();
    }
    if (a.zoom_hi > 0) ImGui::TextWrapped("Zoomed in: only the part you see is being updated.");
  }

  section("Flying together");
  const int g = segmented("group", {"2", "3", "4", "5", "6"}, a.s.sp_group - 2);
  if (g >= 0) a.s.sp_group = g + 2, a.s.save();
  if (a.s.band != 'L' && ImGui::Checkbox("Raceband only", &a.s.sp_raceband)) a.s.save();
  const double t = now_s();
  if (t - a.plan_t > 1 || g >= 0 || a.plan_key != a.s.sp_group * 4 + a.s.sp_raceband * 2 + (a.s.band == 'L')) {
    a.plan_t = t;
    a.plan_key = a.s.sp_group * 4 + a.s.sp_raceband * 2 + (a.s.band == 'L');
    // a plan stays as long as it is as good: it must not hop about with the noise
    Plan p = plan_group(plan_channels(a, a.s.sp_raceband), a.s.sp_group);
    bool keep = int(a.plan.channels.size()) == a.s.sp_group && a.plan_kept == a.plan_key && !p.channels.empty();
    for (const auto &c : a.plan.channels) keep &= air_of(a.sp_log.busy_db(c.mhz)) == Air::Clear;
    if (!keep) a.plan = p, a.plan_kept = a.plan_key;
  }
  if (a.plan.channels.empty()) {
    ImGui::TextDisabled("Looking at the band...");
  } else {
    for (size_t i = 0; i < a.plan.channels.size(); i++)
      ImGui::Text("Pilot %d:  %s  %d MHz", int(i) + 1, a.plan.channels[i].name.c_str(), a.plan.channels[i].mhz);
    ImGui::TextDisabled("%d MHz apart or more.", a.plan.spacing);
    if (a.plan.on_busy) ImGui::TextColored(ImVec4(1, .6f, .2f, 1), "No fully free set: one of these is in use.");
    else if (a.plan.imd < 5 && a.plan.channels.size() > 2)
      ImGui::TextWrapped("Evenly spaced channels can bleed into each other. Untick Raceband only for a better set.");
  }
  ImGui::TextDisabled("Turn your own quads off first.");

  section("View");
  bool changed = false;
  const int st = segmented("spstyle", {"Bars", "Line"}, a.s.sp_bars ? 0 : 1);
  if (st >= 0) a.s.sp_bars = st == 0, changed = true;
  changed |= ImGui::Checkbox("Waterfall", &a.s.sp_waterfall);
  ImGui::SameLine();
  changed |= ImGui::Checkbox("Peak hold", &a.s.sp_peak);
  ImGui::SameLine();
  if (ImGui::SmallButton("Clear##peaks")) a.sp_log.clear_peaks();
  if (changed) a.s.save();
  ImGui::Checkbox("Freeze  (Space)", &a.sp_frozen);
  if (a.zoom_hi > 0) {
    ImGui::SameLine();
    if (ImGui::SmallButton("Show the whole band")) a.zoom_lo = a.zoom_hi = 0;
  }
  ImGui::TextDisabled("Scroll on the graph to zoom, drag to move.");
}

void tab_picture(App &a) {
  bool changed = false;
  section("Shape");
  const int sh = segmented("aspect", {"4:3", "16:9"}, a.s.wide ? 1 : 0);
  if (sh >= 0) {
    a.s.wide = sh == 1;
    changed = true;
  }
  ImGui::TextDisabled("An analog camera's shape. HDZero's comes from its VTX.");
  section("Scaling");
  const int f = segmented("fit", {"Fit", "Stretch", "Crop"}, int(a.s.fit));
  if (f >= 0) {
    a.s.fit = Fit(f);
    changed = true;
  }
  ImGui::SetNextItemWidth(-1);
  float pct = a.s.scale * 100;
  if (ImGui::SliderFloat("##size", &pct, 50, 150, "Size %.0f %%")) {
    a.s.scale = pct / 100;
    changed = true;
  }
  section("Analog picture");
  bool pic = false;
  pic |= ImGui::Checkbox("Comb filter (sharper, no colour fringes)", &a.s.comb);
  pic |= ImGui::Checkbox("Smooth lines (no stair-steps or shimmer)", &a.s.smooth_lines);
  pic |= ImGui::Checkbox("Low latency (draw each field as it decodes)", &a.s.low_latency);
  pic |= ImGui::Checkbox("Hold torn lines (no tear lines from interference)", &a.s.hold_torn);
  if (a.light > 0) {
    ImGui::TextWrapped("Lighter picture on: this computer was falling behind, so %s.",
                       a.light == 1   ? "the picture clean-ups are off"
                       : a.light == 2 ? "the picture clean-ups and the second antenna are off"
                                      : "the clean-ups and the second antenna are off, at half the data rate");
    if (ImGui::SmallButton("Try full quality again")) {
      a.light = 0;
      apply_all(a, true);
    }
  }
  pic |= ImGui::Checkbox("Noise filter (less speckle and grain)", &a.s.noise_filter);
  pic |= ImGui::Checkbox("Auto levels (black and white from the camera)", &a.s.auto_levels);
  pic |= ImGui::Checkbox("Sharp OSD (crisp OSD text, no rainbow edges)", &a.s.sharp_osd);
  pic |= ImGui::Checkbox("Extra smoothing (calms the still parts)", &a.s.hd);
  section("HDZero");
  pic |= ImGui::Checkbox("Show the flight controller's OSD  (O)", &a.s.osd);
  section("Brightness and colour");
  bool adj = false;
  const auto slider = [&](const char *id, float *v, float lo, float hi, float zero, const char *name) {
    float pct = (*v - zero) * 100;
    ImGui::SetNextItemWidth(-1);
    char f[48];
    std::snprintf(f, sizeof f, "%s %%+.0f", name);
    if (ImGui::SliderFloat(id, &pct, (lo - zero) * 100, (hi - zero) * 100, f)) {
      *v = zero + pct / 100;
      adj = true;
    }
  };
  slider("##bri", &a.s.brightness, -.5f, .5f, 0, "Brightness");
  slider("##con", &a.s.contrast, .5f, 2.f, 1, "Contrast");
  slider("##sat", &a.s.saturation, 0.f, 2.f, 1, "Colour");
  adj |= ImGui::Checkbox("Black and white", &a.s.mono);
  ImGui::SameLine();
  if (ImGui::SmallButton("Reset##adjust")) {
    a.s.brightness = 0, a.s.contrast = a.s.saturation = 1, a.s.mono = false;
    adj = true;
  }
  if (adj) {
    apply_adjust(a);
    changed = true;
  }
  section("Overlay");
  changed |= ImGui::Checkbox("Status pill over the picture  (I)", &a.s.stats);
  changed |= ImGui::Checkbox("Low signal alarm (warning and beep)", &a.s.alarm);
  section("OBS and streaming");
  bool feed = false;
  feed |= ImGui::Checkbox("Send the picture to OBS", &a.s.obs);
  if (a.s.obs) feed |= ImGui::Checkbox("Let other computers on the network see it", &a.s.obs_lan);
  if (feed) {
    apply_feed(a);
    changed = true;
  }
  if (a.s.obs) {
    if (a.feed.running()) {
      const std::string url = "http://127.0.0.1:" + std::to_string(a.feed.port()) + "/";
      ImGui::Text("%s", url.c_str());
      ImGui::SameLine();
      if (ImGui::SmallButton("Copy##feed")) ImGui::SetClipboardText(url.c_str());
      if (a.s.obs_lan) {
        const std::string lan = a.feed.lan_url();
        if (!lan.empty()) {
          ImGui::Text("%s", lan.c_str());
          ImGui::SameLine();
          if (ImGui::SmallButton("Copy##lan")) ImGui::SetClipboardText(lan.c_str());
        }
      }
      ImGui::TextWrapped("In OBS: + > Browser, paste the address, size 640 x 480 (4:3) or 854 x 480 (16:9).");
      if (a.feed.clients() > 0) ImGui::TextColored(ImVec4(.35f, .85f, .45f, 1), "Sending to %d viewer%s", a.feed.clients(),
                                                   a.feed.clients() == 1 ? "" : "s");
    } else {
      ImGui::TextColored(ImVec4(1, .45f, .35f, 1), "Not running: %s", a.feed_error.c_str());
    }
  }
  g_sharp_osd = a.s.sharp_osd && a.light < 1;
  g_hd = a.s.hd && a.light < 1;
  if (pic && a.radio) apply_picture(a);
  if (changed || pic) a.s.save();
}

void tab_radio(App &a) {
  bool changed = false;
  section("Gain");
  changed |= ImGui::Checkbox("Automatic", &a.s.gain_auto);
  ImGui::BeginDisabled(a.s.gain_auto);
  ImGui::SetNextItemWidth(-1);
  if (ImGui::SliderFloat("##gain", &a.s.gain_db, 0, 45, "%.0f dB")) changed = true;
  ImGui::EndDisabled();
  if (a.status.contains("gain_db")) ImGui::TextDisabled("Now: %.0f dB", a.status.value("gain_db", 0.0));

  section("Antennas (both of the adapter's)");
  const int d = segmented("div", {"One (A)", "Best of two", "Combine"},
                          a.s.diversity == 0 ? 0 : a.s.diversity == 2 ? 1 : 2);
  if (d >= 0) {
    a.s.diversity = d == 0 ? 0 : d == 1 ? 2 : 1;
    changed = true;
  }

  section("Analog tuning");
  changed |= ImGui::Checkbox("Off-centre tuning (no stripes from the chip's DC point)", &a.s.offset_tune);
  changed |= ImGui::Checkbox("Blind spot repair", &a.s.blind_spot_repair);
  const int r = segmented("rate", {"Auto", "40 MS/s", "20 MS/s"}, !a.s.rate40 ? 2 : a.s.rate_hold ? 1 : 0);
  if (a.s.auto20 && a.s.rate40 && !a.s.rate_hold)
    ImGui::TextWrapped("Auto: 20, because this USB port couldn't keep up with 40. Click Auto to try 40 again.");
  else
    ImGui::TextDisabled("Auto: 40, down to 20 only if the USB port can't keep up.");
  if (r >= 0) {
    a.s.rate40 = r != 2;
    a.s.rate_hold = r == 1;
    const bool st20 = a.s.auto20 && r == 0;
    a.s.auto20 = a.start20 = false;  // chosen anew: try 40 again
    a.quick_stops = 0;
    if (a.radio && st20) a.radio->set_watch_rate(2, true);  // (so that 40 is a change, which clears the fallback)
    changed = true;
  }
  if (changed) {
    a.s.save();
    if (a.open()) apply_all(a, true);
  }

  section("Adapter");
  const json &st = a.status;
  ImGui::Text("%s", a.adapter_name.empty() ? "None" : a.adapter_name.c_str());
  if (a.open()) {
    ImGui::Text("Chip: %s   USB %s", st.value("chip", "?").c_str(), st.value("usb3", false) ? "3" : "2 (too slow)");
    ImGui::Text("Load: radio %.0f %%  decoder %.0f %%", st.value("dsp_load", 0.0) * 100,
                st.value("decode_load", 0.0) * 100);
    ImGui::Text("Dropped: %lld   restarts: %lld", (long long)st.value("dropped", 0LL),
                (long long)st.value("restarts", 0LL));
    ImGui::Text("Thrown away while drawing: %lld", (long long)st.value("decode_dropped", 0LL));
    if (st.value("fallback", false)) ImGui::TextColored(ImVec4(1, .6f, .2f, 1), "Fell back to 20 MS/s");
  }
#ifndef FPVDESK_SIMULATED
  if (a.adapters_seen > 1 || window_number() > 1) {
    section("More adapters");
    ImGui::TextWrapped("%d adapters plugged in. Each one gets its own fpvDESK window, with its own channel.",
                       a.adapters_seen.load());
    if (ImGui::Button("Open another receiver window")) open_another_window();
  }
#endif
  section("USB check");
  UsbCheck &chk = a.usb_check;
  if (chk.running()) {
    ImGui::ProgressBar(float(chk.progress(now_s())), ImVec2(-1, 0), "Checking... keep the quad powered");
    if (ImGui::Button("Cancel")) chk.cancel();
  } else {
    ImGui::BeginDisabled(!a.open());
    if (ImGui::Button("Check the USB (20 s)")) chk.start(now_s(), a.status);
    ImGui::EndDisabled();
    if (!chk.done()) ImGui::TextDisabled("Watch a channel, then run this to test the adapter and port.");
  }
  if (chk.done() && !chk.running()) {
    const ImVec4 col = chk.verdict() == UsbCheck::Verdict::Good   ? ImVec4(.35f, .85f, .45f, 1)
                       : chk.verdict() == UsbCheck::Verdict::Fair ? ImVec4(1, .75f, .25f, 1)
                                                                  : ImVec4(1, .45f, .35f, 1);
    ImGui::TextColored(col, "%s", chk.headline().c_str());
    ImGui::TextWrapped("%s", chk.advice().c_str());
    if (ImGui::Button("Copy report")) ImGui::SetClipboardText(chk.report().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("paste it in the B2FPV group if you need help");
  }
  ImGui::Dummy(ImVec2(0, 4));
  if (ImGui::Button("Open the log folder")) {
#if defined(_WIN32)
    ShellExecuteW(nullptr, L"open", fs::u8path(Settings::dir()).wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    if (std::system(("open \"" + Settings::dir() + "\"").c_str()) != 0) KP_LOGW("could not open the log folder");
#else
    if (std::system(("xdg-open \"" + Settings::dir() + "\" &").c_str()) != 0) KP_LOGW("could not open the log folder");
#endif
  }
  ImGui::Dummy(ImVec2(0, 8));
  ImGui::TextDisabled("fpvDESK " FPVDESK_VERSION " by B2FPV (Beginner to FPV)");
  ImGui::TextDisabled("The receiver is fpvDROID's (by Auburn)");
  ImGui::TextDisabled("github.com/beginnertofpv/b2fpv-fpvdesk  -  GPL-2.0");
}

// ---------------------------------------------------------------------------------------------------------------
// The big view: the picture, or the spectrum

struct Rect {
  ImVec2 a, b;
};

// osd: HDZero's OSD as a texture of its own (0: none), stretched over the whole picture
void draw_picture(App &a, uint64_t tex, uint64_t osd, int tw, int th, Rect area) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  dl->AddRectFilled(area.a, area.b, IM_COL32(0, 0, 0, 255));
  const float aw = area.b.x - area.a.x, ah = area.b.y - area.a.y;
  const bool have = tw > 0 && th > 0 && now_s() - g_pic.last_s < 1.0;
  if (have) {
    const float aspect = shown_wide(a) ? 16.f / 9 : 4.f / 3;
    float w, h;
    if (a.s.fit == Fit::Stretch) {
      w = aw;
      h = ah;
    } else if ((aw / ah > aspect) == (a.s.fit == Fit::Fit)) {
      h = ah;
      w = h * aspect;
    } else {
      w = aw;
      h = w / aspect;
    }
    w *= a.s.scale;
    h *= a.s.scale;
    const ImVec2 c((area.a.x + area.b.x) / 2, (area.a.y + area.b.y) / 2);
    dl->PushClipRect(area.a, area.b, true);
    dl->AddImage((ImTextureID)tex, ImVec2(c.x - w / 2, c.y - h / 2), ImVec2(c.x + w / 2, c.y + h / 2));
    if (osd) dl->AddImage((ImTextureID)osd, ImVec2(c.x - w / 2, c.y - h / 2), ImVec2(c.x + w / 2, c.y + h / 2));
    dl->PopClipRect();
  } else {
    const char *msg = a.link == Link::Open ? (a.status.value("mode", "") == "scan" ? "Scanning..."
                                              : weak_signal(a.status)                ? "Weak signal"
                                                                                     : "No signal")
                                           : "No adapter";
    if (a.link == Link::Opening || a.link == Link::Switching) msg = "Starting...";
    ImFont *f = g_big ? g_big : ImGui::GetFont();
    const float big = f->FontSize * ImGui::GetIO().FontGlobalScale;
    std::string up = msg;
    for (auto &ch : up) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    const ImVec2 ts = f->CalcTextSizeA(big, FLT_MAX, 0, up.c_str());
    const ImVec2 at((area.a.x + area.b.x - ts.x) / 2, (area.a.y + area.b.y - ts.y) / 2);
    dl->AddText(f, big, at, IM_COL32(110, 110, 118, 255), up.c_str());
    // B2FPV under it
    if (g_head) {
      const float hs = g_head->FontSize * ImGui::GetIO().FontGlobalScale;
      const ImVec2 bs = g_head->CalcTextSizeA(hs, FLT_MAX, 0, "B2FPV  fpvDESK");
      dl->AddText(g_head, hs, ImVec2((area.a.x + area.b.x - bs.x) / 2, at.y + ts.y + 8), IM_COL32(224, 58, 47, 160),
                  "B2FPV  fpvDESK");
    }
  }

  // the status pill: channel, frequency, SNR, frame rate
  if (a.s.stats && a.open() && a.status.value("mode", "") == "watch") {
    const json &st = a.status;
    const double mhz = st.value("watch_hz", 0.0) / 1e6;
    const bool hdz = st.value("kind", "") == "hdzero";
    const json v = st.contains("video") ? st["video"] : json::object();
    const bool locked = v.value("locked", false);
    char line[200];
    std::string fmt = hdz ? st.contains("hdz") ? st["hdz"].value("mode", "") : "" : v.value("std", "");
    std::snprintf(line, sizeof line, "%s%s  %.0f MHz   SNR %.0f dB   %.0f fps   %s%s", hdz ? "HDZero " : "",
                  channel_name(mhz, a.s.band).c_str(), mhz, st.value("snr_db", 0.0), v.value("fps", 0.0),
                  weak_signal(st) ? "weak signal" : locked ? fmt.c_str() : "no lock", g_too_strong ? "   TOO STRONG: move the quad back" : "");
    const ImVec2 ts = ImGui::CalcTextSize(line);
    const ImVec2 p(area.a.x + 14, area.a.y + 14);
    dl->AddRectFilled(p, ImVec2(p.x + ts.x + 34, p.y + ts.y + 12), IM_COL32(0, 0, 0, 170), 100);
    dl->AddCircleFilled(ImVec2(p.x + 13, p.y + 6 + ts.y / 2), 5, locked && !g_too_strong ? kLive : kWarn);
    dl->AddText(ImVec2(p.x + 24, p.y + 6), IM_COL32(235, 235, 235, 255), line);
  }
  if (a.s.alarm && a.signal.low() && a.status.value("mode", "") == "watch" && std::fmod(now_s(), 1.0) < 0.65) {
    ImFont *f = g_big ? g_big : ImGui::GetFont();
    const float big = f->FontSize * ImGui::GetIO().FontGlobalScale;
    const ImVec2 ts = f->CalcTextSizeA(big, FLT_MAX, 0, "LOW SIGNAL");
    const ImVec2 p((area.a.x + area.b.x - ts.x) / 2, area.a.y + ah * .14f);
    dl->AddRectFilled(ImVec2(p.x - 18, p.y - 4), ImVec2(p.x + ts.x + 18, p.y + ts.y + 4), IM_COL32(200, 40, 30, 220), 6);
    dl->AddText(f, big, p, IM_COL32(255, 255, 255, 255), "LOW SIGNAL");
  }
  if (now_s() < a.note_until) {
    const ImVec2 ts = ImGui::CalcTextSize(a.note.c_str());
    const ImVec2 p((area.a.x + area.b.x - ts.x) / 2, area.b.y - ts.y - 40);
    dl->AddRectFilled(ImVec2(p.x - 14, p.y - 6), ImVec2(p.x + ts.x + 14, p.y + ts.y + 6), IM_COL32(0, 0, 0, 180), 100);
    dl->AddText(p, IM_COL32(235, 235, 235, 255), a.note.c_str());
  }
  if (a.rec.recording()) {  // REC and the time, top right
    const int t = int(a.rec.seconds());
    char rec[32];
    std::snprintf(rec, sizeof rec, "REC %d:%02d", t / 60, t % 60);
    const ImVec2 ts = ImGui::CalcTextSize(rec);
    const ImVec2 p(area.b.x - ts.x - 48, area.a.y + 14);
    dl->AddRectFilled(p, ImVec2(p.x + ts.x + 34, p.y + ts.y + 12), IM_COL32(0, 0, 0, 170), 100);
    if (std::fmod(now_s(), 1.0) < 0.6) dl->AddCircleFilled(ImVec2(p.x + 13, p.y + 6 + ts.y / 2), 5, IM_COL32(230, 50, 40, 255));
    dl->AddText(ImVec2(p.x + 24, p.y + 6), IM_COL32(235, 235, 235, 255), rec);
  }
}

// The next channel of the band, chosen but not watched: the sweep goes on
void spectrum_step(App &a, int dir) {
  const auto c = analog_channels(a.s.band);
  int i = -1;
  for (size_t k = 0; k < c.size(); k++)
    if (c[k].mhz == a.s.channel_mhz) i = int(k);
  a.s.channel_mhz = c[i < 0 ? 0 : (i + dir + int(c.size())) % int(c.size())].mhz;
  a.s.hdzero = false;
  if (a.spectrum.contains("signals"))  // an HDZero VTX heard there: WATCH is for it
    for (const auto &s : a.spectrum["signals"])
      a.s.hdzero |= is_hdzero(s) && std::fabs((s.value("lo_mhz", 0.0) + s.value("hi_mhz", 0.0)) / 2 - a.s.channel_mhz) < 8;
  a.s.save();
}

// The waterfall's colours: black, B2FPV red, orange, white
void heat(float x, uint8_t *p) {
  static const float at[] = {0, .15f, .45f, .75f, 1};
  static const uint8_t c[][3] = {{14, 15, 20}, {40, 16, 26}, {190, 40, 36}, {250, 160, 50}, {255, 250, 230}};
  x = std::clamp(x, 0.f, 1.f);
  int i = 0;
  while (i < 3 && x > at[i + 1]) i++;
  const float k = (x - at[i]) / (at[i + 1] - at[i]);
  for (int n = 0; n < 3; n++) p[n] = uint8_t(c[i][n] + (c[i + 1][n] - c[i][n]) * k);
  p[3] = 255;
}

void draw_spectrum(App &a, Rect area) {
  ImDrawList *dl = ImGui::GetBackgroundDrawList();
  dl->AddRectFilled(area.a, area.b, IM_COL32(14, 15, 20, 255));
  const json &sp = a.spectrum;
  const SpectrumLog &log = a.sp_log;
  const auto [lo, hi] = view_span(a);
  const float pad = 40;
  const Rect all{ImVec2(area.a.x + pad + 10, area.a.y + 112), ImVec2(area.b.x - pad, area.b.y - 34)};
  const float under = 62;  // the channel marks and the frequencies, between the trace and the waterfall
  Rect g = all;
  g.b.y = a.s.sp_waterfall ? all.a.y + (all.b.y - all.a.y - under) * .55f : all.b.y - under + 14;
  const Rect wf{ImVec2(g.a.x, g.b.y + under), all.b};
  const float gw = g.b.x - g.a.x, gh = g.b.y - g.a.y;
  if (gw < 50 || gh < 50) return;
  auto X = [&](double mhz) { return float(g.a.x + (mhz - lo) / (hi - lo) * gw); };

  const double first = log.first_mhz(), bin = log.bin_mhz();
  float top = 30;
  for (float v : a.s.sp_peak ? log.peak() : log.now())
    if (!std::isnan(v)) top = std::max(top, v + 5);
  top = std::ceil(top / 10) * 10;
  auto Y = [&](double d) { return float(g.b.y - std::clamp(d, 0.0, double(top)) / top * gh); };

  // grid
  for (int d = 0; d <= top; d += 10) {
    dl->AddLine(ImVec2(g.a.x, Y(d)), ImVec2(g.b.x, Y(d)), IM_COL32(255, 255, 255, 18));
    char t[16];
    std::snprintf(t, sizeof t, "%d", d);
    dl->AddText(ImVec2(g.a.x - 28, Y(d) - 7), IM_COL32(140, 140, 150, 255), t);
  }
  dl->AddText(ImVec2(g.a.x - 40, g.a.y - 26), IM_COL32(140, 140, 150, 255), "dB over noise");
  const int every = hi - lo > 160 ? 50 : hi - lo > 70 ? 20 : 10;
  for (int f = int(std::ceil(lo / every) * every); f <= hi; f += every) {
    dl->AddLine(ImVec2(X(f), g.a.y), ImVec2(X(f), g.b.y), IM_COL32(255, 255, 255, 14));
    char t[16];
    std::snprintf(t, sizeof t, "%d", f);
    dl->AddText(ImVec2(X(f) - 14, g.b.y + 34), IM_COL32(140, 140, 150, 255), t);
  }

  dl->PushClipRect(ImVec2(g.a.x, all.a.y), ImVec2(g.b.x, all.b.y), true);
  // what the sweeps recognised: shaded spans
  if (sp.contains("signals"))
    for (const auto &s : sp["signals"]) {
      const std::string kind = s.value("kind", "");
      const ImU32 col = kind == "wifi" ? IM_COL32(90, 140, 255, 40)
                        : kind == "dji" ? IM_COL32(200, 90, 255, 45)
                        : kind.rfind("hdzero", 0) == 0 ? IM_COL32(60, 220, 200, 45)
                                                        : IM_COL32(255, 255, 255, 30);
      const float x0 = std::max(g.a.x, X(s.value("lo_mhz", 0.0))), x1 = std::min(g.b.x, X(s.value("hi_mhz", 0.0)));
      if (x1 <= x0) continue;
      dl->AddRectFilled(ImVec2(x0, g.a.y), ImVec2(x1, g.b.y), col);
      dl->AddText(ImVec2(x0 + 3, g.a.y + 3), IM_COL32(220, 220, 230, 200), s.value("label", "").c_str());
    }

  // the sweep's step under way
  const double at = sp.value("at_mhz", 0.0), atw = sp.value("at_width_mhz", 0.0);
  if (at > 0 && !a.sp_frozen)
    dl->AddRectFilled(ImVec2(std::max(g.a.x, X(at - atw / 2)), g.b.y - 4),
                      ImVec2(std::min(g.b.x, X(at + atw / 2)), g.b.y), IM_COL32(224, 58, 47, 220));

  const bool dji = a.s.marks == SpecMarks::Dji;
  // the traces: the peaks held behind, now in front
  std::vector<ImVec2> pts;
  auto trace = [&](const std::vector<float> &v, ImU32 line, ImU32 fill, float thick) {
    auto flush = [&] {
      if (pts.size() >= 2) {
        if (fill)
          for (size_t i = 1; i < pts.size(); i++) {
            ImVec2 q[4] = {pts[i - 1], pts[i], ImVec2(pts[i].x, g.b.y), ImVec2(pts[i - 1].x, g.b.y)};
            dl->AddConvexPolyFilled(q, 4, fill);
          }
        dl->AddPolyline(pts.data(), int(pts.size()), line, 0, thick);
      }
      pts.clear();
    };
    for (size_t i = 0; i < v.size(); i++) {
      const double f = first + double(i) * bin;
      if (std::isnan(v[i]) || f < lo - bin || f > hi + bin) flush();
      else pts.push_back(ImVec2(X(f), Y(v[i])));
    }
    flush();
  };
  if (a.s.sp_bars && log.bins()) {
    // LED columns: the channel chosen in red, the rest in white; the peak held as one dim light
    const float cw = std::max(8.f, gw / 90), seg = 7;
    for (float x = g.a.x; x + cw <= g.b.x + .5f; x += cw) {
      const double f0 = lo + (x - g.a.x) / gw * (hi - lo), f1 = f0 + cw / gw * (hi - lo);
      float v = NAN, p = NAN;
      for (long i = std::max(0l, std::lround((f0 - first) / bin)); i < long(log.bins()) && first + i * bin <= std::max(f1, f0 + bin); i++) {
        const float n = log.now()[size_t(i)], m = log.peak()[size_t(i)];
        if (!std::isnan(n) && !(v >= n)) v = n;
        if (!std::isnan(m) && !(p >= m)) p = m;
      }
      if (std::isnan(v)) continue;
      const bool mine = !dji && std::fabs((f0 + f1) / 2 - a.s.channel_mhz) <= 9;
      const int lit = std::max(1, int((g.b.y - Y(v)) / seg)), held = int((g.b.y - Y(p)) / seg);
      const auto led = [&](int k, ImU32 c) {
        dl->AddRectFilled(ImVec2(x + 1, g.b.y - (k + 1) * seg + 2), ImVec2(x + cw - 1, g.b.y - k * seg), c);
      };
      for (int k = 0; k < lit; k++) led(k, mine ? IM_COL32(236, 66, 52, 255) : IM_COL32(214, 214, 208, 255));
      if (a.s.sp_peak && held > lit) led(held - 1, mine ? IM_COL32(236, 66, 52, 130) : IM_COL32(214, 214, 208, 90));
    }
  } else {
    if (a.s.sp_peak) trace(log.peak(), IM_COL32(240, 200, 90, 170), 0, 1.2f);
    trace(log.now(), IM_COL32(240, 80, 66, 255), IM_COL32(224, 58, 47, 55), 1.6f);
  }
  if (!log.bins()) {
    const char *t = a.open() ? "Sweeping..." : "No adapter";
    dl->AddText(ImVec2(g.a.x + gw / 2 - 30, g.a.y + gh / 2), IM_COL32(150, 150, 160, 255), t);
  }

  // the channel plan's marks; an analog channel's bar says how free it is
  std::vector<Marker> marks;
  if (dji)
    marks = dji_plan(a.s.dji_model);
  else
    for (const auto &c : analog_channels(a.s.band)) marks.push_back({c.name(), double(c.mhz)});
  for (const auto &m : marks) {
    if (m.mhz < lo || m.mhz > hi) continue;
    if (dji) {
      dl->AddLine(ImVec2(X(m.mhz), g.b.y), ImVec2(X(m.mhz), g.b.y + 8), IM_COL32(200, 200, 210, 255), 1.5f);
    } else {
      dl->AddRectFilled(ImVec2(X(m.mhz - 8), g.b.y + 4), ImVec2(X(m.mhz + 8), g.b.y + 9),
                        air_colour(air_of(log.busy_db(m.mhz))), 2);
    }
    const ImVec2 ts = ImGui::CalcTextSize(m.name.c_str());
    const bool mine = !dji && std::lround(m.mhz) == a.s.channel_mhz;
    dl->AddText(ImVec2(X(m.mhz) - ts.x / 2, g.b.y + 13), mine ? IM_COL32(236, 66, 52, 255) : IM_COL32(220, 220, 230, 255),
                m.name.c_str());
  }

  // carriers: dots
  struct Hit {
    double mhz;
    std::string kind;
  };
  std::vector<Hit> hits;
  if (sp.contains("carriers"))
    for (const auto &c : sp["carriers"]) {
      const double mhz = c.value("mhz", 0.0);
      if (mhz < lo || mhz > hi) continue;
      const std::string kind = c.value("kind", "");
      const bool watchable = kind.empty() || kind == "analog" || kind.rfind("hdzero", 0) == 0;
      const ImVec2 p(X(mhz), Y(c.value("snr", 0.0)));
      dl->AddCircleFilled(p, 4.5f, watchable ? kLive : kIdle);
      if (watchable) {
        const std::string n = channel_name(mhz, a.s.band);
        dl->AddText(ImVec2(p.x + 8, p.y - 16), IM_COL32(240, 240, 245, 255), n.c_str());
      }
      hits.push_back({mhz, kind});
    }

  if (sp.contains("signals"))  // an HDZero block without a carrier of its own in the list
    for (const auto &s : sp["signals"]) {
      const double mhz = (s.value("lo_mhz", 0.0) + s.value("hi_mhz", 0.0)) / 2;
      bool has = !is_hdzero(s) || mhz < lo || mhz > hi;
      for (const auto &h : hits) has |= std::fabs(h.mhz - mhz) < 10 && h.kind.rfind("hdzero", 0) == 0;
      if (!has) hits.push_back({mhz, "hdzero"});
    }

  // the waterfall: the last minute, now at the top
  if (a.s.sp_waterfall && log.rows() && log.bins()) {
    const int w = int(log.bins()), h = SpectrumLog::kRows;
    if (!a.wf_tex) a.wf_seen = ~0ull;
    if (a.wf_seen != log.version()) {
      a.wf_seen = log.version();
      std::vector<uint8_t> px(size_t(w) * h * 4, 0);
      for (int y = 0; y < log.rows(); y++)
        for (int x = 0; x < w; x++) {
          const float v = log.row(y)[size_t(x)];
          if (!std::isnan(v)) heat((v - 3) / 37, &px[(size_t(y) * w + x) * 4]);
        }
      gfx::upload(a.wf_tex, px.data(), w, h, false);
    }
    const double f0 = first - bin / 2, f1 = first + (w - .5) * bin;
    dl->AddImage((ImTextureID)a.wf_tex.id, ImVec2(X(f0), wf.a.y), ImVec2(X(f1), wf.b.y));
  }
  dl->PopClipRect();
  if (a.s.sp_waterfall)
    for (int s = 0; s <= 60; s += 20) {
      const float y = wf.a.y + (wf.b.y - wf.a.y) * float(s) / 60;
      char t[16];
      if (s) std::snprintf(t, sizeof t, "-%d s", s);
      else std::snprintf(t, sizeof t, "now");
      dl->AddText(ImVec2(area.a.x + 8, y - 7), IM_COL32(140, 140, 150, 255), t);
      dl->AddLine(ImVec2(g.a.x - 6, y), ImVec2(g.a.x, y), IM_COL32(140, 140, 150, 160));
    }

  // the pointer: what is there, a click to watch, the wheel to zoom, a drag to move
  const ImGuiIO &io = ImGui::GetIO();
  const ImVec2 mp = io.MousePos;
  const bool over = mp.x >= g.a.x && mp.x <= g.b.x && mp.y >= g.a.y && mp.y <= all.b.y && !io.WantCaptureMouse;
  if (!ImGui::IsMouseDown(0) && !ImGui::IsMouseReleased(0)) a.sp_drag = false;
  if (over && ImGui::IsMouseClicked(0)) a.sp_drag = true;
  if (over && io.MouseWheel != 0) {
    const double f = lo + (mp.x - g.a.x) / gw * (hi - lo), k = std::pow(.8, io.MouseWheel);
    set_zoom(a, f - (f - lo) * k, f + (hi - f) * k);
  } else if (a.sp_drag && a.zoom_hi > 0 && ImGui::IsMouseDragging(0, 4) && io.MouseDelta.x != 0) {
    const double d = -io.MouseDelta.x / gw * (hi - lo);
    set_zoom(a, lo + d, hi + d);
  }
  if (over) {
    const double mhz = lo + (mp.x - g.a.x) / gw * (hi - lo);
    dl->AddLine(ImVec2(mp.x, g.a.y), ImVec2(mp.x, all.b.y), IM_COL32(255, 255, 255, 60));
    const Hit *hit = nullptr;
    for (const auto &h : hits)
      if (std::fabs(h.mhz - mhz) < 6 && (!hit || std::fabs(h.mhz - mhz) < std::fabs(hit->mhz - mhz))) hit = &h;
    const bool hit_hdz = hit && hit->kind.rfind("hdzero", 0) == 0;
    const bool other = hit && !hit_hdz && !hit->kind.empty() && hit->kind != "analog";
    // the nearest channel of the band shown, and of any
    std::string t;
    char b[160];
    const float now = log.at(log.now(), mhz), peak = log.at(log.peak(), mhz);
    std::snprintf(b, sizeof b, "%.1f MHz", mhz);
    t = b;
    if (auto c = channel_at(mhz, a.s.band)) t += "  (" + c->name() + ")";
    if (!std::isnan(now)) {
      std::snprintf(b, sizeof b, "\n%.0f dB now, %.0f dB peak", std::max(0.f, now), std::max(0.f, peak));
      t += b;
    }
    if (hit) {
      const bool hdz = hit_hdz;
      std::snprintf(b, sizeof b, "\n%s %s, %.0f MHz: %s",
                    hdz ? "HDZero" : hit->kind == "dji" ? "DJI" : hit->kind == "wifi" ? "Wi-Fi" : other ? "Digital" : "Analog",
                    channel_name(hit->mhz, a.s.band).c_str(), hit->mhz, other ? "can't be watched" : "click to watch");
      t += b;
    }
    ImGui::SetTooltip("%s", t.c_str());
    if (a.sp_drag && ImGui::IsMouseReleased(0) && io.MouseDragMaxDistanceSqr[0] < 16) {
      if (hit && !other) watch_from_spectrum(a, hit->mhz, hit_hdz);
      else if (!dji)  // an empty place: choose the channel nearest to it, and go on sweeping
        for (const auto &c : analog_channels(a.s.band))
          if (std::fabs(c.mhz - mhz) < 10) a.s.channel_mhz = c.mhz, a.s.save();
    }
  }
  char title[120];
  std::snprintf(title, sizeof title, "Spectrum %.0f-%.0f MHz%s", lo, hi, a.sp_frozen ? "   FROZEN (Space to go on)" : "");
  dl->AddText(ImVec2(g.a.x + 48, area.a.y + 86), a.sp_frozen ? IM_COL32(250, 170, 60, 255) : IM_COL32(140, 140, 150, 255), title);

  // on top: the channel chosen, one down, one up, and how it stands
  ImGui::SetNextWindowPos(ImVec2(g.a.x, area.a.y + 14));
  ImGui::SetNextWindowSize(ImVec2(gw, 66));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("spechead", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::PopStyleVar();
  const float bh = 60, bw = std::min(92.f, gw / 6);
  const ImVec2 o = ImGui::GetCursorScreenPos();
  if (ImGui::Button("CH  -", ImVec2(bw, bh))) spectrum_step(a, -1);
  ImGui::SameLine(gw - 2 * bw - 8);
  if (ImGui::Button("CH  +", ImVec2(bw, bh))) spectrum_step(a, 1);
  ImGui::SameLine(gw - bw);
  ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 1));
  if (ImGui::Button("WATCH", ImVec2(bw, bh)) && a.s.channel_mhz > 0) a.go(App::TabChannel);  // (tunes to it)
  ImGui::PopStyleColor(2);
  if (a.s.channel_mhz > 0) {
    ImDrawList *wl = ImGui::GetWindowDrawList();
    ImFont *f = g_big ? g_big : ImGui::GetFont();
    const float fs = 42;
    const std::string n = channel_name(a.s.channel_mhz, a.s.band), m = std::to_string(a.s.channel_mhz) + " MHz";
    const ImVec2 ns = f->CalcTextSizeA(fs, 1e4f, 0, n.c_str()), ms = f->CalcTextSizeA(fs, 1e4f, 0, m.c_str());
    const float mid = (o.x + bw + o.x + gw - 2 * bw - 8) / 2, x = mid - (ns.x + ms.x + 34) / 2, y = o.y - 2;
    wl->AddQuadFilled(ImVec2(x + 6, y + 3), ImVec2(x + ns.x + 24, y + 3), ImVec2(x + ns.x + 18, y + fs - 2), ImVec2(x, y + fs - 2),
                      IM_COL32(224, 58, 47, 255));
    wl->AddText(f, fs, ImVec2(x + 12, y + 1), IM_COL32(0, 0, 0, 255), n.c_str());
    wl->AddText(f, fs, ImVec2(x + ns.x + 34, y + 1), IM_COL32(245, 245, 245, 255), m.c_str());
    const float db = log.busy_db(a.s.channel_mhz);
    const Air air = air_of(db);
    char t[64];
    if (air == Air::Unknown) std::snprintf(t, sizeof t, "Listening...");
    else std::snprintf(t, sizeof t, "%s  -  %.0f dB", air == Air::Clear ? "CLEAR" : air == Air::Some ? "SOME NOISE" : "IN USE", std::max(0.f, db));
    const ImVec2 ts = ImGui::CalcTextSize(t);
    wl->AddText(ImVec2(mid - ts.x / 2, y + fs + 1), air_colour(air), t);
  }
  ImGui::End();
}

// ---------------------------------------------------------------------------------------------------------------
// Keyboard

void step_channel(App &a, int dir) {
  const auto chans = a.s.hdzero ? hdz_channels(a.s.band) : analog_channels(a.s.band);
  int i = -1;
  for (size_t k = 0; k < chans.size(); k++)
    if (chans[k].mhz == a.s.channel_mhz) i = int(k);
  i = i < 0 ? 0 : (i + dir + int(chans.size())) % int(chans.size());
  pick_channel(a, chans[i].mhz, a.s.hdzero);
}

void step_band(App &a, int dir) {
  if (a.s.hdzero) {
    a.s.band = a.s.band == 'L' ? 'R' : 'L';
  } else {
    int i = 0;
    for (int k = 0; k < 6; k++)
      if (kBands[k] == a.s.band) i = k;
    a.s.band = kBands[(i + dir + 6) % 6];
  }
  a.s.save();
}

// Full screen (F, the button, a double-click on the picture; on a Mac the green button too): the picture alone.
// follow_fullscreen notices the change whichever way it came.
void toggle_fullscreen(App &a) {
  if (!a.fullscreen) a.panel_in_window = a.panel;
  set_fullscreen(a.win, !is_fullscreen(a.win));
}
void follow_fullscreen(App &a) {
  const bool on = is_fullscreen(a.win);
  if (on == a.fullscreen) return;
  a.fullscreen = on;
  a.mouse_moved = now_s();
  if (on) {
    a.panel_in_window = a.panel;
    a.panel = false;
    if (a.tab == App::TabSpectrum) a.go(App::TabChannel);  // back from sweeping to the picture
  } else {
    a.panel = a.panel_in_window;
  }
}

void keys(App &a) {
  if (ImGui::GetIO().WantTextInput) return;
  if (ImGui::IsKeyPressed(ImGuiKey_Tab, false) || ImGui::IsKeyPressed(ImGuiKey_M, false)) a.panel = !a.panel;
  if (ImGui::IsKeyPressed(ImGuiKey_F, false)) toggle_fullscreen(a);
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && a.fullscreen) toggle_fullscreen(a);
  if (ImGui::IsKeyPressed(ImGuiKey_P, false) && a.tab != App::TabSpectrum) screenshot(a);
  if (ImGui::IsKeyPressed(ImGuiKey_Space, false) && a.tab == App::TabSpectrum) a.sp_frozen = !a.sp_frozen;
  if (ImGui::IsKeyPressed(ImGuiKey_S, false) && a.open() && a.status.value("mode", "") != "scan") {
    a.go(App::TabChannel);
    start_scan(a);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_I, false)) {
    a.s.stats = !a.s.stats;
    a.s.save();
  }
  if (ImGui::IsKeyPressed(ImGuiKey_R, false)) toggle_recording(a);
  if (ImGui::IsKeyPressed(ImGuiKey_H, false) && a.tab != App::TabSpectrum) set_system(a, !a.s.hdzero);
  if (ImGui::IsKeyPressed(ImGuiKey_O, false)) {
    a.s.osd = !a.s.osd;
    a.s.save();
    if (a.radio) apply_picture(a);
  }
  if (a.tab == App::TabSpectrum) {
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) spectrum_step(a, 1);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) spectrum_step(a, -1);
  } else {
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) step_channel(a, 1);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) step_channel(a, -1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) step_band(a, -1);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) step_band(a, 1);
    for (int n = 1; n <= 8; n++)
      if (ImGui::IsKeyPressed(ImGuiKey(ImGuiKey_1 + n - 1), false)) {
        const auto chans = a.s.hdzero ? hdz_channels(a.s.band) : analog_channels(a.s.band);
        pick_channel(a, chans[n - 1].mhz, a.s.hdzero);
      }
  }
}

// ---------------------------------------------------------------------------------------------------------------
// A little script for testing without a person at the keyboard (FPVDESK_SCRIPT="2:tab=spectrum;6:shot=a.ppm;8:quit")

struct Step {
  double t;
  std::string what;
};
std::vector<Step> g_script;
void load_script() {
  const char *s = std::getenv("FPVDESK_SCRIPT");
  if (!s) return;
  std::string all = s;
  size_t i = 0;
  while (i < all.size()) {
    size_t j = all.find(';', i);
    if (j == std::string::npos) j = all.size();
    const std::string part = all.substr(i, j - i);
    const size_t c = part.find(':');
    if (c != std::string::npos) g_script.push_back({std::atof(part.substr(0, c).c_str()), part.substr(c + 1)});
    i = j + 1;
  }
}
void save_shot(const std::string &path, int w, int h) {
  std::vector<uint8_t> px(size_t(w) * h * 3);
  if (!gfx::read_pixels(w, h, px.data())) return;
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return;
  std::fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = h - 1; y >= 0; y--) std::fwrite(&px[size_t(y) * w * 3], 1, size_t(w) * 3, f);
  std::fclose(f);
}
void run_script(App &a, double t, int fbw, int fbh, GLFWwindow *win) {
  while (!g_script.empty() && g_script.front().t <= t) {
    const std::string w = g_script.front().what;
    g_script.erase(g_script.begin());
    KP_LOGI("script: %s", w.c_str());
    if (w == "quit") glfwSetWindowShouldClose(win, 1);
    else if (w == "scan") start_scan(a);
    else if (w == "panel") a.panel = !a.panel;
    else if (w.rfind("shot=", 0) == 0) save_shot(w.substr(5), fbw, fbh);
    else if (w == "tab=channel") a.go(App::TabChannel);
    else if (w == "tab=spectrum") a.go(App::TabSpectrum);
    else if (w == "tab=picture") a.go(App::TabPicture);
    else if (w == "tab=radio") a.go(App::TabRadio);
    else if (w == "full") toggle_fullscreen(a);
    else if (w == "snap") screenshot(a);
    else if (w == "rec") toggle_recording(a);
    else if (w.rfind("zoom=", 0) == 0) set_zoom(a, std::atof(w.c_str() + 5), std::atof(w.c_str() + w.find('-') + 1));
    else if (w == "line") a.s.sp_bars = !a.s.sp_bars;
    else if (w == "freeze") a.sp_frozen = !a.sp_frozen;
    else if (w == "usbcheck") a.usb_check.start(now_s(), a.status);
    else if (w.rfind("watch=", 0) == 0) {
      const bool hdz = w.back() == 'h';
      pick_channel(a, std::atoi(w.c_str() + 6), hdz);
    }
  }
}

void style() {
  ImGui::StyleColorsDark();
  ImGuiStyle &s = ImGui::GetStyle();
  s.WindowRounding = 0;
  s.FrameRounding = 3;
  s.GrabRounding = 3;
  s.TabRounding = 3;
  s.FramePadding = ImVec2(10, 6);
  s.ItemSpacing = ImVec2(10, 8);
  s.WindowPadding = ImVec2(18, 16);
  s.WindowBorderSize = 0;
  s.TabBarOverlineSize = 0;
  ImVec4 *c = s.Colors;
  // B2FPV: dark, racing, red
  const ImVec4 red = kAccent, red_dim(224 / 255.f, 58 / 255.f, 47 / 255.f, 0.35f);
  c[ImGuiCol_Text] = ImVec4(0.94f, 0.94f, 0.95f, 1);
  c[ImGuiCol_TextDisabled] = ImVec4(0.52f, 0.52f, 0.56f, 1);
  c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.055f, 0.063f, 0.98f);
  c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.08f, 0.09f, 0.98f);
  c[ImGuiCol_Border] = ImVec4(1, 1, 1, 0.08f);
  c[ImGuiCol_Button] = ImVec4(0.13f, 0.13f, 0.15f, 1);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.21f, 0.21f, 0.24f, 1);
  c[ImGuiCol_ButtonActive] = red;
  c[ImGuiCol_FrameBg] = ImVec4(0.11f, 0.11f, 0.13f, 1);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.17f, 0.17f, 0.2f, 1);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.2f, 0.2f, 0.23f, 1);
  c[ImGuiCol_CheckMark] = red;
  c[ImGuiCol_SliderGrab] = red;
  c[ImGuiCol_SliderGrabActive] = red;
  c[ImGuiCol_Tab] = ImVec4(0.1f, 0.1f, 0.115f, 1);
  c[ImGuiCol_TabHovered] = ImVec4(0.35f, 0.12f, 0.1f, 1);
  c[ImGuiCol_TabSelected] = red;
  c[ImGuiCol_TabSelectedOverline] = red;
  c[ImGuiCol_Header] = red_dim;
  c[ImGuiCol_HeaderHovered] = ImVec4(224 / 255.f, 58 / 255.f, 47 / 255.f, 0.5f);
  c[ImGuiCol_HeaderActive] = red;
  c[ImGuiCol_TableHeaderBg] = ImVec4(0.1f, 0.1f, 0.115f, 1);
  c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, 0.03f);
  c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.07f);
  c[ImGuiCol_ScrollbarGrab] = ImVec4(0.2f, 0.2f, 0.23f, 1);
}

// An environment setting for the radio, unless the person has set it already
void default_env(const char *name, const char *value) {
  if (std::getenv(name)) return;
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 0);
#endif
}

// px: pixels per window unit (the Retina factor on a Mac); global: ImGui's FontGlobalScale
void load_fonts(float px, float global) {
  ImGuiIO &io = ImGui::GetIO();
  static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0};
  auto add = [&](const unsigned char *data, unsigned long size, float points) {
    ImFontConfig cfg;
    cfg.FontDataOwnedByAtlas = false;  // the data is the program's own (embedded)
    cfg.OversampleH = 2;
    return io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char *>(data), int(size), points * px, &cfg, ranges);
  };
  ImFont *body = add(fpvdesk_barlow, fpvdesk_barlow_size, 17.f);  // the first one is the default
  g_bold = add(fpvdesk_barlow_semibold, fpvdesk_barlow_semibold_size, 17.f);
  g_head = add(fpvdesk_bebas, fpvdesk_bebas_size, 20.f);
  g_big = add(fpvdesk_bebas, fpvdesk_bebas_size, 64.f);
  g_logo = add(fpvdesk_bebas, fpvdesk_bebas_size, 30.f);
  if (!body) io.Fonts->AddFontDefault();
  io.FontGlobalScale = global;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Starting: the app never goes away without a word

// Says why the app cannot go on, in a window of the system's own where there is one, and in the log. Returns 1.
int fatal(const std::string &what) {
  KP_LOGE("cannot go on: %s", what.c_str());
#ifdef _WIN32
  const std::string msg = "fpvDESK " FPVDESK_VERSION " could not start.\n\n" + what +
                          "\n\nUpdating your graphics driver often fixes this. If it does not, press Ctrl+C on this "
                          "message to copy it and post it in the B2FPV Facebook group.";
  const int n = MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, nullptr, 0);
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, w.data(), n);
  MessageBoxW(nullptr, w.c_str(), L"fpvDESK", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
  std::fprintf(stderr, "fpvDESK: %s\n", what.c_str());
#endif
  return 1;
}

#ifdef _WIN32
[[noreturn]] void on_terminate() {
  std::string what = "It stopped on an error it did not expect.";
  if (const auto e = std::current_exception()) try { std::rethrow_exception(e); }
    catch (const std::exception &x) { what = std::string("It stopped on an error: ") + x.what(); }
    catch (...) {}
  fatal(what);
  std::_Exit(3);
}
LONG WINAPI on_crash(EXCEPTION_POINTERS *p) {
  static std::atomic<bool> once{false};
  if (once.exchange(true)) return EXCEPTION_EXECUTE_HANDLER;
  const auto at = reinterpret_cast<uintptr_t>(p->ExceptionRecord->ExceptionAddress);
  HMODULE m = nullptr;
  char name[MAX_PATH] = "?";
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         reinterpret_cast<LPCSTR>(at), &m))
    GetModuleFileNameA(m, name, sizeof name);
  const char *file = std::strrchr(name, '\\');
  char b[400];
  std::snprintf(b, sizeof b, "It crashed: code 0x%08lx in %s at +0x%llx.", p->ExceptionRecord->ExceptionCode,
                file ? file + 1 : name, (unsigned long long)(at - reinterpret_cast<uintptr_t>(m)));
  fatal(b);
  return EXCEPTION_EXECUTE_HANDLER;
}
#endif

// A start leaves a note of how it draws, and takes it away once the window works. A note still there at the next
// start: the last one died on the way (a graphics driver can take the app down with it), so draw the other way.
// The way that worked is kept in graphics.txt.
std::string note_path() { return Settings::dir() + "/starting-" + std::to_string(window_number()) + ".txt"; }
std::string graphics_path() { return Settings::dir() + "/graphics.txt"; }
std::string read_word(const std::string &path) {
  std::ifstream f(fs::u8path(path));
  std::string w;
  f >> w;
  return w;
}
void write_word(const std::string &path, const char *word) { std::ofstream(fs::u8path(path)) << word << "\n"; }
const char *name_of(gfx::Kind k) { return k == gfx::Kind::OpenGL ? "opengl" : "direct3d"; }

GLFWwindow *open_window(int w, int h, const std::string &title) {
  std::string why;
#ifdef _WIN32
  gfx::Kind first = read_word(graphics_path()) == "direct3d" ? gfx::Kind::Direct3D : gfx::Kind::OpenGL;
  if (const std::string last = read_word(note_path()); !last.empty()) {
    first = last == "opengl" ? gfx::Kind::Direct3D : gfx::Kind::OpenGL;
    KP_LOGW("the last start stopped while drawing with %s: trying %s", last.c_str(), name_of(first));
  }
  if (const char *e = std::getenv("FPVDESK_GRAPHICS"))
    first = std::string(e) == "direct3d" ? gfx::Kind::Direct3D : gfx::Kind::OpenGL;
  const gfx::Kind second = first == gfx::Kind::OpenGL ? gfx::Kind::Direct3D : gfx::Kind::OpenGL;
  for (const gfx::Kind k : {first, second}) {
    write_word(note_path(), name_of(k));
    std::string no;
    if (GLFWwindow *win = gfx::open(k, w, h, title.c_str(), no)) {
      KP_LOGI("window: drawing with %s", name_of(k));
      return win;
    }
    KP_LOGW("window: %s does not work here: %s", name_of(k), no.c_str());
    why += (why.empty() ? "" : "\n") + no;
  }
  std::error_code ec;
  fs::remove(fs::u8path(note_path()), ec);
#else
  if (GLFWwindow *win = gfx::open(gfx::Kind::OpenGL, w, h, title.c_str(), why)) return win;
#endif
  fatal("This computer's graphics could not open the window:\n" + why);
  return nullptr;
}

void start_worked() {
#ifdef _WIN32
  std::error_code ec;
  fs::remove(fs::u8path(note_path()), ec);
  if (read_word(graphics_path()) != name_of(gfx::kind())) write_word(graphics_path(), name_of(gfx::kind()));
#endif
}

int main(int argc, char **argv) {
  if (argc > 1 && std::strcmp(argv[1], "--usb3-switch") == 0) return usb3_switch_helper(argc, argv);
#ifdef _WIN32
  std::set_terminate(on_terminate);
  SetUnhandledExceptionFilter(on_crash);
#endif
  App a;
  claim_window_number(Settings::dir());  // before the settings: each window has its own
  a.s.load();
  apply_adjust(a);
  apply_feed(a);
  g_sharp_osd = a.s.sharp_osd;
  g_hd = a.s.hd;
  {
    std::lock_guard<std::mutex> lk(g_log_m);
    const std::string logname = window_number() == 1 ? "fpvdesk.log" : "fpvdesk-" + std::to_string(window_number()) + ".log";
#ifdef _WIN32
    g_log = _wfopen(fs::u8path(Settings::dir() + "/" + logname).wstring().c_str(), L"a");
#else
    g_log = std::fopen((Settings::dir() + "/" + logname).c_str(), "a");
    if (const char *home = std::getenv("HOME"); home && fs::is_directory(std::string(home) + "/fpvDESK"))
      g_log2 = std::fopen((std::string(home) + "/fpvDESK/" + logname).c_str(), "a");
#endif
  }
  kp::set_log_sink(log_sink);
  KP_LOGI("fpvDESK " FPVDESK_VERSION " starting");
  // The chip's C2H engine stalls on some USB 3 hosts (fpvDROID's patches/c2h-wedge.md): its onboard program can
  // free it in place after 100 us, which fpvDROID arms only on Android. On a Mac without it the stream stopped
  // every few banks; with it, it ran at full rate (tested on a MacBook Air). Armed here from the first run.
  default_env("WSDR_WEDGE_US", "100");
#ifdef _WIN32
  // WinUSB RAW_IO on the adapter's bulk-IN endpoint (Play RX's libusb patch): without it Windows hands the reads
  // to the USB controller one at a time and a 40 MS/s stream loses parts
  default_env("LIBUSB_WINUSB_RAW_IO", "0x84");
  timeBeginPeriod(1);  // sleeps and timeouts wake on time
  // ahead of ordinary programs, and not slowed down to save power while another window is in front (Windows 11 puts
  // such a program on the slow cores): the video cannot wait
  SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
  {
    struct { ULONG version, control, state; } full{1, 0x1 | 0x4, 0};  // PROCESS_POWER_THROTTLING_STATE: speed, timers
    using Set = BOOL(WINAPI *)(HANDLE, int, LPVOID, DWORD);           // (Windows 8 and later; by name, as MinGW may lack it)
    if (const auto set = reinterpret_cast<Set>(
            reinterpret_cast<void *>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation"))))
      if (!set(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &full, sizeof full)) {
        full.control = 0x1;  // Windows 10 knows only the speed
        set(GetCurrentProcess(), 4, &full, sizeof full);
      }
  }
#endif
  load_script();

  a.radio = std::make_unique<kp::Radio>([](const kp::Frame &f) { g_pic.take(f); }, kp::PictureKeeper{},
                                         kp::FallbackRule::Computer);
  if (!bmp_argb(fpvdesk_osd_font, fpvdesk_osd_font_size, a.font_px, a.font_w, a.font_h) ||
      !a.radio->set_osd_font(a.font_px.data(), a.font_w, a.font_h))
    KP_LOGW("osd: the built-in font did not load");
  apply_all(a, false);

  if (!glfwInit()) {
    const char *why = nullptr;
    glfwGetError(&why);
    return fatal(std::string("Could not set up a window: ") + (why ? why : "unknown error"));
  }
  const std::string title = "fpvDESK" + window_suffix() + "  |  B2FPV";
  GLFWwindow *win = open_window(a.win_w, a.win_h, title);
  if (!win) return 1;
  a.win = win;
  glfwSetWindowSizeLimits(win, 800, 520, GLFW_DONT_CARE, GLFW_DONT_CARE);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  style();
  float xs = 1, ys = 1;
  glfwGetWindowContentScale(win, &xs, &ys);
#ifdef __APPLE__
  load_fonts(std::max(1.f, xs), 1.f / std::max(1.f, xs));  // macOS: window units are points, the font is drawn in pixels
#else
  // Windows / Linux: window units are pixels; a scaled display (125 %, 150 %...) gets bigger text and spacing
  const float ui = std::max(1.f, xs);
  load_fonts(ui, 1.f);
  if (ui > 1.01f) ImGui::GetStyle().ScaleAllSizes(ui);
#endif
  gfx::init_imgui(win);

  gfx::Texture tex;
  int tw = 0, th = 0;
  uint64_t seen = ~0ull;
  std::vector<uint8_t> up;  // the picture on its way to the texture
  gfx::Texture osd_tex;     // HDZero's OSD
  std::vector<uint8_t> osd_up;
  uint64_t osd_seen = 0;
  bool osd_on = false;

  a.link_thread = std::thread([&a] { link_loop(a); });
  const double t0 = now_s();

  while (!glfwWindowShouldClose(win)) {
    glfwPollEvents();
    const double t = now_s();

    if (a.just_opened.exchange(false)) {
      a.quick_stops = t - a.opened_t < 30 ? a.quick_stops + 1 : 0;
      a.opened_t = t;
      if (a.quick_stops >= 2) remember_20(a, "the adapter keeps stopping at 40 MS/s");
      a.start20 = a.s.auto20;
      apply_all(a, false);
      if (a.tab == App::TabSpectrum) start_sweep(a);
      else if (a.s.channel_mhz > 0) watch_current(a, true);
      else start_scan(a);  // first run: find something to watch
    }
    if (a.open() && t - a.status_t > 0.25) {
      try { a.status = json::parse(a.radio->status_json()); } catch (...) {}
      a.status_t = t;
      follow_usb(a, t);
      follow_load(a, t);
      follow_radio(a);
      if (a.status.value("fallback", false)) remember_20(a, "it fell back from 40 MS/s");
      if (a.status.value("mode", "") == "watch" &&
          a.signal.feed(t, float(a.status.value("snr_db", 0.0)), a.s.alarm))
        beep();
      if (a.usb_check.running())
        a.usb_check.feed(t, a.status, {FPVDESK_VERSION, a.adapter_name, a.adapter_where, g_too_strong.load()});
    } else if (!a.open()) {
      a.status = json::object();
      a.usb_check.cancel();
    }
    if (a.open() && a.tab == App::TabSpectrum && t - a.spectrum_t > 0.1) {
      a.spectrum_t = t;
      const auto [vl, vh] = view_span(a);
      if (a.shown_tab == App::TabSpectrum && (vl != a.swept_lo || vh != a.swept_hi) && t - a.zoomed_t > .5) start_sweep(a);
      const auto [lo, hi] = sweep_span(a);
      if (!a.sp_frozen) try {
        a.spectrum = json::parse(a.radio->spectrum_json(lo * 1e6, hi * 1e6));
        std::vector<float> db;
        for (const auto &v : a.spectrum.at("db")) db.push_back(v.is_number() ? v.get<float>() : NAN);
        drop_skirts(a.spectrum);
        a.sp_log.feed(t, a.spectrum.at("first_mhz"), a.spectrum.at("bin_mhz"), db);
      } catch (...) {}
    }
    auto_record(a, t);
    keep_awake(a.open() && t - g_pic.last_s < 5);  // (last_s: a torn read costs nothing here)
    // into the Spectrum tab: sweep; out of it: back to the channel
    if (a.tab != a.shown_tab) {
      if (a.tab == App::TabSpectrum) start_sweep(a);
      else if (a.shown_tab == App::TabSpectrum && a.open()) {
        if (a.s.channel_mhz > 0) watch_current(a, true);
        else a.radio->idle();
      }
      a.shown_tab = a.tab;
    }

    // the newest picture to the texture: copied under the lock, and handed to the graphics driver after it, for a
    // driver can wait on the screen in there and the decoder waits for the same lock
    {
      bool fresh = false;
      int nw = 0, nh = 0, ow = 0, oh = 0;
      {
        std::lock_guard<std::mutex> l(g_pic.m);
        fresh = g_pic.version != seen && g_pic.w > 0;
        if (fresh) up = g_pic.shown(), nw = g_pic.w, nh = g_pic.h;
        if (g_pic.w == 0) tw = th = 0;
        seen = g_pic.version;
        const OsdOverlay &o = g_pic.osd;
        osd_on = !o.empty();
        if (osd_on && o.version() != osd_seen) osd_up = o.pixels(), ow = o.width(), oh = o.height();
        osd_seen = o.version();
      }
      if (ow > 0) gfx::upload(osd_tex, osd_up.data(), ow, oh, true);
      if (fresh) {
        gfx::upload(tex, up.data(), nw, nh, true);
        tw = nw;
        th = nh;
      }
    }

    gfx::new_frame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    keys(a);
    if (ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0) a.mouse_moved = t;
    follow_fullscreen(a);
    const bool idle = a.fullscreen && !a.panel && t - a.mouse_moved > 2.5;  // the picture and nothing else
    if (idle) ImGui::SetMouseCursor(ImGuiMouseCursor_None);

    const ImGuiViewport *vp = ImGui::GetMainViewport();
    const float pw = a.panel ? std::min(420.f, vp->Size.x * 0.45f) : 0;
    const Rect view{ImVec2(vp->Pos.x + pw, vp->Pos.y), ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y)};
    if (a.tab == App::TabSpectrum && a.panel) draw_spectrum(a, view);
    else {
      draw_picture(a, tex.id, osd_on ? osd_tex.id : 0, tw, th, view);
      const ImVec2 mp = ImGui::GetIO().MousePos;
      if (ImGui::IsMouseDoubleClicked(0) && !ImGui::GetIO().WantCaptureMouse && mp.x >= view.a.x) toggle_fullscreen(a);
    }

    if (a.panel) {
      ImGui::SetNextWindowPos(vp->Pos);
      ImGui::SetNextWindowSize(ImVec2(pw, vp->Size.y));
      ImGui::Begin("panel", nullptr,
                   ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus);
      // B2FPV  fpvDESK
      if (g_logo) ImGui::PushFont(g_logo);
      ImGui::TextColored(kAccent, "B2FPV");
      ImGui::SameLine(0, 8);
      ImGui::TextUnformatted("fpvDESK");
      if (g_logo) ImGui::PopFont();
      const ImGuiStyle &st = ImGui::GetStyle();
      const char *fs = a.fullscreen ? "Exit full screen (F)" : "Full screen (F)";
      const float bw = ImGui::CalcTextSize(fs).x + ImGui::CalcTextSize("Hide (Tab)").x + st.FramePadding.x * 4 + st.ItemSpacing.x;
      ImGui::SameLine(ImGui::GetWindowWidth() - st.WindowPadding.x - bw);
      if (ImGui::SmallButton(fs)) toggle_fullscreen(a);
      ImGui::SameLine();
      if (ImGui::SmallButton("Hide (Tab)")) a.panel = false;
      const auto [msg, col] = status_line(a);
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
      ImGui::TextWrapped("%s", msg.c_str());
      ImGui::PopStyleColor();
      ImGui::Dummy(ImVec2(0, 2));
      if (ImGui::BeginTabBar("tabs")) {
        const struct {
          const char *name;
          App::Tab tab;
        } tabs[] = {{"Channel", App::TabChannel}, {"Spectrum", App::TabSpectrum}, {"Picture", App::TabPicture},
                    {"Radio", App::TabRadio}};
        for (const auto &tb : tabs) {
          const bool force = a.force_tab == int(tb.tab);
          if (ImGui::BeginTabItem(tb.name, nullptr, force ? ImGuiTabItemFlags_SetSelected : 0)) {
            if (a.force_tab < 0 || force) a.tab = tb.tab;
            ImGui::BeginChild("tabbody", ImVec2(0, 0), ImGuiChildFlags_None);
            switch (tb.tab) {
              case App::TabChannel: tab_channel(a); break;
              case App::TabSpectrum: tab_spectrum(a); break;
              case App::TabPicture: tab_picture(a); break;
              case App::TabRadio: tab_radio(a); break;
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
          }
        }
        ImGui::EndTabBar();
        a.force_tab = -1;
      }
      ImGui::End();
    } else if (!idle) {
      // small buttons to bring the menu back, and in and out of full screen
      ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x - 12, vp->Pos.y + vp->Size.y - 12), 0, ImVec2(1, 1));
      ImGui::SetNextWindowBgAlpha(0.f);
      ImGui::Begin("menu", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove);
      if (ImGui::Button("Menu")) a.panel = true;
      ImGui::SameLine();
      if (ImGui::Button(a.fullscreen ? "Exit full screen" : "Full screen")) toggle_fullscreen(a);
      ImGui::End();
    }

    ImGui::Render();
    int fbw, fbh;
    glfwGetFramebufferSize(win, &fbw, &fbh);
    gfx::render(win);
    run_script(a, t - t0, fbw, fbh, win);
    gfx::present(win);
    if (!a.started && t - t0 > 2) {
      a.started = true;
      start_worked();
    }
  }

  // closing: the adapter thread may be inside a USB call that never returns (a vanished adapter): wait 2 s at most
  keep_awake(false);
  a.quit = true;
  a.s.save();
  start_worked();
  glfwHideWindow(win);
  std::atomic<bool> closed{false};
  std::thread([&] {
    if (a.link_thread.joinable()) a.link_thread.join();
    a.radio->close();
    closed = true;
  }).detach();
  for (int i = 0; i < 40 && !closed; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (!closed) {
    KP_LOGW("closing: the adapter did not let go; leaving anyway");
    std::_Exit(0);
  }
  gfx::shutdown(win);
  glfwTerminate();
  KP_LOGI("fpvDESK closed");
  return 0;
}
